/*
 * lm_gui.c - the LocaleMaster window.
 *
 *   +--------------------------------------------------------------+
 *   | LocaleMaster                              [Check for Updates] |
 *   | Catalogs, fonts, keymaps and keyboards for every language     |
 *   +--------------------------------------------------------------+
 *   | [icon] CatalogMaster                              [ Launch  ]  |
 *   |        Translates program catalogs, with AI help  [ Update  ]  |
 *   |        Version 1.0 - 1.1 available                             |
 *   |  ... one card per tool ...                                     |
 *   +--------------------------------------------------------------+
 *   | Ready.                               [#####    ] [ Cancel ]   |
 *   | LocaleMaster 1.0 - up to date          [Update LocaleMaster]  |
 *   +--------------------------------------------------------------+
 *
 * Card icons are the tools' own Workbench icons (the installed one, or a
 * copy in PROGDIR:Icons/Tools/ for tools not installed yet, drawn ghosted).
 * They are drawn into space gadgets. A space gadget clears itself whenever
 * it renders, and its render hook may run in input.device's task, so the
 * hook only marks the icon dirty and signals the window port; the main
 * loop redraws it (the FontMaster fm_gui_views.c pattern).
 *
 * On screens too low for five icon cards (640x200, 640x256) the cards are
 * built without icons.
 */

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/var.h>
#include <intuition/intuition.h>
#include <intuition/gadgetclass.h>
#include <intuition/imageclass.h>
#include <intuition/icclass.h>
#include <libraries/gadtools.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <graphics/text.h>

#include <classes/window.h>
#include <gadgets/layout.h>
#include <gadgets/button.h>
#include <gadgets/space.h>
#include <gadgets/fuelgauge.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/wb.h>
#include <proto/window.h>
#include <proto/layout.h>
#include <proto/button.h>
#include <proto/space.h>
#include <proto/fuelgauge.h>
#include <clib/alib_protos.h>

#include <stdio.h>
#include <string.h>

#include "lm_gui.h"
#include "lm_tools.h"
#include "lm_update.h"
#include "lm_net.h"
#include "lm_locale.h"
#include "lm_version.h"
#include "helpcore.h"
#include "tbc_ctxmenu.h"

struct Library *WindowBase    = NULL;
struct Library *LayoutBase    = NULL;
struct Library *ButtonBase    = NULL;
struct Library *SpaceBase     = NULL;
struct Library *FuelGaugeBase = NULL;

extern struct Library *IconBase;
extern struct Library *WorkbenchBase;

BOOL lm_opt_check_at_start = TRUE;
BOOL lm_opt_use_https      = FALSE;
BOOL lm_opt_keep_downloads = FALSE;

/* ---- gadget IDs ------------------------------------------------------------ */

enum {
    GID_CHECK = 1,
    GID_CANCEL,
    GID_SELF,
    GID_STATUS,
    GID_GAUGE,
    GID_LAUNCH0 = 10,
    GID_ACTION0 = 20,
    GID_ICON0   = 30
};

/* menu user data */
enum {
    MID_CHECK = 1, MID_UPDATE_ALL, MID_OPEN_DRAWER, MID_ABOUT, MID_QUIT,
    MID_CHECK_AT_START, MID_USE_HTTPS, MID_KEEP_DOWNLOADS,
    MID_GUIDE
};

/* ---- state -------------------------------------------------------------------- */

static Object        *g_win_obj = NULL;
static struct Window *g_win     = NULL;
static struct Screen *g_scr     = NULL;
static struct MsgPort *g_app_port = NULL;
static struct DiskObject *g_app_icon = NULL;

static Object *g_icon[LM_TOOL_COUNT];
static Object *g_ver[LM_TOOL_COUNT];
static Object *g_launch[LM_TOOL_COUNT];
static Object *g_action[LM_TOOL_COUNT];
static Object *g_card[LM_TOOL_COUNT];
static struct TbcCtx g_ctx;      /* context menus on the cards */
static int g_ctx_tool = -1;      /* card the current menu was built for */
static UWORD ctx_area(struct Window *win, WORD wx, WORD wy, APTR ud);
static WORD  ctx_build(UWORD kind, struct MSkinCtxItem *it, WORD max, WORD *total, APTR ud);
static Object *g_check_btn, *g_status, *g_gauge, *g_cancel, *g_self_txt, *g_self_btn;

static char g_ver_txt[LM_TOOL_COUNT][96];
static char g_self_txt_buf[96];
static char g_status_buf[200];

static struct DiskObject *g_dobj[LM_TOOL_COUNT];
static BOOL   g_dobj_ghost[LM_TOOL_COUNT];
static BOOL   g_dobj_loaded[LM_TOOL_COUNT];
static BOOL   g_dobj_inst[LM_TOOL_COUNT];
static char   g_dobj_path[LM_TOOL_COUNT][256];
static struct Hook g_icon_hook[LM_TOOL_COUNT];
static volatile ULONG g_icon_dirty = 0;
static volatile ULONG g_win_sigmask = 0;
static struct Task *g_main_task = NULL;
static BOOL   g_show_icons = FALSE;
static WORD   g_icon_w = 0, g_icon_h = 0;

static BOOL   g_busy = FALSE;
static BOOL   g_cancel_req = FALSE;
static BOOL   g_quit = FALSE;

static struct NewMenu g_menu[16];
static struct HintInfo g_hints[5 + LM_TOOL_COUNT * 3 + 1];

static HelpCoreCtx g_help;
static const char * const s_guide_paths[] = {
    "PROGDIR:LocaleMaster.guide",
    "HELP:english/LocaleMaster.guide",
    "LOCALE:Help/english/LocaleMaster.guide",
    "SYS:Locale/Help/english/LocaleMaster.guide",
    NULL
};

/* ---- settings ------------------------------------------------------------------- */

