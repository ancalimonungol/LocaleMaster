/*
 * lm_update.c - Aminet checks and installs.
 *
 * Check: GET aminet.net/<dir>/<Name>.readme and read its "Version:" line.
 *
 * Install / update:
 *   1. GET aminet.net/<dir>/<Name>.lha  ->  PROGDIR:Downloads/<Name>.lha
 *   2. unpack it                        ->  PROGDIR:Downloads/<Name>/
 *   3. run <Name>/Install-<Name> with the Commodore Installer, with
 *        ENV:LocaleMaster/InstallDir   where the tool's drawer belongs
 *        ENV:LocaleMaster/Components   extras to tick (KeymapSwitch)
 *      The installer stays in charge of what goes where (CPU builds,
 *      classes, catalogs, help), and records the program's path in
 *      ENVARC:LocaleMaster/Paths/<Program>.
 *   4. rescan; delete the download unless "Keep Downloaded Archives".
 *
 * With ENV:LocaleMaster/Mirror set, steps 1 and the check read
 * <mirror>/<Name>.lha and <Name>.readme instead (no network; the
 * mirror's archive is never deleted).
 *
 * InstallDir: the parent of the tool's current drawer when it is already
 * installed (so an update replaces it where it is), otherwise PROGDIR:
 * (the suite drawer). For LocaleMaster itself: the parent of PROGDIR:.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/var.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/wb.h>

#include <stdio.h>
#include <string.h>

#include "lm_update.h"
#include "lm_tools.h"
#include "lm_net.h"
#include "lm_lha.h"
#include "lm_gui.h"
#include "lm_locale.h"
#include "lm_version.h"

#define WORK_DIR "PROGDIR:Downloads"

extern struct Library *WorkbenchBase;

BOOL lm_self_updated = FALSE;

/* ---- progress callbacks -------------------------------------------------- */

static BOOL poll_bytes(ULONG done, ULONG total)
{
    lm_gui_progress(done, total);
    return lm_gui_poll();
}

static BOOL poll_check(ULONG done, ULONG total)
{
    return lm_gui_poll();
}

/* ---- local mirror -------------------------------------------------------- */

BOOL lm_update_mirror(char *out, int out_len)
{
    LONG n = GetVar((STRPTR)"LocaleMaster/Mirror", (STRPTR)out, out_len, 0);
    if (n <= 0 || n >= out_len - 1) { out[0] = '\0'; return FALSE; }
    return TRUE;
}

/* "<mirror>/<Name><ext>" */
static void mirror_file(const char *mirror, const char *name, const char *ext,
                        char *out, int out_len)
{
    char leaf[64];
    strncpy(out, mirror, (size_t)out_len - 1);
    out[out_len - 1] = '\0';
    snprintf(leaf, sizeof(leaf), "%s%s", name, ext);
    AddPart((STRPTR)out, (STRPTR)leaf, (ULONG)out_len);
}

/* Read a mirror readme into buf (NUL-terminated). LM_GET_OK or LM_GET_NOT_FOUND. */
static int mirror_read(const char *path, char *buf, ULONG size)
{
    BPTR fh = Open((STRPTR)path, MODE_OLDFILE);
    LONG n;
    if (!fh) return LM_GET_NOT_FOUND;
    n = Read(fh, buf, (LONG)size - 1);
    Close(fh);
    if (n < 0) n = 0;
    buf[n] = '\0';
    return LM_GET_OK;
}

/* ---- version check --------------------------------------------------------- */

