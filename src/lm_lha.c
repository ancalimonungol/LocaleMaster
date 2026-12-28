/*
 * lm_lha.c - streaming LhA extractor.
 *
 * The -lh4-..-lh7- decoder is the classic static-Huffman LZSS decoder of
 * LHa (Okumura's ar002 lineage), the same format ReleaseCore/LhaArchiver.cs
 * writes. It decodes through a sliding window of 1 << dicbit bytes, so
 * memory use does not grow with the file size.
 *
 * Safety: member paths are made relative (no device, no leading '/', no
 * "..") before anything is written, so an archive can only create files
 * inside dest_dir.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

#include <string.h>
#include <stdio.h>

#include "lm_lha.h"

/* ---- decoder constants ----------------------------------------------- */

#define UCHAR_MAX_   255
#define THRESHOLD    3
#define MAXMATCH     256
#define NC           (UCHAR_MAX_ + MAXMATCH + 2 - THRESHOLD)   /* 510 */
#define CBIT         9
#define NT           19
#define TBIT         5
#define NPT          0x80
#define CTABLE_BITS  12
#define PTTABLE_BITS 8

#define IN_BUF  4096
#define OUT_MAX 65536            /* -lh7- dictionary */

typedef struct {
    /* input */
    BPTR   fh;
    ULONG  in_left;              /* packed bytes of this member still unread */
    UBYTE  in_buf[IN_BUF];
    LONG   in_pos, in_len;
    ULONG  arc_done, arc_total;  /* for progress */
    /* bit reader */
    UWORD  bitbuf;
    UBYTE  subbitbuf;
    int    bitcount;
    /* Huffman tables */
    UWORD  left[2 * NC - 1], right[2 * NC - 1];
    UBYTE  c_len[NC];
    UBYTE  pt_len[NPT];
    UWORD  c_table[1 << CTABLE_BITS];
    UWORD  pt_table[1 << PTTABLE_BITS];
    UWORD  blocksize;
    int    np, pbit;
    BOOL   bad;                  /* corrupt stream detected */
    /* output */
    UBYTE *win;
    UWORD  crc;
    BPTR   out;
    BOOL   write_err;
} LhaState;

static UWORD crc_table[256];
static BOOL  crc_ready = FALSE;

static void crc_init(void)
{
    int i, j;
    for (i = 0; i < 256; i++) {
        UWORD c = (UWORD)i;
        for (j = 0; j < 8; j++) c = (c & 1) ? (UWORD)((c >> 1) ^ 0xA001) : (UWORD)(c >> 1);
        crc_table[i] = c;
    }
    crc_ready = TRUE;
}

static UWORD crc_update(UWORD crc, const UBYTE *p, ULONG n)
{
    while (n--) crc = (UWORD)((crc >> 8) ^ crc_table[(crc ^ *p++) & 0xFF]);
    return crc;
}

/* ---- buffered input --------------------------------------------------- */

static int raw_byte(LhaState *s)
{
    if (s->in_pos >= s->in_len) {
        s->in_len = Read(s->fh, s->in_buf, IN_BUF);
        s->in_pos = 0;
        if (s->in_len <= 0) { s->in_len = 0; return -1; }
    }
    s->arc_done++;
    return s->in_buf[s->in_pos++];
}

/* read exactly n header/stored bytes; FALSE at end of file */
static BOOL raw_read(LhaState *s, UBYTE *dst, ULONG n)
{
    while (n--) {
        int c = raw_byte(s);
        if (c < 0) return FALSE;
        *dst++ = (UBYTE)c;
    }
    return TRUE;
}

static UBYTE packed_byte(LhaState *s)
{
    int c;
    if (s->in_left == 0) return 0;
    s->in_left--;
    c = raw_byte(s);
    return (UBYTE)(c < 0 ? 0 : c);
}

/* ---- bit reader -------------------------------------------------------- */

static void fillbuf(LhaState *s, int n)
{
    s->bitbuf = (UWORD)(s->bitbuf << n);
    while (n > s->bitcount) {
        n -= s->bitcount;
        s->bitbuf |= (UWORD)(s->subbitbuf << n);
        s->subbitbuf = packed_byte(s);
        s->bitcount = 8;
    }
    s->bitcount -= n;
    s->bitbuf |= (UWORD)(s->subbitbuf >> s->bitcount);
}