static BOOL get_bool_var(const char *name, BOOL def)
{
    char buf[8];
    if (GetVar((STRPTR)name, (STRPTR)buf, sizeof(buf), GVF_GLOBAL_ONLY) > 0)
        return (buf[0] == '1' || buf[0] == 'Y' || buf[0] == 'y') ? TRUE : FALSE;
    return def;
}

static void set_bool_var(const char *name, BOOL val)
{
    SetVar((STRPTR)name, (STRPTR)(val ? "1" : "0"), -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
}

static void load_settings(void)
{
    lm_opt_check_at_start = get_bool_var("LocaleMaster/CheckAtStart", TRUE);
    lm_opt_use_https      = get_bool_var("LocaleMaster/UseHTTPS", FALSE);
    lm_opt_keep_downloads = get_bool_var("LocaleMaster/KeepDownloads", FALSE);
}

/* ---- small helpers -------------------------------------------------------------- */

static void set_gad(Object *o, ULONG tag, ULONG val)
{
    if (!o) return;
    if (g_win) {
        if (SetGadgetAttrs((struct Gadget *)o, g_win, NULL, tag, val, TAG_DONE))
            RefreshGList((struct Gadget *)o, g_win, NULL, 1);
    } else {
        SetAttrs(o, tag, val, TAG_DONE);
    }
}

struct Window *lm_gui_window(void) { return g_win; }

LONG lm_gui_request(const char *body, const char *gadgets, const char *s1, const char *s2)
{
    struct EasyStruct es;
    ULONG args[2];
    args[0] = (ULONG)(s1 ? s1 : "");
    args[1] = (ULONG)(s2 ? s2 : "");
    es.es_StructSize   = sizeof(es);
    es.es_Flags        = 0;
    es.es_Title        = (STRPTR)lm_str(LMMSG_REQ_TITLE);
    es.es_TextFormat   = (STRPTR)body;
    es.es_GadgetFormat = (STRPTR)gadgets;
    return EasyRequestArgs(g_win, &es, NULL, args);
}

/* ---- icons ---------------------------------------------------------------------- */

static void set_win_sigmask(struct Window *win)
{
    ULONG mask = (win && win->UserPort) ? (1UL << win->UserPort->mp_SigBit) : 0UL;
    Forbid();
    g_win_sigmask = mask;
    Permit();
}

static ULONG __saveds icon_render_hook(__reg("a0") struct Hook *h,
                                        __reg("a2") Object *obj,
                                        __reg("a1") APTR msg)
{
    ULONG bit = (ULONG)h->h_Data;
    struct Task *task;
    ULONG sig;
    Forbid();
    g_icon_dirty |= bit;
    task = g_main_task;
    sig  = g_win_sigmask;
    if (task && sig)
        Signal(task, sig);
    Permit();
    return 0;
}

static void free_icons(void)
{
    int t;
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        if (g_dobj[t]) FreeDiskObject(g_dobj[t]);
        g_dobj[t] = NULL;
        g_dobj_ghost[t] = FALSE;
        g_dobj_loaded[t] = FALSE;
        g_dobj_inst[t] = FALSE;
        g_dobj_path[t][0] = '\0';
    }
}

/* The installed tool's icon, else the copy shipped with LocaleMaster.
 * Caches loaded DiskObjects and only reloads a tool's .info from disk when
 * its installed status or path actually changed. Returns bitmask of changed slots. */
static ULONG load_icons(void)
{
    int t;
    char name[280];
    ULONG changed = 0;
    if (!IconBase || IconBase->lib_Version < 44) return 0;
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        BOOL inst = lm_tool_installed(t);
        const char *path = inst ? lm_tool_state[t].path : "";
        if (g_dobj_loaded[t] && g_dobj_inst[t] == inst &&
            strcmp(g_dobj_path[t], path) == 0) {
            continue;
        }
        if (g_dobj[t]) {
            FreeDiskObject(g_dobj[t]);
            g_dobj[t] = NULL;
        }
        g_dobj_ghost[t] = FALSE;
        if (inst) {
            g_dobj[t] = GetIconTags((STRPTR)path,
                                       ICONGETA_Screen, (ULONG)g_scr,
                                       ICONGETA_FailIfUnavailable, TRUE,
                                       TAG_DONE);
        }
        if (!g_dobj[t]) {
            snprintf(name, sizeof(name), "PROGDIR:Icons/Tools/%s", lm_tools[t].name);
            g_dobj[t] = GetIconTags((STRPTR)name,
                                       ICONGETA_Screen, (ULONG)g_scr,
                                       ICONGETA_FailIfUnavailable, TRUE,
                                       TAG_DONE);
            g_dobj_ghost[t] = inst ? FALSE : TRUE;
        }
        g_dobj_loaded[t] = TRUE;
        g_dobj_inst[t] = inst;
        strncpy(g_dobj_path[t], path, sizeof(g_dobj_path[t]) - 1);
        g_dobj_path[t][sizeof(g_dobj_path[t]) - 1] = '\0';
        changed |= (1UL << t);
    }
    return changed;
}

static void icon_size(struct DiskObject *d, WORD *w, WORD *h)
{
    struct Rectangle r;
    *w = *h = 0;
    if (!d || !g_scr) return;
    if (GetIconRectangleA(&g_scr->RastPort, d, NULL, &r, NULL)) {
        *w = (WORD)(r.MaxX - r.MinX + 1);
        *h = (WORD)(r.MaxY - r.MinY + 1);
    }
}

