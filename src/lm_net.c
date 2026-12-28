/*
 * lm_net.c - HTTP(S) GET for LocaleMaster on top of AICore's transport
 * (AICore/aicore_http.c: bsdsocket, AmiSSL, proxy, timeouts).
 *
 * Requests are HTTP/1.0 with "Connection: close", so the body is never
 * chunked: it ends at Content-Length or when the server closes.
 *
 * The socket timeout is short (2 s for HTTP) so a read returns now and then
 * even when no data arrives; each time the poll callback runs, which keeps
 * the window alive and lets the user cancel. A download with no data for
 * LM_STALL_SECS seconds fails.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "aicore.h"
#include "lm_net.h"
#include "lm_locale.h"
#include "lm_version.h"

#define LM_STALL_SECS     45
#define LM_HTTP_TIMEOUT   2
#define LM_HTTPS_TIMEOUT  20
#define HDR_MAX           4096

static BOOL g_use_https = FALSE;

void lm_net_set_https(BOOL on) { g_use_https = on; }

BOOL lm_net_stack_present(void)
{
    struct Library *lib = OpenLibrary((STRPTR)"bsdsocket.library", 0);
    if (!lib) return FALSE;
    CloseLibrary(lib);
    return TRUE;
}

void lm_net_cleanup(void)
{
    aicore_net_cleanup();
}

static void set_err(char *err, int err_len, const char *msg)
{
    if (err && err_len > 0) {
        strncpy(err, msg, (size_t)err_len - 1);
        err[err_len - 1] = '\0';
    }
}

/* Split "http://host/path" or "https://host/path" or "/path". */
static BOOL parse_location(const char *loc, char *host, int host_len, char *path, int path_len, BOOL *ssl)
{
    const char *p = loc;
    int n;
    while (*p == ' ') p++;
    if (strncmp(p, "http://", 7) == 0) { *ssl = FALSE; p += 7; }
    else if (strncmp(p, "https://", 8) == 0) { *ssl = TRUE; p += 8; }
    else if (*p == '/') {
        strncpy(path, p, (size_t)path_len - 1);
        path[path_len - 1] = '\0';
        return TRUE;
    } else {
        return FALSE;
    }
    n = 0;
    while (*p && *p != '/' && *p != ':' && n < host_len - 1) host[n++] = *p++;
    host[n] = '\0';
    while (*p && *p != '/') p++;          /* ignore an explicit port */
    strncpy(path, *p ? p : "/", (size_t)path_len - 1);
    path[path_len - 1] = '\0';
    return host[0] != '\0';
}

static BOOL same_ci(const char *a, const char *b, int n)
{
    while (n--) {
        char x = *a++, y = *b++;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return FALSE;
        if (!x) return TRUE;
    }
    return TRUE;
}

/* Case-insensitive search for a header line, returns its value. */
static const char *find_header(const char *hdr, const char *name)
{
    int nl = (int)strlen(name);
    const char *p = hdr;
    while ((p = strchr(p, '\n')) != NULL) {
        p++;
        if (same_ci(p, name, nl) && p[nl] == ':') {
            p += nl + 1;
            while (*p == ' ' || *p == '\t') p++;
            return p;
        }
    }
    return NULL;
}