/* "Version:      1.0" -> "1.0" */
static BOOL readme_version(const char *text, char *out, int out_len)
{
    const char *p = text;
    while (p && *p) {
        if (strncmp(p, "Version:", 8) == 0) {
            int n = 0;
            p += 8;
            while (*p == ' ' || *p == '\t') p++;
            while (*p && *p != '\r' && *p != '\n' && *p != ' ' && n < out_len - 1) out[n++] = *p++;
            out[n] = '\0';
            return n > 0;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return FALSE;
}

void lm_check_updates(BOOL quiet)
{
    char *text;
    char path[300], err[160], msg[256], mirror[256];
    int i, rc = LM_GET_OK;
    ULONG got;
    BOOL local = lm_update_mirror(mirror, sizeof(mirror));

    err[0] = '\0';
    if (!local && !lm_net_stack_present()) {
        lm_gui_status(lm_str(LMMSG_ST_NO_NETWORK));
        if (!quiet) lm_gui_request(lm_str(LMMSG_ST_NO_NETWORK), lm_str(LMMSG_REQ_OK), NULL, NULL);
        return;
    }
    text = (char *)AllocVec(8192, MEMF_ANY);
    if (!text) return;

    lm_net_set_https(lm_opt_use_https);
    lm_gui_busy(TRUE);
    lm_gui_status(lm_str(LMMSG_ST_CHECKING));

    for (i = 0; i < LM_PKG_COUNT; i++) {
        LMPackageState *st = &lm_pkg_state[i];
        lm_gui_progress((ULONG)i, LM_PKG_COUNT);
        if (local) {
            mirror_file(mirror, lm_packages[i].name, ".readme", path, sizeof(path));
            rc = mirror_read(path, text, 8192);
        } else {
            snprintf(path, sizeof(path), "/%s/%s.readme", lm_packages[i].aminet, lm_packages[i].name);
            rc = lm_http_get(LM_AMINET_HOST, path, NULL, text, 8192, &got, poll_check, err, sizeof(err));
        }
        if (rc == LM_GET_CANCELLED) {
            break;
        } else if (rc == LM_GET_OK && readme_version(text, st->latest, sizeof(st->latest))) {
            st->net = LM_NET_OK;
        } else if (rc == LM_GET_NOT_FOUND || rc == LM_GET_OK) {
            st->net = LM_NET_NOT_FOUND;
            st->latest[0] = '\0';
        } else {
            st->net = LM_NET_ERROR;
            break;                              /* the network is down: stop here */
        }
        if (!lm_gui_poll()) { rc = LM_GET_CANCELLED; break; }
    }
    for (; i < LM_PKG_COUNT; i++)
        if (lm_pkg_state[i].net == LM_NET_UNKNOWN) lm_pkg_state[i].net = LM_NET_ERROR;

    lm_gui_progress(0, 0);
    lm_gui_busy(FALSE);
    lm_gui_refresh();

    if (rc == LM_GET_CANCELLED) {
        lm_gui_status(lm_str(LMMSG_ST_CANCELLED));
    } else if (rc != LM_GET_OK && rc != LM_GET_NOT_FOUND) {
        snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_CHECK_FAILED), err);
        lm_gui_status(msg);
    } else {
        int n = lm_updates_count();
        if (n == 0) lm_gui_status(lm_str(LMMSG_ST_CHECK_DONE_NONE));
        else {
            snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_CHECK_DONE_SOME), (long)n);
            lm_gui_status(msg);
        }
    }
    FreeVec(text);
}

/* ---- file helpers ---------------------------------------------------------- */

/* Delete a drawer and everything in it. Rescans after every deletion, so
 * the directory is never changed under a running ExNext. Returns TRUE when
 * the target was deleted (or already absent), FALSE if an entry could not be
 * removed so callers break out cleanly instead of looping forever. */
static BOOL delete_tree(const char *path)
{
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    BPTR lock;
    BOOL ok = TRUE;
    if (!fib) return FALSE;
    for (;;) {
        char child[512];
        BOOL found = FALSE, is_dir = FALSE;
        lock = Lock((STRPTR)path, ACCESS_READ);
        if (!lock) break;
        if (Examine(lock, fib) && fib->fib_DirEntryType > 0) {
            if (ExNext(lock, fib)) {
                found = TRUE;
                is_dir = (fib->fib_DirEntryType > 0) ? TRUE : FALSE;
                strncpy(child, path, sizeof(child) - 1);
                child[sizeof(child) - 1] = '\0';
                if (!AddPart((STRPTR)child, (STRPTR)fib->fib_FileName, sizeof(child))) {
                    ok = FALSE;
                    found = FALSE;
                }
            }
        }
        UnLock(lock);
        if (!found) break;
        if (is_dir) {
            if (!delete_tree(child)) { ok = FALSE; break; }
        } else {
            SetProtection((STRPTR)child, 0);
            if (!DeleteFile((STRPTR)child)) { ok = FALSE; break; }
        }
    }
    FreeDosObject(DOS_FIB, fib);
    if (!ok) return FALSE;
    SetProtection((STRPTR)path, 0);
    if (!DeleteFile((STRPTR)path)) {
        if (IoErr() != ERROR_OBJECT_NOT_FOUND) return FALSE;
    }
    return TRUE;
}