static void draw_icon(int t)
{
    struct IBox *box = NULL;
    struct Rectangle r;
    WORD w, h, x, y;
    struct TagItem tags[4];

    if (!g_win || !g_show_icons || !g_icon[t] || !g_dobj[t]) return;
    GetAttr(SPACE_AreaBox, g_icon[t], (ULONG *)&box);
    if (!box || box->Width <= 0 || box->Height <= 0) return;
    if (!GetIconRectangleA(g_win->RPort, g_dobj[t], NULL, &r, NULL)) return;
    w = (WORD)(r.MaxX - r.MinX + 1);
    h = (WORD)(r.MaxY - r.MinY + 1);
    x = (WORD)(box->Left + (box->Width - w) / 2 - r.MinX);
    y = (WORD)(box->Top + (box->Height - h) / 2 - r.MinY);
    if (x < box->Left) x = box->Left;
    if (y < box->Top) y = box->Top;
    tags[0].ti_Tag = ICONDRAWA_Frameless;  tags[0].ti_Data = TRUE;
    tags[1].ti_Tag = ICONDRAWA_Borderless; tags[1].ti_Data = TRUE;
    tags[2].ti_Tag = ICONDRAWA_EraseBackground; tags[2].ti_Data = FALSE;
    tags[3].ti_Tag = TAG_DONE;             tags[3].ti_Data = 0;
    DrawIconStateA(g_win->RPort, g_dobj[t], NULL, x, y,
                   g_dobj_ghost[t] ? IDS_DISABLED : IDS_NORMAL, tags);
}

static void draw_dirty_icons(void)
{
    ULONG dirty;
    int t;
    Forbid();
    dirty = g_icon_dirty;
    g_icon_dirty = 0;
    Permit();
    for (t = 0; t < LM_TOOL_COUNT; t++)
        if (dirty & (1UL << t)) draw_icon(t);
}

static void redraw_all_icons(void)
{
    int t;
    Forbid();
    g_icon_dirty = 0;
    Permit();
    for (t = 0; t < LM_TOOL_COUNT; t++) draw_icon(t);
}

/* ---- text for cards --------------------------------------------------------------- */

static void version_text(char *out, int out_len, const char *ver, int pkg, BOOL installed)
{
    const LMPackageState *p = &lm_pkg_state[pkg];
    if (!installed) {
        strncpy(out, lm_str(LMMSG_VER_NOT_INSTALLED), (size_t)out_len - 1);
        out[out_len - 1] = '\0';
        return;
    }
    if (!ver || !ver[0]) {
        strncpy(out, lm_str(LMMSG_VER_UNKNOWN), (size_t)out_len - 1);
        out[out_len - 1] = '\0';
        return;
    }
    if (p->net == LM_NET_OK && lm_version_compare(p->latest, ver) > 0)
        snprintf(out, out_len, lm_str(LMMSG_VER_UPDATE), ver, p->latest);
    else if (p->net == LM_NET_OK)
        snprintf(out, out_len, lm_str(LMMSG_VER_UP_TO_DATE), ver);
    else if (p->net == LM_NET_NOT_FOUND)
        snprintf(out, out_len, lm_str(LMMSG_VER_NOT_ON_AMINET), ver);
    else
        snprintf(out, out_len, lm_str(LMMSG_VER_INSTALLED), ver);
}

void lm_gui_refresh(void)
{
    int t;
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        BOOL inst = lm_tool_installed(t);
        UBYTE net = lm_pkg_state[lm_tools[t].package].net;
        ULONG act;
        version_text(g_ver_txt[t], sizeof(g_ver_txt[t]), lm_tool_state[t].version,
                     lm_tools[t].package, inst);
        set_gad(g_ver[t], GA_Text, (ULONG)g_ver_txt[t]);

        if (!inst) act = LMMSG_BTN_INSTALL;
        else if (lm_tool_update_available(t)) act = LMMSG_BTN_UPDATE;
        else act = LMMSG_BTN_REINSTALL;
        set_gad(g_action[t], GA_Text, (ULONG)lm_str(act));
        set_gad(g_action[t], GA_Disabled, (g_busy || net == LM_NET_NOT_FOUND) ? TRUE : FALSE);
        set_gad(g_launch[t], GA_Disabled, (g_busy || !inst) ? TRUE : FALSE);
    }
    version_text(g_self_txt_buf, sizeof(g_self_txt_buf), LM_VERSION_STR, LM_PKG_SELF, TRUE);
    {
        /* "LocaleMaster 1.0 - up to date": put the name in front */
        char tmp[96];
        snprintf(tmp, sizeof(tmp), "%s  -  %s", LM_NAME, g_self_txt_buf);
        strcpy(g_self_txt_buf, tmp);
    }
    set_gad(g_self_txt, GA_Text, (ULONG)g_self_txt_buf);
    set_gad(g_self_btn, GA_Disabled, (g_busy || !lm_self_update_available()) ? TRUE : FALSE);
    set_gad(g_check_btn, GA_Disabled, g_busy);

    /* a tool may have been installed or removed: only reload changed icons */
    if (g_show_icons) {
        ULONG changed = load_icons();
        if (g_win && changed) {
            for (t = 0; t < LM_TOOL_COUNT; t++)
                if (changed & (1UL << t)) draw_icon(t);
        }
    }
}

void lm_gui_status(const char *text)
{
    strncpy(g_status_buf, text ? text : "", sizeof(g_status_buf) - 1);
    g_status_buf[sizeof(g_status_buf) - 1] = '\0';
    set_gad(g_status, GA_Text, (ULONG)g_status_buf);
}

void lm_gui_progress(ULONG done, ULONG total)
{
    static LONG last = -1;
    LONG pct = 0;
    if (total > 0) {
        if (done > total) done = total;
        pct = (total > 0x1000000UL) ? (LONG)(done / (total / 100UL + 1)) : (LONG)((done * 100UL) / total);
        if (pct > 100) pct = 100;
    }
    if (pct == last) return;
    last = pct;
    set_gad(g_gauge, FUELGAUGE_Level, (ULONG)pct);
}