static UWORD getbits(LhaState *s, int n)
{
    UWORD x;
    if (n == 0) return 0;
    x = (UWORD)(s->bitbuf >> (16 - n));
    fillbuf(s, n);
    return x;
}

/* ---- Huffman tables ---------------------------------------------------- */

static BOOL make_table(LhaState *s, int nchar, UBYTE *bitlen, int tablebits, UWORD *table)
{
    ULONG count[17], weight[17], start[18];
    ULONG i, k, len, ch, jutbits, avail, nextcode, mask;
    UWORD *p;

    for (i = 0; i <= 16; i++) count[i] = 0;
    for (i = 0; i < (ULONG)nchar; i++) {
        if (bitlen[i] > 16) return FALSE;
        count[bitlen[i]]++;
    }
    start[1] = 0;
    for (i = 1; i <= 16; i++) start[i + 1] = start[i] + (count[i] << (16 - i));
    if (start[17] != 0x10000UL) return FALSE;

    jutbits = 16 - (ULONG)tablebits;
    for (i = 1; i <= (ULONG)tablebits; i++) {
        start[i] >>= jutbits;
        weight[i] = 1UL << (tablebits - i);
    }
    while (i <= 16) { weight[i] = 1UL << (16 - i); i++; }

    i = start[tablebits + 1] >> jutbits;
    if (i != 0x10000UL >> jutbits) {
        k = 1UL << tablebits;
        while (i != k) table[i++] = 0;
    }

    avail = (ULONG)nchar;
    mask = 1UL << (15 - tablebits);
    for (ch = 0; ch < (ULONG)nchar; ch++) {
        if ((len = bitlen[ch]) == 0) continue;
        nextcode = start[len] + weight[len];
        if (len <= (ULONG)tablebits) {
            if (nextcode > (1UL << tablebits)) return FALSE;
            for (i = start[len]; i < nextcode; i++) table[i] = (UWORD)ch;
        } else {
            k = start[len];
            if ((k >> jutbits) >= (1UL << tablebits)) return FALSE;
            p = &table[k >> jutbits];
            i = len - (ULONG)tablebits;
            while (i != 0) {
                if (*p == 0) {
                    if (avail >= 2 * NC - 1) return FALSE;
                    s->right[avail] = s->left[avail] = 0;
                    *p = (UWORD)avail++;
                }
                if (*p >= 2 * NC - 1) return FALSE;
                p = (k & mask) ? &s->right[*p] : &s->left[*p];
                k <<= 1;
                i--;
            }
            *p = (UWORD)ch;
        }
        start[len] = nextcode;
    }
    return TRUE;
}

static void read_pt_len(LhaState *s, int nn, int nbit, int i_special)
{
    int i, c, n;
    UWORD mask;

    n = getbits(s, nbit);
    if (n == 0) {
        c = getbits(s, nbit);
        if (c >= nn) { s->bad = TRUE; return; }
        for (i = 0; i < nn; i++) s->pt_len[i] = 0;
        for (i = 0; i < (1 << PTTABLE_BITS); i++) s->pt_table[i] = (UWORD)c;
        return;
    }
    if (n > nn || n > NPT) { s->bad = TRUE; return; }
    i = 0;
    while (i < n && i < nn) {
        c = s->bitbuf >> 13;
        if (c == 7) {
            mask = 1U << 12;
            while (mask & s->bitbuf) { mask >>= 1; c++; }
            if (c > 16) { s->bad = TRUE; return; }
        }
        fillbuf(s, (c < 7) ? 3 : c - 3);
        s->pt_len[i++] = (UBYTE)c;
        if (i == i_special) {
            c = getbits(s, 2);
            while (--c >= 0 && i < nn) s->pt_len[i++] = 0;
        }
    }
    while (i < nn) s->pt_len[i++] = 0;
    if (!make_table(s, nn, s->pt_len, PTTABLE_BITS, s->pt_table)) s->bad = TRUE;
}