static void ensure_dir(const char *path)
{
    BPTR l = Lock((STRPTR)path, ACCESS_READ);
    if (!l) l = CreateDir((STRPTR)path);
    if (l) UnLock(l);
}

static BOOL find_installer(char *out, int out_len)
{
    static const char *const cands[] = {
        "SYS:Utilities/Installer", "C:Installer", "SYS:System/Installer", "SYS:Tools/Installer", NULL
    };
    int i;
    for (i = 0; cands[i]; i++) {
        if (lm_exists(cands[i])) {
            strncpy(out, cands[i], (size_t)out_len - 1);
            out[out_len - 1] = '\0';
            return TRUE;
        }
    }
    return FALSE;
}

/* The drawer a package's installer should create its drawer in. */
static BOOL install_dir_for(int pkg, char *out, int out_len)
{
    int t;
    if (pkg == LM_PKG_SELF) return lm_suite_parent_dir(out, out_len);
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        if (lm_tools[t].package == pkg && lm_tool_installed(t)) {
            char tmp[256];
            STRPTR pp;
            strcpy(tmp, lm_tool_state[t].path);
            pp = PathPart((STRPTR)tmp); *pp = '\0';   /* .../Tools/FontMaster */
            pp = PathPart((STRPTR)tmp); *pp = '\0';   /* .../Tools            */
            if (tmp[0]) {
                strncpy(out, tmp, (size_t)out_len - 1);
                out[out_len - 1] = '\0';
                if (out[strlen(out) - 1] == ':' || lm_exists(out)) return TRUE;
            }
        }
    }
    return lm_suite_dir(out, out_len);
}

/* Extras to tick: those of tools in the package that are installed, plus
 * the one asked for. */
static void components_for(int pkg, int want_tool, char *out, int out_len)
{
    int t;
    out[0] = '\0';
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        if (lm_tools[t].package != pkg || !lm_tools[t].components) continue;
        if (t == want_tool || lm_tool_installed(t)) {
            if (out[0] && (int)strlen(out) < out_len - 2) strcat(out, " ");
            if ((int)(strlen(out) + strlen(lm_tools[t].components)) < out_len - 1)
                strcat(out, lm_tools[t].components);
        }
    }
}

/* ---- install --------------------------------------------------------------- */