void lm_gui_busy(BOOL on)
{
    g_busy = on;
    g_cancel_req = FALSE;
    set_gad(g_cancel, GA_Disabled, on ? FALSE : TRUE);
    if (g_win_obj && g_win) SetAttrs(g_win_obj, WA_BusyPointer, on, TAG_DONE);
    if (on) {
        int t;
        for (t = 0; t < LM_TOOL_COUNT; t++) {
            set_gad(g_launch[t], GA_Disabled, TRUE);
            set_gad(g_action[t], GA_Disabled, TRUE);
        }
        set_gad(g_check_btn, GA_Disabled, TRUE);
        set_gad(g_self_btn, GA_Disabled, TRUE);
    } else {
        lm_gui_progress(0, 0);
    }
}

/* ---- window --------------------------------------------------------------------------- */

static ULONG g_desc_ids[LM_TOOL_COUNT];

static Object *make_text(const char *text, BOOL bold, Object **keep, const char *domain)
{
    Object *o = ButtonObject,
        GA_ReadOnly, TRUE,
        GA_Text, (ULONG)text,
        BUTTON_BevelStyle, BVS_NONE,
        BUTTON_Transparent, TRUE,
        BUTTON_Justification, BCJ_LEFT,
        BUTTON_SoftStyle, bold ? FSF_BOLD : FS_NORMAL,
        domain ? BUTTON_DomainString : TAG_IGNORE, (ULONG)domain,
        TAG_DONE);
    if (keep) *keep = o;
    return o;
}

static const char *longest(ULONG a, ULONG b, ULONG c)
{
    const char *s = lm_str(a);
    if (strlen(lm_str(b)) > strlen(s)) s = lm_str(b);
    if (strlen(lm_str(c)) > strlen(s)) s = lm_str(c);
    return s;
}

static Object *make_card(int t)
{
    static char domain[LM_TOOL_COUNT][96];
    Object *icon_col = NULL;
    const LMToolDef *d = &lm_tools[t];

    snprintf(domain[t], sizeof(domain[t]), lm_str(LMMSG_VER_UPDATE), "88.88", "88.88");
    g_desc_ids[t] = d->desc_id;

    if (g_show_icons) {
        memset(&g_icon_hook[t], 0, sizeof(g_icon_hook[t]));
        g_icon_hook[t].h_Entry = (HOOKFUNC)icon_render_hook;
        g_icon_hook[t].h_Data  = (APTR)(1UL << t);
        icon_col = g_icon[t] = SpaceObject,
            GA_ID, GID_ICON0 + t,
            SPACE_MinWidth, g_icon_w,
            SPACE_MinHeight, g_icon_h,
            SPACE_RenderHook, (ULONG)&g_icon_hook[t],
            TAG_DONE);
    }

    return g_card[t] = HLayoutObject,
        LAYOUT_BevelStyle, BVS_GROUP,
        LAYOUT_SpaceOuter, TRUE,
        LAYOUT_VertAlignment, LALIGN_CENTER,
        icon_col ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)icon_col,
        icon_col ? CHILD_WeightedWidth : TAG_IGNORE, 0,

        LAYOUT_AddChild, VLayoutObject,
            LAYOUT_AddChild, make_text(d->name, TRUE, NULL, NULL),
            LAYOUT_AddChild, make_text(lm_str(d->desc_id), FALSE, NULL, NULL),
            LAYOUT_AddChild, make_text("", FALSE, &g_ver[t], domain[t]),
            TAG_DONE),

        LAYOUT_AddChild, VLayoutObject,
            LAYOUT_AddChild, g_launch[t] = ButtonObject,
                GA_ID, GID_LAUNCH0 + t,
                GA_RelVerify, TRUE,
                GA_Text, (ULONG)lm_str(d->kind == LM_KIND_COMMODITY ? LMMSG_BTN_START : LMMSG_BTN_LAUNCH),
                BUTTON_DomainString, (ULONG)longest(LMMSG_BTN_LAUNCH, LMMSG_BTN_START, LMMSG_BTN_LAUNCH),
                TAG_DONE),
            LAYOUT_AddChild, g_action[t] = ButtonObject,
                GA_ID, GID_ACTION0 + t,
                GA_RelVerify, TRUE,
                GA_Text, (ULONG)lm_str(LMMSG_BTN_INSTALL),
                BUTTON_DomainString, (ULONG)longest(LMMSG_BTN_INSTALL, LMMSG_BTN_UPDATE, LMMSG_BTN_REINSTALL),
                TAG_DONE),
            TAG_DONE),
        CHILD_WeightedWidth, 0,
        TAG_DONE);
}