static void read_c_len(LhaState *s)
{
    int i, c, n;
    UWORD mask;

    n = getbits(s, CBIT);
    if (n == 0) {
        c = getbits(s, CBIT);
        if (c >= NC) { s->bad = TRUE; return; }
        for (i = 0; i < NC; i++) s->c_len[i] = 0;
        for (i = 0; i < (1 << CTABLE_BITS); i++) s->c_table[i] = (UWORD)c;
        return;
    }
    if (n > NC) { s->bad = TRUE; return; }
    i = 0;
    while (i < n && i < NC) {
        c = s->pt_table[s->bitbuf >> 8];
        if (c >= NT) {
            mask = 1U << 7;
            do {
                if (c >= 2 * NC - 1) { s->bad = TRUE; return; }
                c = (s->bitbuf & mask) ? s->right[c] : s->left[c];
                mask >>= 1;
            } while (c >= NT && mask);
            if (c >= NT) { s->bad = TRUE; return; }
        }
        fillbuf(s, s->pt_len[c]);
        if (c <= 2) {
            if (c == 0) c = 1;
            else if (c == 1) c = getbits(s, 4) + 3;
            else c = getbits(s, CBIT) + 20;
            while (--c >= 0 && i < NC) s->c_len[i++] = 0;
        } else {
            s->c_len[i++] = (UBYTE)(c - 2);
        }
    }
    while (i < NC) s->c_len[i++] = 0;
    if (!make_table(s, NC, s->c_len, CTABLE_BITS, s->c_table)) s->bad = TRUE;
}

static UWORD decode_c(LhaState *s)
{
    UWORD j, mask;
    if (s->blocksize == 0) {
        s->blocksize = getbits(s, 16);
        read_pt_len(s, NT, TBIT, 3);
        if (!s->bad) read_c_len(s);
        if (!s->bad) read_pt_len(s, s->np, s->pbit, -1);
        if (s->bad) return 0;
    }
    s->blocksize--;
    j = s->c_table[s->bitbuf >> 4];
    if (j >= NC) {
        mask = 1U << 3;
        do {
            if (j >= 2 * NC - 1) { s->bad = TRUE; return 0; }
            j = (s->bitbuf & mask) ? s->right[j] : s->left[j];
            mask >>= 1;
        } while (j >= NC && mask);
        if (j >= NC) { s->bad = TRUE; return 0; }
    }
    fillbuf(s, s->c_len[j]);
    return j;
}

static UWORD decode_p(LhaState *s)
{
    UWORD j, mask;
    j = s->pt_table[s->bitbuf >> 8];
    if (j >= s->np) {
        mask = 1U << 7;
        do {
            if (j >= 2 * NC - 1) { s->bad = TRUE; return 0; }
            j = (s->bitbuf & mask) ? s->right[j] : s->left[j];
            mask >>= 1;
        } while (j >= s->np && mask);
        if (j >= s->np) { s->bad = TRUE; return 0; }
    }
    fillbuf(s, s->pt_len[j]);
    if (j != 0) j = (UWORD)((1U << (j - 1)) + getbits(s, j - 1));
    return j;
}

/* ---- output ------------------------------------------------------------ */

static void flush_out(LhaState *s, const UBYTE *p, ULONG n)
{
    if (n == 0) return;
    s->crc = crc_update(s->crc, p, n);
    if (s->out && !s->write_err && Write(s->out, (APTR)p, (LONG)n) != (LONG)n)
        s->write_err = TRUE;
}

static BOOL decode_lzh(LhaState *s, int dicbit, ULONG origsize, LMLhaPoll poll)
{
    ULONG dicsiz = 1UL << dicbit, dicmask = dicsiz - 1;
    ULONG count = 0, r = 0, i, n;
    UWORD c;
    ULONG next_poll = 32768;

    s->np = dicbit + 1;
    s->pbit = (dicbit <= 13) ? 4 : 5;
    s->blocksize = 0;
    s->bitbuf = 0; s->subbitbuf = 0; s->bitcount = 0;
    s->bad = FALSE;
    fillbuf(s, 16);

    while (count < origsize) {
        c = decode_c(s);
        if (s->bad) return FALSE;
        if (c <= UCHAR_MAX_) {
            s->win[r++] = (UBYTE)c;
            count++;
            if (r == dicsiz) { flush_out(s, s->win, dicsiz); r = 0; }
        } else {
            n = (ULONG)c - (UCHAR_MAX_ + 1 - THRESHOLD);
            i = (r - decode_p(s) - 1) & dicmask;
            if (s->bad) return FALSE;
            while (n-- && count < origsize) {
                s->win[r++] = s->win[i];
                i = (i + 1) & dicmask;
                count++;
                if (r == dicsiz) { flush_out(s, s->win, dicsiz); r = 0; }
            }
        }
        if (count >= next_poll) {
            next_poll = count + 32768;
            if (poll && !poll(s->arc_done, s->arc_total)) return FALSE;
        }
    }
    flush_out(s, s->win, r);
    return TRUE;
}