BOOL lm_install_package(int pkg, int want_tool)
{
    const LMPackageDef *pd = &lm_packages[pkg];
    char archive[256], xdir[256], sdir[300], script[64], url[128];
    char err[160], bad[128], msg[300], installer[64], dest[256], comps[64], cmd[512];
    char mirror[256];
    BOOL ok = FALSE;
    BOOL local = lm_update_mirror(mirror, sizeof(mirror));
    int rc;

    lm_net_set_https(lm_opt_use_https);
    ensure_dir(WORK_DIR);
    if (local) mirror_file(mirror, pd->name, ".lha", archive, sizeof(archive));
    else snprintf(archive, sizeof(archive), WORK_DIR "/%s.lha", pd->name);
    snprintf(xdir, sizeof(xdir), WORK_DIR "/%s", pd->name);
    snprintf(url, sizeof(url), "/%s/%s.lha", pd->aminet, pd->name);

    lm_gui_busy(TRUE);

    /* 1. download */
    snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_DOWNLOADING), pd->name);
    lm_gui_status(msg);
    if (local) rc = lm_exists(archive) ? LM_GET_OK : LM_GET_NOT_FOUND;   /* the mirror's copy, no download */
    else rc = lm_http_get(LM_AMINET_HOST, url, archive, NULL, 0, NULL, poll_bytes, err, sizeof(err));
    if (rc != LM_GET_OK) {
        lm_gui_progress(0, 0);
        lm_gui_busy(FALSE);
        if (rc == LM_GET_NOT_FOUND)
            lm_pkg_state[pkg].net = LM_NET_NOT_FOUND;
        lm_gui_refresh();
        if (rc == LM_GET_CANCELLED) { lm_gui_status(lm_str(LMMSG_ST_CANCELLED)); return FALSE; }
        if (rc == LM_GET_NOT_FOUND) {
            lm_gui_request(lm_str(LMMSG_REQ_NOT_ON_AMINET), lm_str(LMMSG_REQ_OK), pd->name, NULL);
        } else {
            lm_gui_request(lm_str(LMMSG_REQ_DOWNLOAD_FAILED), lm_str(LMMSG_REQ_OK), pd->name, err);
        }
        lm_gui_status(lm_str(LMMSG_ST_READY));
        return FALSE;
    }

    /* 2. unpack */
    snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_UNPACKING), pd->name);
    lm_gui_status(msg);
    delete_tree(xdir);
    rc = lm_lha_extract(archive, xdir, poll_bytes, bad, sizeof(bad));
    lm_gui_progress(0, 0);
    if (rc != LM_LHA_OK) {
        lm_gui_busy(FALSE);
        lm_gui_refresh();
        if (rc == LM_LHA_CANCELLED) lm_gui_status(lm_str(LMMSG_ST_CANCELLED));
        else {
            lm_gui_request(lm_str(LMMSG_REQ_UNPACK_FAILED), lm_str(LMMSG_REQ_OK), pd->name, bad);
            lm_gui_status(lm_str(LMMSG_ST_READY));
        }
        goto cleanup;
    }

    /* 3. installer */
    snprintf(sdir, sizeof(sdir), "%s/%s", xdir, pd->name);
    snprintf(script, sizeof(script), "Install-%s", pd->name);
    snprintf(msg, sizeof(msg), "%s/%s", sdir, script);
    if (!lm_exists(msg)) {
        lm_gui_busy(FALSE);
        lm_gui_refresh();
        lm_gui_request(lm_str(LMMSG_REQ_UNPACK_FAILED), lm_str(LMMSG_REQ_OK), pd->name, script);
        lm_gui_status(lm_str(LMMSG_ST_READY));
        goto cleanup;
    }
    if (!find_installer(installer, sizeof(installer))) {
        lm_gui_busy(FALSE);
        lm_gui_refresh();
        lm_gui_request(lm_str(LMMSG_REQ_NO_INSTALLER), lm_str(LMMSG_REQ_OK), NULL, NULL);
        lm_gui_status(lm_str(LMMSG_ST_READY));
        goto cleanup;
    }

    if (!install_dir_for(pkg, dest, sizeof(dest))) dest[0] = '\0';
    components_for(pkg, want_tool, comps, sizeof(comps));
    SetVar((STRPTR)"LocaleMaster/InstallDir", (STRPTR)dest, -1, GVF_GLOBAL_ONLY);
    SetVar((STRPTR)"LocaleMaster/Components", (STRPTR)comps, -1, GVF_GLOBAL_ONLY);

    snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_INSTALLING), pd->name);
    lm_gui_status(msg);
    snprintf(cmd, sizeof(cmd),
             "\"%s\" \"%s\" APPNAME \"%s\" MINUSER AVERAGE DEFUSER AVERAGE",
             installer, script, pd->name);
    {
        BPTR dir = Lock((STRPTR)sdir, ACCESS_READ);
        BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE);
        BPTR out = Open((STRPTR)"NIL:", MODE_NEWFILE);
        LONG res = -1;
        if (dir && in && out) {
            BPTR old = CurrentDir(dir);
            res = SystemTags((STRPTR)cmd,
                             SYS_Input, (ULONG)in,
                             SYS_Output, (ULONG)out,
                             NP_StackSize, 32768,
                             TAG_DONE);
            CurrentDir(old);
            /* Synchronous SystemTags (!SYS_Asynch) does NOT close in/out. */
        }
        if (in) Close(in);
        if (out) Close(out);
        if (dir) UnLock(dir);
        ok = (res == 0) ? TRUE : FALSE;
    }
    DeleteVar((STRPTR)"LocaleMaster/InstallDir", GVF_GLOBAL_ONLY);
    DeleteVar((STRPTR)"LocaleMaster/Components", GVF_GLOBAL_ONLY);

    lm_tools_scan();
    lm_gui_busy(FALSE);
    lm_gui_refresh();
    if (ok && pkg == LM_PKG_SELF) lm_self_updated = TRUE;
    if (ok) {
        snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_INSTALLED), pd->name);
        lm_gui_status(msg);
    } else {
        lm_gui_status(lm_str(LMMSG_ST_READY));
        lm_gui_request(lm_str(LMMSG_REQ_INSTALLER_FAILED), lm_str(LMMSG_REQ_OK), pd->name, NULL);
    }