/* One request; returns LM_GET_* or 30x when it redirects (location set). */
static int get_once(const char *host, const char *path, BOOL ssl,
                    const char *to_file, char *to_mem, ULONG mem_size, ULONG *got,
                    LMNetPoll poll, char *err, int err_len, char *location, int loc_len)
{
    AICoreConn c;
    char req[640];
    char *hdr = NULL;
    char buf[2048];
    char why[160];
    int  rc = LM_GET_ERROR, hlen = 0, status = 0, r;
    ULONG total = 0, done = 0, mem_used = 0;
    LONG  stall = 0;
    BOOL  have_len = FALSE, in_body = FALSE;
    BPTR  fh = 0;

    if (got) *got = 0;
    aicore_net_set_timeout(ssl ? LM_HTTPS_TIMEOUT : LM_HTTP_TIMEOUT);
    if (!aicore_conn_open(&c, host, 0, ssl, why, sizeof(why))) {
        if (strncmp(why, "Cannot resolve", 14) == 0) set_err(err, err_len, lm_str(LMMSG_ERR_RESOLVE));
        else set_err(err, err_len, lm_str(LMMSG_ERR_CONNECT));
        return LM_GET_ERROR;
    }
    aicore_conn_set_nonblock(&c);
    if (poll && !poll(0, 0)) { rc = LM_GET_CANCELLED; goto out; }

    snprintf(req, sizeof(req),
             "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: %s/%s (AmigaOS)\r\n"
             "Accept: */*\r\nConnection: close\r\n\r\n",
             path, host, LM_NAME, LM_VERSION_STR);
    {
        int len = (int)strlen(req), off = 0;
        LONG wstall_ms = 0;
        while (off < len) {
            int w = aicore_conn_write(&c, req + off, len - off);
            if (w < 0) { set_err(err, err_len, lm_str(LMMSG_ERR_CONNECT)); goto out; }
            if (w == 0) {
                ULONG wt = (wstall_ms < 400) ? 1UL : 5UL;
                if (poll && !poll(done, total)) { rc = LM_GET_CANCELLED; goto out; }
                Delay((LONG)wt);
                wstall_ms += (LONG)(wt * 20UL);
                if (wstall_ms >= 15000L) {
                    set_err(err, err_len, lm_str(LMMSG_ERR_CONNECT));
                    goto out;
                }
                continue;
            }
            wstall_ms = 0;
            off += w;
        }
    }

    hdr = (char *)AllocVec(HDR_MAX, MEMF_ANY);
    if (!hdr) goto out;

    for (;;) {
        r = aicore_conn_read(&c, buf, sizeof(buf));
        if (r == 0) {                       /* EWOULDBLOCK / WANT_READ: keep UI alive */
            ULONG wt = (stall < 400) ? 1UL : 5UL;
            if (poll && !poll(done, total)) { rc = LM_GET_CANCELLED; goto out; }
            Delay((LONG)wt);
            stall += (LONG)(wt * 20UL);
            if (stall >= (LONG)LM_STALL_SECS * 1000L) {
                set_err(err, err_len, lm_str(LMMSG_ERR_STALLED));
                goto out;
            }
            continue;
        }
        if (r < 0) break;                   /* closed (or error) */
        stall = 0;

        if (!in_body) {
            int i, take = r, body_at = -1, prev = hlen;
            if (hlen + take > HDR_MAX - 1) take = HDR_MAX - 1 - hlen;
            memcpy(hdr + hlen, buf, (size_t)take);
            hlen += take;
            hdr[hlen] = '\0';
            for (i = 3; i < hlen; i++) {
                if (hdr[i - 3] == '\r' && hdr[i - 2] == '\n' && hdr[i - 1] == '\r' && hdr[i] == '\n') {
                    body_at = i + 1;
                    break;
                }
            }
            if (body_at < 0) {
                if (hlen >= HDR_MAX - 1) { set_err(err, err_len, lm_str(LMMSG_ERR_CONNECT)); goto out; }
                continue;
            }
            /* "HTTP/1.x 200 OK" */
            {
                const char *sp = strchr(hdr, ' ');
                status = sp ? atoi(sp + 1) : 0;
            }
            if (status >= 300 && status < 400) {
                const char *loc = find_header(hdr, "Location");
                if (loc && location) {
                    int n = 0;
                    while (loc[n] && loc[n] != '\r' && loc[n] != '\n' && n < loc_len - 1) { location[n] = loc[n]; n++; }
                    location[n] = '\0';
                    rc = status;
                } else {
                    snprintf(why, sizeof(why), lm_str(LMMSG_ERR_HTTP), (long)status);
                    set_err(err, err_len, why);
                }
                goto out;
            }
            if (status == 404) { rc = LM_GET_NOT_FOUND; goto out; }
            if (status != 200) {
                snprintf(why, sizeof(why), lm_str(LMMSG_ERR_HTTP), (long)status);
                set_err(err, err_len, why);
                goto out;
            }
            {
                const char *cl = find_header(hdr, "Content-Length");
                if (cl) { total = (ULONG)strtoul(cl, NULL, 10); have_len = TRUE; }
            }
            if (to_file) {
                fh = Open((STRPTR)to_file, MODE_NEWFILE);
                if (!fh) { set_err(err, err_len, lm_str(LMMSG_ERR_WRITE)); goto out; }
            }
            in_body = TRUE;
            /* what this read holds after the blank line is already body */
            {
                int src_off = body_at - prev;
                int body_len = r - src_off;
                if (src_off < 0 || body_len < 0) { src_off = 0; body_len = 0; }
                memmove(buf, buf + src_off, (size_t)body_len);
                r = body_len;
            }
        }

        if (r > 0) {
            if (fh) {
                if (Write(fh, buf, r) != r) { set_err(err, err_len, lm_str(LMMSG_ERR_WRITE)); goto out; }
            } else if (to_mem && mem_size > 1) {
                ULONG room = mem_size - 1 - mem_used;
                ULONG n = (ULONG)r < room ? (ULONG)r : room;
                memcpy(to_mem + mem_used, buf, n);
                mem_used += n;
            }
            done += (ULONG)r;
        }
        if (poll && !poll(done, total)) { rc = LM_GET_CANCELLED; goto out; }
        if (have_len && done >= total) break;
    }

    if (!in_body) {
        set_err(err, err_len, lm_str(LMMSG_ERR_STALLED));
    } else if (have_len && done < total) {
        set_err(err, err_len, lm_str(LMMSG_ERR_STALLED));
    } else {
        rc = LM_GET_OK;
        if (got) *got = to_mem ? mem_used : done;
    }

out:
    if (to_mem && mem_size) to_mem[mem_used < mem_size ? mem_used : mem_size - 1] = '\0';
    if (fh) {
        Close(fh);
        if (rc != LM_GET_OK) DeleteFile((STRPTR)to_file);
    }
    if (hdr) FreeVec(hdr);
    aicore_conn_close(&c);
    return rc;
}