/* ---- paths ------------------------------------------------------------- */

/* Make an archive name safe and relative: separators to '/', no device,
 * no leading '/', no "." or ".." parts. FALSE if nothing usable remains or
 * the name tries to climb out. */
static BOOL clean_path(char *name)
{
    char out[256];
    char *p = name, *colon;
    int o = 0;

    colon = strrchr(name, ':');
    if (colon) p = colon + 1;

    while (*p) {
        char part[256];
        int n = 0;
        while (*p == '/' || *p == '\\' || (UBYTE)*p == 0xFF) p++;
        while (*p && *p != '/' && *p != '\\' && (UBYTE)*p != 0xFF && n < 255) part[n++] = *p++;
        part[n] = '\0';
        if (n == 0 || strcmp(part, ".") == 0) continue;
        if (strcmp(part, "..") == 0) return FALSE;
        if (o + n + 2 >= (int)sizeof(out)) return FALSE;
        if (o) out[o++] = '/';
        memcpy(out + o, part, (size_t)n);
        o += n;
    }
    out[o] = '\0';
    if (o == 0) return FALSE;
    strcpy(name, out);
    return TRUE;
}

/* Create every drawer of "dir/a/b/" up to (not including) the last part
 * of rel, or all of it when whole is TRUE. */
static BOOL make_dirs(const char *dest, const char *rel, BOOL whole)
{
    char path[512];
    int base = (int)strlen(dest), i;
    BPTR l;

    if (base >= (int)sizeof(path) - 2) return FALSE;
    strcpy(path, dest);
    if (base > 0 && path[base - 1] != ':' && path[base - 1] != '/') path[base++] = '/';
    for (i = 0; rel[i] && base + i < (int)sizeof(path) - 1; i++) {
        path[base + i] = rel[i];
        if (rel[i] == '/') {
            path[base + i] = '\0';
            l = Lock((STRPTR)path, ACCESS_READ);
            if (!l) l = CreateDir((STRPTR)path);
            if (!l) return FALSE;
            UnLock(l);
            path[base + i] = '/';
        }
    }
    if (whole) {
        path[base + i] = '\0';
        l = Lock((STRPTR)path, ACCESS_READ);
        if (!l) l = CreateDir((STRPTR)path);
        if (!l) return FALSE;
        UnLock(l);
    }
    return TRUE;
}

/* ---- headers ----------------------------------------------------------- */

static ULONG le32(const UBYTE *p) { return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24); }
static UWORD le16(const UBYTE *p) { return (UWORD)(p[0] | (p[1] << 8)); }

typedef struct {
    char  method[6];
    ULONG packed;      /* data bytes after the header(s) */
    ULONG original;
    UWORD crc;
    BOOL  has_crc;
    char  name[256];
} Member;

/* Append extended headers' file/dir names (type 1 and 2). Each extended
 * header is <type><data...><next size (2)> and its size includes all. */
static BOOL read_ext_headers(LhaState *s, UWORD first_size, Member *m, char *dirpart, ULONG *ext_total)
{
    UBYTE buf[256 + 3];
    UWORD size = first_size;
    while (size) {
        if (size < 3) return FALSE;
        *ext_total += size;
        if (size <= sizeof(buf)) {
            if (!raw_read(s, buf, size)) return FALSE;
            if (buf[0] == 0x01 || buf[0] == 0x02) {
                int n = size - 3;
                char *dst = (buf[0] == 0x01) ? m->name : dirpart;
                if (n > 255) n = 255;
                memcpy(dst, buf + 1, (size_t)n);
                dst[n] = '\0';
            }
            size = le16(buf + size - 2);
        } else {
            /* long, uninteresting header (comment, ACL...): skip it */
            UWORD left = size - 2;
            while (left--) if (raw_byte(s) < 0) return FALSE;
            if (!raw_read(s, buf, 2)) return FALSE;
            size = le16(buf);
        }
    }
    return TRUE;
}