static void build_menu(void)
{
    int i = 0;
    memset(g_menu, 0, sizeof(g_menu));
#define M(type, label, key, flags, id) \
    g_menu[i].nm_Type = (type); g_menu[i].nm_Label = (STRPTR)(label); \
    g_menu[i].nm_CommKey = (STRPTR)(key); g_menu[i].nm_Flags = (flags); \
    g_menu[i].nm_UserData = (APTR)(ULONG)(id); i++;
    M(NM_TITLE, lm_str(LMMSG_MENU_PROJECT), NULL, 0, 0)
    M(NM_ITEM, lm_str(LMMSG_MENU_CHECK), "C", 0, MID_CHECK)
    M(NM_ITEM, lm_str(LMMSG_MENU_UPDATE_ALL), "U", 0, MID_UPDATE_ALL)
    M(NM_ITEM, NM_BARLABEL, NULL, 0, 0)
    M(NM_ITEM, lm_str(LMMSG_MENU_OPEN_DRAWER), "O", 0, MID_OPEN_DRAWER)
    M(NM_ITEM, lm_str(LMMSG_MENU_ABOUT), "?", 0, MID_ABOUT)
    M(NM_ITEM, NM_BARLABEL, NULL, 0, 0)
    M(NM_ITEM, lm_str(LMMSG_MENU_QUIT), "Q", 0, MID_QUIT)
    M(NM_TITLE, lm_str(LMMSG_MENU_SETTINGS), NULL, 0, 0)
    M(NM_ITEM, lm_str(LMMSG_MENU_CHECK_AT_START), NULL,
      CHECKIT | MENUTOGGLE | (lm_opt_check_at_start ? CHECKED : 0), MID_CHECK_AT_START)
    M(NM_ITEM, lm_str(LMMSG_MENU_USE_HTTPS), NULL,
      CHECKIT | MENUTOGGLE | (lm_opt_use_https ? CHECKED : 0), MID_USE_HTTPS)
    M(NM_ITEM, lm_str(LMMSG_MENU_KEEP_DOWNLOADS), NULL,
      CHECKIT | MENUTOGGLE | (lm_opt_keep_downloads ? CHECKED : 0), MID_KEEP_DOWNLOADS)
    M(NM_TITLE, lm_str(LMMSG_MENU_HELP), NULL, 0, 0)
    M(NM_ITEM, lm_str(LMMSG_MENU_GUIDE), NULL, 0, MID_GUIDE)
    g_menu[i].nm_Type = NM_END;
#undef M
}

/* Icons only when five icon cards fit on the screen. */
static void decide_icons(void)
{
    int t;
    WORD font_h = g_scr->Font ? g_scr->Font->ta_YSize : 8;
    LONG need;
    g_icon_w = g_icon_h = 0;
    load_icons();
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        WORD w, h;
        icon_size(g_dobj[t], &w, &h);
        if (w > g_icon_w) g_icon_w = w;
        if (h > g_icon_h) g_icon_h = h;
    }
    if (g_icon_w == 0 || g_icon_h == 0) { g_show_icons = FALSE; free_icons(); return; }
    if (g_icon_h < 3 * font_h + 4) g_icon_h = (WORD)(3 * font_h + 4);
    /* cards + header (2 lines) + footer (2 lines) + title bar and spacing */
    need = (LONG)LM_TOOL_COUNT * (g_icon_h + 12) + 4L * (font_h + 8) + (font_h + 12);
    g_show_icons = (need <= g_scr->Height) ? TRUE : FALSE;
    if (!g_show_icons) free_icons();
}

static void build_hints(void)
{
    int i = 0, t;
    g_hints[i].hi_GadgetID = GID_CHECK;  g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_CHECK);  g_hints[i].hi_Flags = 0; i++;
    g_hints[i].hi_GadgetID = GID_CANCEL; g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_CANCEL); g_hints[i].hi_Flags = 0; i++;
    g_hints[i].hi_GadgetID = GID_SELF;   g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_SELF);   g_hints[i].hi_Flags = 0; i++;
    g_hints[i].hi_GadgetID = GID_STATUS; g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_STATUS); g_hints[i].hi_Flags = 0; i++;
    g_hints[i].hi_GadgetID = GID_GAUGE;  g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_GAUGE);  g_hints[i].hi_Flags = 0; i++;
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        g_hints[i].hi_GadgetID = (WORD)(GID_LAUNCH0 + t); g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_LAUNCH); g_hints[i].hi_Flags = 0; i++;
        g_hints[i].hi_GadgetID = (WORD)(GID_ACTION0 + t); g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_ACTION); g_hints[i].hi_Flags = 0; i++;
        g_hints[i].hi_GadgetID = (WORD)(GID_ICON0 + t);   g_hints[i].hi_Code = -1; g_hints[i].hi_Text = (STRPTR)lm_str(LMMSG_HINT_ICON);   g_hints[i].hi_Flags = 0; i++;
    }
    g_hints[i].hi_GadgetID = -1; g_hints[i].hi_Code = -1; g_hints[i].hi_Text = NULL; g_hints[i].hi_Flags = 0;
}