int lm_http_get(const char *host, const char *path,
                const char *to_file, char *to_mem, ULONG mem_size, ULONG *got,
                LMNetPoll poll, char *err, int err_len)
{
    char cur_host[128], cur_path[512], location[512];
    BOOL ssl;
    int hop, rc = LM_GET_ERROR;

    set_err(err, err_len, "");
    if (!lm_net_stack_present()) {
        set_err(err, err_len, lm_str(LMMSG_ERR_NO_TCPIP));
        return LM_GET_NO_STACK;
    }
    /* HTTPS only when asked for and AmiSSL opens; plain HTTP otherwise */
    ssl = (g_use_https && aicore_net_init(TRUE)) ? TRUE : FALSE;

    strncpy(cur_host, host, sizeof(cur_host) - 1); cur_host[sizeof(cur_host) - 1] = '\0';
    strncpy(cur_path, path, sizeof(cur_path) - 1); cur_path[sizeof(cur_path) - 1] = '\0';

    for (hop = 0; hop < 5; hop++) {
        location[0] = '\0';
        rc = get_once(cur_host, cur_path, ssl, to_file, to_mem, mem_size, got,
                      poll, err, err_len, location, sizeof(location));
        if (rc < 300) return rc;
        /* redirect */
        if (!parse_location(location, cur_host, sizeof(cur_host), cur_path, sizeof(cur_path), &ssl))
            return LM_GET_ERROR;
        if (ssl && !aicore_net_init(TRUE)) ssl = FALSE;   /* no AmiSSL: try plain HTTP */
    }
    return LM_GET_ERROR;
}
