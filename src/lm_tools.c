/*
 * lm_tools.c - the suite table, installed-tool detection and versions.
 *
 * Where a tool is: first PROGDIR:<drawer>/<name> (installed into the suite
 * drawer), then ENV:LocaleMaster/Paths/<name>, which every tool's installer
 * writes (installed anywhere else).
 *
 * Its version: the $VER: string inside the program file. Scanning a large
 * binary is slow on a 68000, so the result is cached in
 * ENV:LocaleMaster/Versions/<name> together with the file's size and date,
 * and read again only when the file has changed.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>

#include <stdio.h>
#include <string.h>

#include "lm_tools.h"
#include "lm_locale.h"
#include "lm_version.h"

const LMPackageDef lm_packages[LM_PKG_COUNT] = {
    { "LocaleMaster",  "util/misc"  },
    { "CatalogMaster", "util/misc"  },
    { "FontMaster",    "text/font"  },
    { "KeymapMaster",  "util/misc"  },
    { "VirtKey",       "util/cdity" },
};

LMPackageState lm_pkg_state[LM_PKG_COUNT];

const LMToolDef lm_tools[LM_TOOL_COUNT] = {
    { "CatalogMaster", "CatalogMaster", LM_PKG_CATALOG, LM_KIND_PROGRAM,   NULL,           LMMSG_DESC_CATALOG },
    { "FontMaster",    "FontMaster",    LM_PKG_FONT,    LM_KIND_PROGRAM,   NULL,           LMMSG_DESC_FONT    },
    { "KeymapMaster",  "KeymapMaster",  LM_PKG_KEYMAP,  LM_KIND_PROGRAM,   NULL,           LMMSG_DESC_KEYMAP  },
    { "VirtKey",       "VirtKey",       LM_PKG_VIRTKEY, LM_KIND_COMMODITY, NULL,           LMMSG_DESC_VIRTKEY },
    { "KeymapSwitch",  "VirtKey",       LM_PKG_VIRTKEY, LM_KIND_COMMODITY, "KeymapSwitch", LMMSG_DESC_KSWITCH },
};

LMToolState lm_tool_state[LM_TOOL_COUNT];

/* ---- small helpers ---------------------------------------------------- */

BOOL lm_exists(const char *path)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR old = me->pr_WindowPtr;
    BPTR lock;
    me->pr_WindowPtr = (APTR)-1L;
    lock = Lock((STRPTR)path, ACCESS_READ);
    me->pr_WindowPtr = old;
    if (!lock) return FALSE;
    UnLock(lock);
    return TRUE;
}

static BOOL real_path(const char *path, char *out, int out_len)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR old = me->pr_WindowPtr;
    BPTR lock;
    BOOL ok = FALSE;
    me->pr_WindowPtr = (APTR)-1L;
    lock = Lock((STRPTR)path, ACCESS_READ);
    me->pr_WindowPtr = old;
    if (lock) {
        ok = NameFromLock(lock, (STRPTR)out, out_len) ? TRUE : FALSE;
        UnLock(lock);
    }
    return ok;
}

BOOL lm_suite_dir(char *out, int out_len)
{
    return real_path("PROGDIR:", out, out_len);
}

BOOL lm_suite_parent_dir(char *out, int out_len)
{
    BPTR lock, parent;
    BOOL ok = FALSE;
    lock = Lock((STRPTR)"PROGDIR:", ACCESS_READ);
    if (!lock) return FALSE;
    parent = ParentDir(lock);
    UnLock(lock);
    if (parent) {
        ok = NameFromLock(parent, (STRPTR)out, out_len) ? TRUE : FALSE;
        UnLock(parent);
    }
    return ok;
}

static void trim(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
}

/* ---- versions --------------------------------------------------------- */

/* "FontMaster 1.0 (30.11.2026) 68000" -> "1.0": the first word that starts
 * with a digit and contains a dot. */
static BOOL version_from_ver(const char *ver, char *out, int out_len)
{
    const char *p = ver;
    while (*p) {
        while (*p == ' ') p++;
        if (*p >= '0' && *p <= '9') {
            const char *e = p;
            BOOL dot = FALSE;
            while ((*e >= '0' && *e <= '9') || *e == '.') { if (*e == '.') dot = TRUE; e++; }
            if (dot && (*e == ' ' || *e == '\0' || *e == '(')) {
                int n = (int)(e - p);
                if (n >= out_len) n = out_len - 1;
                memcpy(out, p, (size_t)n);
                out[n] = '\0';
                return TRUE;
            }
        }
        while (*p && *p != ' ') p++;
    }
    return FALSE;
}

#define VER_CHUNK 4096
#define VER_KEEP  80   /* overlap so a $VER: across two chunks is still found */