BOOL lm_gui_open(void)
{
    Object *cards;
    int t;
    HelpCoreConfig hc;

    WindowBase    = OpenLibrary((STRPTR)"window.class", 44);
    LayoutBase    = OpenLibrary((STRPTR)"gadgets/layout.gadget", 44);
    ButtonBase    = OpenLibrary((STRPTR)"gadgets/button.gadget", 44);
    SpaceBase     = OpenLibrary((STRPTR)"gadgets/space.gadget", 44);
    FuelGaugeBase = OpenLibrary((STRPTR)"gadgets/fuelgauge.gadget", 44);
    if (!WindowBase || !LayoutBase || !ButtonBase || !SpaceBase || !FuelGaugeBase) return FALSE;

    load_settings();
    g_main_task = FindTask(NULL);
    g_scr = LockPubScreen(NULL);
    if (!g_scr) return FALSE;

    decide_icons();
    build_menu();
    build_hints();

    g_app_port = CreateMsgPort();
    if (IconBase) g_app_icon = GetDiskObject((STRPTR)"PROGDIR:LocaleMaster");

    cards = VLayoutObject,
        LAYOUT_SpaceOuter, FALSE,
        TAG_DONE);
    for (t = 0; t < LM_TOOL_COUNT && cards; t++)
        SetAttrs(cards, LAYOUT_AddChild, (ULONG)make_card(t), TAG_DONE);

    tbc_ctx_init(&g_ctx, g_scr, ctx_area, ctx_build, NULL, NULL, 0UL);
    g_win_obj = WindowObject,
        WA_Title, (ULONG)lm_str(LMMSG_WIN_TITLE),
        WA_ScreenTitle, (ULONG)lm_str(LMMSG_SCREEN_TITLE),
        WA_PubScreen, (ULONG)g_scr,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_SizeGadget, TRUE,
        WA_Activate, TRUE,
        WA_SmartRefresh, TRUE,
        WA_ReportMouse, g_ctx.use_os33 ? TRUE : FALSE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MENUPICK | IDCMP_RAWKEY | IDCMP_NEWSIZE |
                  IDCMP_GADGETHELP | IDCMP_MOUSEBUTTONS | (g_ctx.use_os33 ? IDCMP_MOUSEMOVE : IDCMP_INTUITICKS),
        WINDOW_Position, WPOS_CENTERSCREEN,
        WINDOW_NewMenu, (ULONG)g_menu,
        WINDOW_GadgetHelp, TRUE,
        WINDOW_HintInfo, (ULONG)g_hints,
        WINDOW_IconifyGadget, g_app_port ? TRUE : FALSE,
        WINDOW_AppPort, (ULONG)g_app_port,
        WINDOW_Icon, (ULONG)g_app_icon,
        WINDOW_IconNoDispose, TRUE,
        WINDOW_IconTitle, (ULONG)LM_NAME,

        WINDOW_Layout, VLayoutObject,
            LAYOUT_SpaceOuter, TRUE,
            LAYOUT_DeferLayout, TRUE,

            /* header */
            LAYOUT_AddChild, HLayoutObject,
                LAYOUT_VertAlignment, LALIGN_CENTER,
                LAYOUT_AddChild, VLayoutObject,
                    LAYOUT_AddChild, make_text(lm_str(LMMSG_HEADER_TITLE), TRUE, NULL, NULL),
                    LAYOUT_AddChild, make_text(lm_str(LMMSG_HEADER_SUBTITLE), FALSE, NULL, NULL),
                    TAG_DONE),
                LAYOUT_AddChild, g_check_btn = ButtonObject,
                    GA_ID, GID_CHECK,
                    GA_RelVerify, TRUE,
                    GA_Text, (ULONG)lm_str(LMMSG_BTN_CHECK),
                    TAG_DONE),
                CHILD_WeightedWidth, 0,
                TAG_DONE),
            CHILD_WeightedHeight, 0,

            /* cards */
            LAYOUT_AddChild, cards,

            /* status bar */
            LAYOUT_AddChild, HLayoutObject,
                LAYOUT_VertAlignment, LALIGN_CENTER,
                LAYOUT_AddChild, make_text(lm_str(LMMSG_ST_READY), FALSE, &g_status, NULL),
                LAYOUT_AddChild, g_gauge = FuelGaugeObject,
                    GA_ID, GID_GAUGE,
                    FUELGAUGE_Min, 0,
                    FUELGAUGE_Max, 100,
                    FUELGAUGE_Level, 0,
                    FUELGAUGE_Percent, TRUE,
                    FUELGAUGE_Ticks, 0,
                    TAG_DONE),
                CHILD_WeightedWidth, 30,
                LAYOUT_AddChild, g_cancel = ButtonObject,
                    GA_ID, GID_CANCEL,
                    GA_RelVerify, TRUE,
                    GA_Disabled, TRUE,
                    GA_Text, (ULONG)lm_str(LMMSG_BTN_CANCEL),
                    TAG_DONE),
                CHILD_WeightedWidth, 0,
                TAG_DONE),
            CHILD_WeightedHeight, 0,

            /* LocaleMaster itself */
            LAYOUT_AddChild, HLayoutObject,
                LAYOUT_VertAlignment, LALIGN_CENTER,
                LAYOUT_AddChild, make_text("", FALSE, &g_self_txt, NULL),
                LAYOUT_AddChild, g_self_btn = ButtonObject,
                    GA_ID, GID_SELF,
                    GA_RelVerify, TRUE,
                    GA_Disabled, TRUE,
                    GA_Text, (ULONG)lm_str(LMMSG_SELF_UPDATE_BTN),
                    TAG_DONE),
                CHILD_WeightedWidth, 0,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            TAG_DONE),
        TAG_MORE, (ULONG)tbc_ctx_tags(&g_ctx));

    if (!g_win_obj) return FALSE;
    if (g_status) SetAttrs(g_status, GA_ID, GID_STATUS, TAG_DONE);

    lm_gui_refresh();
    lm_gui_status(lm_str(LMMSG_ST_READY));

    g_win = (struct Window *)DoMethod(g_win_obj, WM_OPEN, NULL);
    if (!g_win) return FALSE;
    set_win_sigmask(g_win);
    tbc_ctx_opened(&g_ctx, g_win);
    redraw_all_icons();

    memset(&hc, 0, sizeof(hc));
    hc.base_name        = LM_NAME;
    hc.guide_paths      = s_guide_paths;
    hc.default_node     = "Main";
    hc.not_found_title  = lm_str(LMMSG_HELP_NOT_FOUND_TITLE);
    hc.not_found_msg    = lm_str(LMMSG_HELP_NOT_FOUND_MSG);
    hc.not_found_gadget = lm_str(LMMSG_REQ_OK);
    helpcore_init(&g_help, &hc);
    return TRUE;
}

void lm_gui_close(void)
{
    helpcore_cleanup(&g_help);
    Forbid();
    g_win_sigmask = 0;
    g_main_task = NULL;
    Permit();
    if (g_win_obj) {
        tbc_ctx_closed(&g_ctx);
        DoMethod(g_win_obj, WM_CLOSE, NULL);
        DisposeObject(g_win_obj);
        g_win_obj = NULL;
    }
    tbc_ctx_free(&g_ctx);
    g_win = NULL;
    free_icons();
    if (g_app_icon) { FreeDiskObject(g_app_icon); g_app_icon = NULL; }
    if (g_app_port) { DeleteMsgPort(g_app_port); g_app_port = NULL; }
    if (g_scr) { UnlockPubScreen(NULL, g_scr); g_scr = NULL; }
    if (FuelGaugeBase) CloseLibrary(FuelGaugeBase);
    if (SpaceBase) CloseLibrary(SpaceBase);
    if (ButtonBase) CloseLibrary(ButtonBase);
    if (LayoutBase) CloseLibrary(LayoutBase);
    if (WindowBase) CloseLibrary(WindowBase);
    FuelGaugeBase = SpaceBase = ButtonBase = LayoutBase = WindowBase = NULL;
}