/* Read one member header. Returns 1 = member, 0 = end of archive, -1 = bad. */
static int read_header(LhaState *s, Member *m)
{
    UBYTE h[256 + 32];
    char dirpart[256];
    int c, level;
    ULONG ext_total = 0;

    dirpart[0] = '\0';
    m->name[0] = '\0';
    c = raw_byte(s);
    if (c <= 0) return 0;              /* 0 byte or EOF: end of archive */
    h[0] = (UBYTE)c;
    if (!raw_read(s, h + 1, 21)) return -1;
    memcpy(m->method, h + 2, 5);
    m->method[5] = '\0';
    if (m->method[0] != '-' || m->method[1] != 'l' || m->method[4] != '-') return -1;
    m->packed = le32(h + 7);
    m->original = le32(h + 11);
    level = h[20];

    if (level == 0 || level == 1) {
        int hdrsize = h[0], namelen;
        if (hdrsize < 22) return -1;
        if (!raw_read(s, h + 22, (ULONG)hdrsize + 2 - 22)) return -1;
        namelen = h[21];
        if (22 + namelen + 2 > hdrsize + 2) return -1;
        memcpy(m->name, h + 22, (size_t)namelen);
        m->name[namelen] = '\0';           /* stops at an Amiga file comment too */
        m->crc = le16(h + 22 + namelen);
        m->has_crc = TRUE;
        if (level == 1) {
            UWORD next = le16(h + hdrsize);
            if (!read_ext_headers(s, next, m, dirpart, &ext_total)) return -1;
            if (ext_total > m->packed) return -1;
            m->packed -= ext_total;        /* level 1 counts them as packed data */
        }
    } else if (level == 2) {
        UWORD total = le16(h);
        UWORD next;
        if (total < 26) return -1;
        if (!raw_read(s, h + 22, 4)) return -1;
        m->crc = le16(h + 21);
        m->has_crc = TRUE;
        next = le16(h + 24);
        if (!read_ext_headers(s, next, m, dirpart, &ext_total)) return -1;
        /* a level-2 header may be padded by one byte */
        if (26 + ext_total < total) {
            ULONG pad = total - 26 - ext_total;
            while (pad--) if (raw_byte(s) < 0) return -1;
        }
    } else {
        return -1;
    }

    if (dirpart[0]) {
        char full[512];
        int dl = (int)strlen(dirpart);
        snprintf(full, sizeof(full), "%s%s%s", dirpart,
                 (dl && ((UBYTE)dirpart[dl - 1] == 0xFF || dirpart[dl - 1] == '/')) ? "" : "/",
                 m->name);
        strncpy(m->name, full, sizeof(m->name) - 1);
        m->name[sizeof(m->name) - 1] = '\0';
    }
    return 1;
}

/* ---- main entry ---------------------------------------------------------- */

static void set_bad(char *bad_name, int bad_len, const char *name)
{
    if (bad_name && bad_len > 0) {
        strncpy(bad_name, name ? name : "", (size_t)bad_len - 1);
        bad_name[bad_len - 1] = '\0';
    }
}