BOOL lm_read_file_version(const char *path, char *out, int out_len)
{
    BPTR fh;
    UBYTE *buf;
    LONG have = 0, got;
    BOOL found = FALSE;

    out[0] = '\0';
    buf = (UBYTE *)AllocVec(VER_CHUNK + VER_KEEP + 1, MEMF_ANY);
    if (!buf) return FALSE;
    fh = Open((STRPTR)path, MODE_OLDFILE);
    if (!fh) { FreeVec(buf); return FALSE; }

    while (!found && (got = Read(fh, buf + have, VER_CHUNK)) > 0) {
        LONG total = have + got, i;
        for (i = 0; i + 6 <= total; i++) {
            if (buf[i] == '$' && buf[i + 1] == 'V' && buf[i + 2] == 'E' &&
                buf[i + 3] == 'R' && buf[i + 4] == ':' && buf[i + 5] == ' ') {
                char ver[VER_KEEP];
                LONG j, n = 0;
                BOOL bad = FALSE;
                if (total - i < VER_KEEP && got == VER_CHUNK) break; /* finish in next round */
                for (j = i + 6; j < total && n < VER_KEEP - 1; j++) {
                    UBYTE c = buf[j];
                    if (c == 0 || c == '\n' || c == '\r') break;
                    if (c == '%') bad = TRUE;   /* a format string, not the program's */
                    ver[n++] = (char)c;
                }
                ver[n] = '\0';
                if (!bad && version_from_ver(ver, out, out_len)) { found = TRUE; break; }
            }
        }
        if (found) break;
        /* keep the tail for the next round */
        if (total > VER_KEEP) {
            memmove(buf, buf + total - VER_KEEP, VER_KEEP);
            have = VER_KEEP;
        } else {
            have = total;
        }
    }
    Close(fh);
    FreeVec(buf);
    return found;
}

int lm_version_compare(const char *a, const char *b)
{
    while (*a || *b) {
        long x = 0, y = 0;
        while (*a >= '0' && *a <= '9') x = x * 10 + (*a++ - '0');
        while (*b >= '0' && *b <= '9') y = y * 10 + (*b++ - '0');
        if (x != y) return (x < y) ? -1 : 1;
        if (*a == '.') a++; else if (*a) break;
        if (*b == '.') b++; else if (*b) break;
    }
    return 0;
}

/* The cache line is "<size> <days> <minute> <tick> <version>". */
static BOOL cached_version(const char *name, const char *path, char *out, int out_len)
{
    struct FileInfoBlock *fib;
    BPTR lock;
    char var[64], line[96], want[64];
    BOOL ok = FALSE;

    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (!fib) return lm_read_file_version(path, out, out_len);
    lock = Lock((STRPTR)path, ACCESS_READ);
    if (lock && Examine(lock, fib)) {
        snprintf(want, sizeof(want), "%ld %ld %ld %ld ",
                 (long)fib->fib_Size, (long)fib->fib_Date.ds_Days,
                 (long)fib->fib_Date.ds_Minute, (long)fib->fib_Date.ds_Tick);
        snprintf(var, sizeof(var), "LocaleMaster/Versions/%s", name);
        if (GetVar((STRPTR)var, (STRPTR)line, sizeof(line), GVF_GLOBAL_ONLY) > 0 &&
            strncmp(line, want, strlen(want)) == 0) {
            strncpy(out, line + strlen(want), (size_t)out_len - 1);
            out[out_len - 1] = '\0';
            trim(out);
            ok = TRUE;
        } else if (lm_read_file_version(path, out, out_len)) {
            snprintf(line, sizeof(line), "%s%s", want, out);
            SetVar((STRPTR)var, (STRPTR)line, -1, GVF_GLOBAL_ONLY);   /* ENV: only */
            ok = TRUE;
        }
    }
    if (lock) UnLock(lock);
    FreeDosObject(DOS_FIB, fib);
    return ok;
}

/* ---- detection -------------------------------------------------------- */

static BOOL find_tool(const LMToolDef *t, char *out, int out_len)
{
    char cand[256], var[64];

    snprintf(cand, sizeof(cand), "PROGDIR:%s/%s", t->drawer, t->name);
    if (lm_exists(cand) && real_path(cand, out, out_len)) return TRUE;

    snprintf(var, sizeof(var), "LocaleMaster/Paths/%s", t->name);
    if (GetVar((STRPTR)var, (STRPTR)cand, sizeof(cand), GVF_GLOBAL_ONLY) > 0) {
        trim(cand);
        if (cand[0] && lm_exists(cand) && real_path(cand, out, out_len)) return TRUE;
    }
    out[0] = '\0';
    return FALSE;
}

void lm_tools_scan(void)
{
    int i;
    for (i = 0; i < LM_TOOL_COUNT; i++) {
        LMToolState *s = &lm_tool_state[i];
        s->version[0] = '\0';
        if (find_tool(&lm_tools[i], s->path, sizeof(s->path)))
            cached_version(lm_tools[i].name, s->path, s->version, sizeof(s->version));
    }
}

BOOL lm_tool_installed(int tool)
{
    return lm_tool_state[tool].path[0] ? TRUE : FALSE;
}

BOOL lm_tool_update_available(int tool)
{
    const LMPackageState *p = &lm_pkg_state[lm_tools[tool].package];
    const LMToolState *s = &lm_tool_state[tool];
    if (!s->path[0] || p->net != LM_NET_OK) return FALSE;
    if (!s->version[0]) return TRUE;   /* installed, version unknown: offer the Aminet one */
    return (lm_version_compare(p->latest, s->version) > 0) ? TRUE : FALSE;
}

BOOL lm_self_update_available(void)
{
    const LMPackageState *p = &lm_pkg_state[LM_PKG_SELF];
    if (p->net != LM_NET_OK) return FALSE;
    return (lm_version_compare(p->latest, LM_VERSION_STR) > 0) ? TRUE : FALSE;
}

int lm_updates_count(void)
{
    BOOL pkg[LM_PKG_COUNT];
    int i, n = 0;
    for (i = 0; i < LM_PKG_COUNT; i++) pkg[i] = FALSE;
    for (i = 0; i < LM_TOOL_COUNT; i++)
        if (lm_tool_update_available(i)) pkg[lm_tools[i].package] = TRUE;
    if (lm_self_update_available()) pkg[LM_PKG_SELF] = TRUE;
    for (i = 0; i < LM_PKG_COUNT; i++) if (pkg[i]) n++;
    return n;
}