/* ---- actions ------------------------------------------------------------------------------- */

static void open_suite_drawer(void)
{
    char dir[256];
    if (lm_suite_dir(dir, sizeof(dir)) && WorkbenchBase && WorkbenchBase->lib_Version >= 44)
        OpenWorkbenchObjectA((STRPTR)dir, NULL);
}

static void offer_restart(void)
{
    lm_self_updated = FALSE;
    if (lm_gui_request(lm_str(LMMSG_REQ_RESTART), lm_str(LMMSG_REQ_YES_NO), NULL, NULL) == 1) {
        if (WorkbenchBase && WorkbenchBase->lib_Version >= 44 &&
            OpenWorkbenchObjectA((STRPTR)"PROGDIR:LocaleMaster", NULL))
            g_quit = TRUE;
    }
}

static void do_action(int t)
{
    int pkg = lm_tools[t].package;
    lm_install_package(pkg, t);
}

static void handle_menu(UWORD code)
{
    struct MenuItem *item;
    while (code != MENUNULL && g_win && g_win->MenuStrip) {
        item = ItemAddress(g_win->MenuStrip, code);
        if (!item) break;
        switch ((ULONG)GTMENUITEM_USERDATA(item)) {
        case MID_CHECK:       lm_check_updates(FALSE); break;
        case MID_UPDATE_ALL:  lm_update_all(); break;
        case MID_OPEN_DRAWER: open_suite_drawer(); break;
        case MID_ABOUT:
            lm_gui_request(lm_str(LMMSG_REQ_ABOUT), lm_str(LMMSG_REQ_OK), LM_VERSION_STR, LM_DATE_STR);
            break;
        case MID_QUIT:        g_quit = TRUE; break;
        case MID_CHECK_AT_START:
            lm_opt_check_at_start = (item->Flags & CHECKED) ? TRUE : FALSE;
            set_bool_var("LocaleMaster/CheckAtStart", lm_opt_check_at_start);
            break;
        case MID_USE_HTTPS:
            lm_opt_use_https = (item->Flags & CHECKED) ? TRUE : FALSE;
            set_bool_var("LocaleMaster/UseHTTPS", lm_opt_use_https);
            break;
        case MID_KEEP_DOWNLOADS:
            lm_opt_keep_downloads = (item->Flags & CHECKED) ? TRUE : FALSE;
            set_bool_var("LocaleMaster/KeepDownloads", lm_opt_keep_downloads);
            break;
        case MID_GUIDE:
            helpcore_show_node(&g_help, g_win, "Main");
            break;
        }
        if (!g_win || !g_win->MenuStrip) break;
        code = item->NextSelect;
    }
}

/* ---- context menus ------------------------------------------------------------------------- */

/* Right button on a tool's card: Launch / Install / Update for that tool,
 * then Check, Update All and Open Drawer from the menu bar.  ToolbarCore's
 * tbc_ctxmenu shows it: OS 3.3 menus when MagicContextMenu says so, else
 * MagicSkinner's menu engine, else a plain popup. */

#define LM_CTX_LAUNCH 0x100   /* + tool */
#define LM_CTX_ACTION 0x200   /* + tool */


static int ctx_card_at(WORD wx, WORD wy)
{
    int t;
    for (t = 0; t < LM_TOOL_COUNT; t++) {
        struct Gadget *g = (struct Gadget *)g_card[t];
        if (g && wx >= g->LeftEdge && wy >= g->TopEdge &&
            wx < g->LeftEdge + g->Width && wy < g->TopEdge + g->Height) return t;
    }
    return -1;
}

/* Runs on input.device under OS 3.3: reads gadget boxes and flags only. */
static UWORD ctx_area(struct Window *win, WORD wx, WORD wy, APTR ud)
{
    if (!win || win != g_win || g_busy) return 0;
    return (UWORD)(ctx_card_at(wx, wy) >= 0 ? 1 : 0);
}

static WORD ctx_build(UWORD kind, struct MSkinCtxItem *it, WORD max, WORD *total, APTR ud)
{
    struct Menu *strip = g_win ? g_win->MenuStrip : NULL;
    int t;
    BOOL inst;
    UBYTE net;
    ULONG act;
    WORD n = 0;

    if (kind != 1 || !g_win || max < 8) return 0;
    t = ctx_card_at(g_win->MouseX, g_win->MouseY);
    g_ctx_tool = t;
    if (t < 0) return 0;
    inst = lm_tool_installed(t);
    net  = lm_pkg_state[lm_tools[t].package].net;
    if (!inst) act = LMMSG_BTN_INSTALL;
    else if (lm_tool_update_available(t)) act = LMMSG_BTN_UPDATE;
    else act = LMMSG_BTN_REINSTALL;

    tbc_ctx_set(&it[n++], 0, MSKIN_CTX_F_HEADER, lm_tools[t].name, NULL);
    tbc_ctx_set(&it[n++], 0, MSKIN_CTX_F_SEP, NULL, NULL);
    tbc_ctx_set(&it[n++], LM_CTX_LAUNCH + t, (UBYTE)((g_busy || !inst) ? MSKIN_CTX_F_DISABLED : 0),
                lm_str(lm_tools[t].kind == LM_KIND_COMMODITY ? LMMSG_BTN_START : LMMSG_BTN_LAUNCH), NULL);
    tbc_ctx_set(&it[n++], LM_CTX_ACTION + t,
                (UBYTE)((g_busy || net == LM_NET_NOT_FOUND) ? MSKIN_CTX_F_DISABLED : 0), lm_str(act), NULL);
    if (strip) {
        tbc_ctx_set(&it[n++], 0, MSKIN_CTX_F_SEP, NULL, NULL);
        if (tbc_ctx_from_menu(&it[n], strip, MID_CHECK)) n++;
        if (tbc_ctx_from_menu(&it[n], strip, MID_UPDATE_ALL)) n++;
        if (tbc_ctx_from_menu(&it[n], strip, MID_OPEN_DRAWER)) n++;
    }
    if (total) *total = n;
    return n;
}