cleanup:
    if (!lm_opt_keep_downloads) {
        delete_tree(xdir);
        if (!local) DeleteFile((STRPTR)archive);   /* never the mirror's copy */
        DeleteFile((STRPTR)WORK_DIR);   /* only goes when empty */
    }
    return ok;
}

void lm_update_all(void)
{
    BOOL want[LM_PKG_COUNT];
    int i, n = 0;
    for (i = 0; i < LM_PKG_COUNT; i++) want[i] = FALSE;
    for (i = 0; i < LM_TOOL_COUNT; i++)
        if (lm_tool_update_available(i)) want[lm_tools[i].package] = TRUE;
    for (i = 0; i < LM_PKG_COUNT; i++) if (want[i]) n++;
    if (lm_self_update_available()) n++;
    if (n == 0) {
        lm_gui_request(lm_str(LMMSG_REQ_UPDATE_ALL_NONE), lm_str(LMMSG_REQ_OK), NULL, NULL);
        return;
    }
    for (i = 0; i < LM_PKG_COUNT; i++) {
        if (i == LM_PKG_SELF || !want[i]) continue;
        if (!lm_install_package(i, -1)) return;     /* stop at the first failure or cancel */
    }
    if (lm_self_update_available()) lm_install_package(LM_PKG_SELF, -1);
}

/* ---- launch ------------------------------------------------------------------ */

BOOL lm_launch_tool(int tool)
{
    const char *path = lm_tool_state[tool].path;
    char msg[300];
    BOOL ok = FALSE;

    if (!path[0]) return FALSE;
    snprintf(msg, sizeof(msg), lm_str(LMMSG_ST_LAUNCHING), lm_tools[tool].name);
    lm_gui_status(msg);

    /* as a Workbench double-click: tool types, stack, PROGDIR: all right */
    if (WorkbenchBase && WorkbenchBase->lib_Version >= 44)
        ok = OpenWorkbenchObjectA((STRPTR)path, NULL) ? TRUE : FALSE;

    if (!ok) {
        char cmd[300], dir[256];
        BPTR l;
        STRPTR pp;
        strcpy(dir, path);
        pp = PathPart((STRPTR)dir); *pp = '\0';
        snprintf(cmd, sizeof(cmd), "Run >NIL: <NIL: \"%s\"", path);
        l = Lock((STRPTR)dir, ACCESS_READ);
        if (l) {
            BPTR old = CurrentDir(l);
            BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE);
            BPTR out = Open((STRPTR)"NIL:", MODE_NEWFILE);
            if (in && out) {
                ok = (SystemTags((STRPTR)cmd, SYS_Input, (ULONG)in, SYS_Output, (ULONG)out,
                                 TAG_DONE) == 0) ? TRUE : FALSE;
                /* Synchronous SystemTags (!SYS_Asynch) does NOT close in/out. */
            }
            if (in) Close(in);
            if (out) Close(out);
            CurrentDir(old);
            UnLock(l);
        }
    }
    if (!ok) {
        lm_gui_request(lm_str(LMMSG_REQ_LAUNCH_FAILED), lm_str(LMMSG_REQ_OK), path, NULL);
        lm_gui_status(lm_str(LMMSG_ST_READY));
    }
    return ok;
}