int lm_lha_extract(const char *archive, const char *dest_dir, LMLhaPoll poll,
                   char *bad_name, int bad_len)
{
    LhaState *s;
    Member m;
    int rc = LM_LHA_OK, hr;
    struct FileInfoBlock *fib;

    if (!crc_ready) crc_init();
    set_bad(bad_name, bad_len, "");

    s = (LhaState *)AllocVec(sizeof(LhaState), MEMF_ANY | MEMF_CLEAR);
    if (!s) return LM_LHA_MEMORY;
    s->win = (UBYTE *)AllocVec(OUT_MAX, MEMF_ANY);
    if (!s->win) { FreeVec(s); return LM_LHA_MEMORY; }

    s->fh = Open((STRPTR)archive, MODE_OLDFILE);
    if (!s->fh) { FreeVec(s->win); FreeVec(s); return LM_LHA_OPEN; }

    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib) {
        if (ExamineFH(s->fh, fib)) s->arc_total = (ULONG)fib->fib_Size;
        FreeDosObject(DOS_FIB, fib);
    }

    if (!make_dirs(dest_dir, "", TRUE)) rc = LM_LHA_WRITE;

    while (rc == LM_LHA_OK) {
        char path[512];
        int dicbit = -1;
        BOOL is_dir;

        hr = read_header(s, &m);
        if (hr == 0) break;
        if (hr < 0) { rc = LM_LHA_FORMAT; set_bad(bad_name, bad_len, m.name); break; }

        is_dir = (strcmp(m.method, "-lhd-") == 0);
        if (!clean_path(m.name)) {
            if (is_dir && m.packed == 0) continue;     /* "./" style entry */
            rc = LM_LHA_PATH; set_bad(bad_name, bad_len, m.name); break;
        }
        snprintf(path, sizeof(path), "%s%s%s", dest_dir,
                 (dest_dir[0] && dest_dir[strlen(dest_dir) - 1] != ':' &&
                  dest_dir[strlen(dest_dir) - 1] != '/') ? "/" : "", m.name);

        if (is_dir) {
            if (!make_dirs(dest_dir, m.name, TRUE)) { rc = LM_LHA_WRITE; set_bad(bad_name, bad_len, m.name); }
            /* skip any data a directory entry claims */
            while (m.packed--) if (raw_byte(s) < 0) break;
            continue;
        }

        if (strcmp(m.method, "-lh0-") == 0 || strcmp(m.method, "-lz4-") == 0) dicbit = 0;
        else if (strcmp(m.method, "-lh4-") == 0) dicbit = 12;
        else if (strcmp(m.method, "-lh5-") == 0) dicbit = 13;
        else if (strcmp(m.method, "-lh6-") == 0) dicbit = 15;
        else if (strcmp(m.method, "-lh7-") == 0) dicbit = 16;
        if (dicbit < 0) { rc = LM_LHA_METHOD; set_bad(bad_name, bad_len, m.name); break; }

        if (!make_dirs(dest_dir, m.name, FALSE)) { rc = LM_LHA_WRITE; set_bad(bad_name, bad_len, m.name); break; }
        s->out = Open((STRPTR)path, MODE_NEWFILE);
        if (!s->out) { rc = LM_LHA_WRITE; set_bad(bad_name, bad_len, m.name); break; }
        s->crc = 0;
        s->write_err = FALSE;
        s->in_left = m.packed;

        if (dicbit == 0) {
            UBYTE tmp[1024];
            ULONG left = m.packed;
            while (left) {
                ULONG n = left > sizeof(tmp) ? sizeof(tmp) : left, k;
                for (k = 0; k < n; k++) tmp[k] = packed_byte(s);
                flush_out(s, tmp, n);
                left -= n;
                if (poll && !poll(s->arc_done, s->arc_total)) { rc = LM_LHA_CANCELLED; break; }
            }
        } else if (m.original > 0) {
            if (!decode_lzh(s, dicbit, m.original, poll))
                rc = s->bad ? LM_LHA_FORMAT : LM_LHA_CANCELLED;
        }
        /* skip whatever the decoder left of this member */
        while (s->in_left) packed_byte(s);

        Close(s->out);
        s->out = 0;
        if (rc == LM_LHA_OK && s->write_err) rc = LM_LHA_WRITE;
        if (rc == LM_LHA_OK && m.has_crc && s->crc != m.crc) rc = LM_LHA_CRC;
        if (rc != LM_LHA_OK) {
            DeleteFile((STRPTR)path);
            set_bad(bad_name, bad_len, m.name);
        }
        if (rc == LM_LHA_OK && poll && !poll(s->arc_done, s->arc_total)) rc = LM_LHA_CANCELLED;
    }

    Close(s->fh);
    FreeVec(s->win);
    FreeVec(s);
    return rc;
}