static void ctx_run(ULONG id)
{
    if (id == 0 || g_busy) return;
    if (id >= LM_CTX_LAUNCH && id < LM_CTX_LAUNCH + LM_TOOL_COUNT) lm_launch_tool((int)(id - LM_CTX_LAUNCH));
    else if (id >= LM_CTX_ACTION && id < LM_CTX_ACTION + LM_TOOL_COUNT) do_action((int)(id - LM_CTX_ACTION));
    else if (id == MID_CHECK) lm_check_updates(FALSE);
    else if (id == MID_UPDATE_ALL) lm_update_all();
    else if (id == MID_OPEN_DRAWER) open_suite_drawer();
    tbc_ctx_invalidate(&g_ctx);
}

/* Pointer moved: under OS 3.3 another card rebuilds the prepared menu. */
static void ctx_track(void)
{
    if (!g_win) return;
    if (g_ctx.use_os33 && ctx_card_at(g_win->MouseX, g_win->MouseY) != g_ctx_tool)
        tbc_ctx_invalidate(&g_ctx);
    tbc_ctx_track(&g_ctx, g_win);
}

/* One WM_HANDLEINPUT result. Shared by the main loop and the busy poll;
 * while busy only Cancel and closing do anything. */
static void handle_result(ULONG result, UWORD code)
{
    UWORD gid;
    switch (result & WMHI_CLASSMASK) {
    case WMHI_CLOSEWINDOW:
        if (g_busy) g_cancel_req = TRUE;
        g_quit = TRUE;
        break;
    case WMHI_GADGETUP:
        gid = (UWORD)(result & WMHI_GADGETMASK);
        if (gid == GID_CANCEL) { g_cancel_req = TRUE; break; }
        if (g_busy) break;
        if (gid == GID_CHECK) lm_check_updates(FALSE);
        else if (gid == GID_SELF) lm_install_package(LM_PKG_SELF, -1);
        else if (gid >= GID_LAUNCH0 && gid < GID_LAUNCH0 + LM_TOOL_COUNT) lm_launch_tool(gid - GID_LAUNCH0);
        else if (gid >= GID_ACTION0 && gid < GID_ACTION0 + LM_TOOL_COUNT) do_action(gid - GID_ACTION0);
        break;
    case WMHI_MENUPICK: {
        ULONG cid = 0;
        tbc_ctx_invalidate(&g_ctx);
        if (tbc_ctx_menupick(&g_ctx, &cid)) { ctx_run(cid); break; }   /* OS 3.3 context menu */
        if (!g_busy) handle_menu(code);
        break;
    }
    case WMHI_MOUSEMOVE:
    case WMHI_INTUITICK:
        ctx_track();
        break;
    case WMHI_MOUSEBUTTONS: {
        ULONG cid = 0;
        if (g_win && !g_busy && tbc_ctx_button(&g_ctx, g_win, code, &cid)) ctx_run(cid);
        break;
    }
    case WMHI_RAWKEY:
        if (!g_busy && helpcore_is_plain_help_key(g_win_obj, code))
            helpcore_show_node(&g_help, g_win, "Main");
        break;
    case WMHI_NEWSIZE:
        redraw_all_icons();
        break;
    case WMHI_ICONIFY:
        if (g_busy) break;
        set_win_sigmask(NULL);
        tbc_ctx_closed(&g_ctx);
        if (DoMethod(g_win_obj, WM_ICONIFY, NULL)) g_win = NULL;
        else { set_win_sigmask(g_win); tbc_ctx_opened(&g_ctx, g_win); }
        break;
    case WMHI_UNICONIFY:
        g_win = (struct Window *)DoMethod(g_win_obj, WM_OPEN, NULL);
        if (!g_win) g_quit = TRUE;
        else { set_win_sigmask(g_win); tbc_ctx_opened(&g_ctx, g_win); redraw_all_icons(); }
        break;
    }
}

static void pump_input(void)
{
    ULONG result;
    UWORD code;
    while (g_win_obj && (result = DoMethod(g_win_obj, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG) {
        handle_result(result, code);
        if (g_quit && !g_busy) break;
    }
    if (g_win) draw_dirty_icons();
}

BOOL lm_gui_poll(void)
{
    pump_input();
    return (g_cancel_req || g_quit) ? FALSE : TRUE;
}

void lm_gui_run(void)
{
    ULONG winsig, appsig, helpsig, sigs;

    while (!g_quit) {
        winsig = 0;
        GetAttr(WINDOW_SigMask, g_win_obj, &winsig);
        appsig = g_app_port ? (1UL << g_app_port->mp_SigBit) : 0;
        helpsig = helpcore_sigmask(&g_help);
        sigs = Wait(winsig | appsig | helpsig | SIGBREAKF_CTRL_C);
        if (sigs & SIGBREAKF_CTRL_C) break;
        if (sigs & helpsig) helpcore_handle_signals(&g_help);
        pump_input();
        if (lm_self_updated) offer_restart();
    }
}

/* Called once after the window is open: quietly skipped without TCP/IP. */
void lm_gui_startup_check(void)
{
    char mirror[256];
    if (lm_opt_check_at_start && (lm_update_mirror(mirror, sizeof(mirror)) || lm_net_stack_present()))
        lm_check_updates(TRUE);
}
