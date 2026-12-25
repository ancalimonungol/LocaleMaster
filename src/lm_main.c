/*
 * LocaleMaster - the Amiga localisation suite launcher and updater.
 *
 * Starts CatalogMaster, FontMaster, KeymapMaster, VirtKey and KeymapSwitch,
 * shows which are installed and at which version, and installs or updates
 * them (and itself) from Aminet by running each tool's own installer.
 *
 * Source layout:
 *   lm_main.c    start-up, libraries, shutdown
 *   lm_gui.c     the window (cards, status bar, menus, help)
 *   lm_tools.c   suite table, installed-tool detection, versions
 *   lm_update.c  Aminet checks, install/update, launching
 *   lm_net.c     HTTP(S) GET on AICore's transport
 *   lm_lha.c     LhA extraction
 *   lm_locale.c  catalog strings
 */

#include <stddef.h>
#include <exec/types.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>

#include "lm_gui.h"
#include "lm_tools.h"
#include "lm_net.h"
#include "lm_locale.h"
#include "lm_version.h"

/* icon.library is opened here at v44 (DrawIconStateA, GetIconTagList),
 * not by -lauto, so an older icon.library only means no card icons. */
struct Library *IconBase = NULL;

static const char g_ver[] = "$VER: " LM_NAME " " LM_VERSION_STR " (" LM_DATE_STR ")";

/* A big enough stack for ReAction, AmiSSL and the LhA decoder. */
size_t __stack = 32768;

static void ensure_env_dirs(void)
{
    static const char *const dirs[] = {
        "ENV:LocaleMaster", "ENV:LocaleMaster/Paths", "ENV:LocaleMaster/Versions",
        "ENVARC:LocaleMaster", "ENVARC:LocaleMaster/Paths", NULL
    };
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR old = me->pr_WindowPtr;
    int i;
    me->pr_WindowPtr = (APTR)-1L;
    for (i = 0; dirs[i]; i++) {
        BPTR l = Lock((STRPTR)dirs[i], ACCESS_READ);
        if (!l) l = CreateDir((STRPTR)dirs[i]);
        if (l) UnLock(l);
    }
    me->pr_WindowPtr = old;
}

int main(int argc, char **argv)
{
    int rc = 0;
    if (((struct Library *)SysBase)->lib_Version < 39) return 20;

    IconBase = OpenLibrary((STRPTR)"icon.library", 44);
    if (!IconBase) IconBase = OpenLibrary((STRPTR)"icon.library", 37);

    lm_locale_open();
    ensure_env_dirs();
    lm_tools_scan();

    if (lm_gui_open()) {
        lm_gui_startup_check();
        lm_gui_run();
    } else {
        rc = 20;
    }
    lm_gui_close();

    lm_net_cleanup();
    lm_locale_close();
    if (IconBase) CloseLibrary(IconBase);
    IconBase = NULL;
    if (rc < 0) PutStr((STRPTR)g_ver);   /* keeps $VER in the binary */
    return rc;
}
