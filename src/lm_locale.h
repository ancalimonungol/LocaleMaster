/*
 * lm_locale.h - locale.library string IDs for LocaleMaster.
 *
 * The enum order is the catalog ID order. tools/gen_catalog.py builds
 * Catalogs/LocaleMaster.cd and LocaleMaster_blank.ct from this enum and the
 * English defaults in lm_locale.c, so those two lists must stay in step.
 */
#ifndef LM_LOCALE_H
#define LM_LOCALE_H

#include <exec/types.h>

enum {
    /* Window */
    LMMSG_WIN_TITLE = 0,
    LMMSG_SCREEN_TITLE,
    LMMSG_HEADER_TITLE,
    LMMSG_HEADER_SUBTITLE,
    LMMSG_BTN_CHECK,
    LMMSG_BTN_CANCEL,

    /* Tool descriptions */
    LMMSG_DESC_CATALOG,
    LMMSG_DESC_FONT,
    LMMSG_DESC_KEYMAP,
    LMMSG_DESC_VIRTKEY,
    LMMSG_DESC_KSWITCH,

    /* Card buttons */
    LMMSG_BTN_LAUNCH,
    LMMSG_BTN_START,
    LMMSG_BTN_INSTALL,
    LMMSG_BTN_UPDATE,
    LMMSG_BTN_REINSTALL,

    /* Card version line */
    LMMSG_VER_NOT_INSTALLED,
    LMMSG_VER_INSTALLED,
    LMMSG_VER_UPDATE,
    LMMSG_VER_UP_TO_DATE,
    LMMSG_VER_NOT_ON_AMINET,
    LMMSG_VER_UNKNOWN,

    /* Footer: LocaleMaster itself */
    LMMSG_SELF_VERSION,
    LMMSG_SELF_UPDATE_BTN,

    /* Status bar */
    LMMSG_ST_READY,
    LMMSG_ST_CHECKING,
    LMMSG_ST_CHECK_DONE_NONE,
    LMMSG_ST_CHECK_DONE_SOME,
    LMMSG_ST_CHECK_FAILED,
    LMMSG_ST_NO_NETWORK,
    LMMSG_ST_DOWNLOADING,
    LMMSG_ST_UNPACKING,
    LMMSG_ST_INSTALLING,
    LMMSG_ST_INSTALLED,
    LMMSG_ST_CANCELLED,
    LMMSG_ST_LAUNCHING,

    /* Requesters */
    LMMSG_REQ_TITLE,
    LMMSG_REQ_OK,
    LMMSG_REQ_YES_NO,
    LMMSG_REQ_LAUNCH_FAILED,
    LMMSG_REQ_DOWNLOAD_FAILED,
    LMMSG_REQ_UNPACK_FAILED,
    LMMSG_REQ_NO_INSTALLER,
    LMMSG_REQ_INSTALLER_FAILED,
    LMMSG_REQ_NOT_ON_AMINET,
    LMMSG_REQ_RESTART,
    LMMSG_REQ_ABOUT,
    LMMSG_REQ_UPDATE_ALL_NONE,

    /* Menus */
    LMMSG_MENU_PROJECT,
    LMMSG_MENU_CHECK,
    LMMSG_MENU_UPDATE_ALL,
    LMMSG_MENU_OPEN_DRAWER,
    LMMSG_MENU_ABOUT,
    LMMSG_MENU_QUIT,
    LMMSG_MENU_SETTINGS,
    LMMSG_MENU_CHECK_AT_START,
    LMMSG_MENU_USE_HTTPS,
    LMMSG_MENU_KEEP_DOWNLOADS,
    LMMSG_MENU_HELP,
    LMMSG_MENU_GUIDE,

    /* Help requester when the guide is missing */
    LMMSG_HELP_NOT_FOUND_TITLE,
    LMMSG_HELP_NOT_FOUND_MSG,

    /* Errors (status bar detail) */
    LMMSG_ERR_NO_TCPIP,
    LMMSG_ERR_RESOLVE,
    LMMSG_ERR_CONNECT,
    LMMSG_ERR_HTTP,
    LMMSG_ERR_WRITE,
    LMMSG_ERR_STALLED,

    /* Tooltips */
    LMMSG_HINT_CHECK,
    LMMSG_HINT_CANCEL,
    LMMSG_HINT_SELF,
    LMMSG_HINT_STATUS,
    LMMSG_HINT_GAUGE,
    LMMSG_HINT_LAUNCH,
    LMMSG_HINT_ACTION,
    LMMSG_HINT_ICON,

    LMMSG_COUNT
};

void        lm_locale_open(void);
void        lm_locale_close(void);
const char *lm_str(ULONG id);

#endif /* LM_LOCALE_H */
