/*
 * lm_locale.c - locale.library support for LocaleMaster.
 *
 * LocaleBase is defined here (NULL by default) so -lauto does not open
 * locale.library on its own. Without a catalog every string comes from the
 * English defaults below, in the order of the enum in lm_locale.h.
 *
 * Format strings: status-bar strings go through snprintf, requester strings
 * through EasyRequest (RawDoFmt). Both use only %s and %ld.
 */

#include <exec/types.h>
#include <utility/tagitem.h>
#include <libraries/locale.h>
#include <proto/exec.h>
#include <proto/locale.h>

#include "lm_locale.h"

struct LocaleBase *LocaleBase = NULL;
static struct Catalog *g_catalog = NULL;

static const char *const g_defaults[LMMSG_COUNT] = {
    /* Window */
    "LocaleMaster",
    "LocaleMaster - the Amiga localisation suite",
    "LocaleMaster",
    "Catalogs, fonts, keymaps and keyboards for every language",
    "Check for Updates",
    "Cancel",

    /* Tool descriptions */
    "Translates program catalogs, with AI help",
    "Creates, converts and edits bitmap and vector fonts",
    "Creates and edits keymaps, with a wizard and imports",
    "On-screen keyboard for Amiga, PC and Mac layouts",
    "Switches keymaps with a hotkey (part of VirtKey)",

    /* Card buttons */
    "Launch",
    "Start",
    "Install",
    "Update",
    "Reinstall",

    /* Card version line */
    "Not installed",
    "Version %s",
    "Version %s - %s available",
    "Version %s - up to date",
    "Version %s - not on Aminet yet",
    "Installed (version unknown)",

    /* Footer: LocaleMaster itself */
    "LocaleMaster %s",
    "Update LocaleMaster",

    /* Status bar */
    "Ready.",
    "Checking Aminet for new versions...",
    "Everything is up to date.",
    "Updates available: %ld.",
    "Could not reach Aminet: %s",
    "No TCP/IP stack is running, so Aminet cannot be checked.",
    "Downloading %s...",
    "Unpacking %s...",
    "Installing %s...",
    "%s is installed.",
    "Cancelled.",
    "Starting %s...",

    /* Requesters */
    "LocaleMaster",
    "OK",
    "Yes|No",
    "Could not start\n%s",
    "Could not download %s from Aminet.\n\n%s",
    "Could not unpack %s.\n\n%s",
    "No Installer was found.\n\nLocaleMaster runs the installer of each tool with\nthe Commodore Installer (SYS:Utilities/Installer).",
    "The %s installer did not finish.\n\nRun the update again to complete it.",
    "%s is not on Aminet yet.",
    "LocaleMaster has been updated.\n\nRestart it now?",
    "LocaleMaster %s (%s)\n\nThe Amiga localisation suite:\nCatalogMaster, FontMaster, KeymapMaster,\nVirtKey and KeymapSwitch.\n\nNew versions are fetched from Aminet.",
    "There is nothing to update.",

    /* Menus */
    "Project",
    "Check for Updates",
    "Update All",
    "Open Suite Drawer",
    "About...",
    "Quit",
    "Settings",
    "Check for Updates at Start",
    "Use HTTPS (needs AmiSSL)",
    "Keep Downloaded Archives",
    "Help",
    "LocaleMaster Guide...",

    /* Help requester when the guide is missing */
    "LocaleMaster Help",
    "LocaleMaster.guide was not found.\nIt belongs in the LocaleMaster drawer.",

    /* Errors */
    "no TCP/IP stack is running",
    "cannot find aminet.net (is the network up?)",
    "cannot connect to aminet.net",
    "Aminet answered with an error (HTTP %ld)",
    "cannot write the file (is the disk full?)",
    "the connection stopped",

    /* Tooltips */
    "Check Aminet for newer versions of LocaleMaster and installed tools.",
    "Cancel the active download, unpack, or installation.",
    "Download and install the latest LocaleMaster update.",
    "Current operation status and last result message.",
    "Progress of the active download or update.",
    "Launch this tool (or start the commodity).",
    "Install, update, or reinstall this tool from Aminet.",
    "Workbench icon preview (ghosted until the tool is installed).",
};

void lm_locale_open(void)
{
    if (!LocaleBase)
        LocaleBase = (struct LocaleBase *)OpenLibrary((STRPTR)"locale.library", 38);
    if (LocaleBase && !g_catalog) {
        g_catalog = OpenCatalog(NULL, (STRPTR)"LocaleMaster.catalog",
                                OC_BuiltInLanguage, (ULONG)"english",
                                TAG_DONE);
    }
}

void lm_locale_close(void)
{
    if (LocaleBase) {
        if (g_catalog) CloseCatalog(g_catalog);
        g_catalog = NULL;
        CloseLibrary((struct Library *)LocaleBase);
        LocaleBase = NULL;
    }
}

const char *lm_str(ULONG id)
{
    const char *def;
    if (id >= LMMSG_COUNT) return "";
    def = g_defaults[id];
    if (LocaleBase && g_catalog)
        return (const char *)GetCatalogStr(g_catalog, (LONG)id, (STRPTR)def);
    return def;
}
