/*
 * lm_tools.h - the suite: Aminet packages, the tools inside them, and what
 * is installed.
 *
 * A package is one Aminet archive (aminet.net/<aminet>/<name>.lha with its
 * .readme next to it). A tool is one program with its own card. VirtKey and
 * KeymapSwitch are two tools in one package.
 */
#ifndef LM_TOOLS_H
#define LM_TOOLS_H

#include <exec/types.h>

enum {
    LM_PKG_SELF = 0,        /* LocaleMaster itself */
    LM_PKG_CATALOG,
    LM_PKG_FONT,
    LM_PKG_KEYMAP,
    LM_PKG_VIRTKEY,
    LM_PKG_COUNT
};

enum {
    LM_TOOL_CATALOG = 0,
    LM_TOOL_FONT,
    LM_TOOL_KEYMAP,
    LM_TOOL_VIRTKEY,
    LM_TOOL_KSWITCH,
    LM_TOOL_COUNT
};

#define LM_KIND_PROGRAM   0   /* "Launch" */
#define LM_KIND_COMMODITY 1   /* "Start" */

/* Aminet state of a package */
#define LM_NET_UNKNOWN    0   /* not checked yet */
#define LM_NET_OK         1   /* latest[] holds the Aminet version */
#define LM_NET_NOT_FOUND  2   /* not uploaded yet */
#define LM_NET_ERROR      3   /* check failed */

#define LM_VER_LEN 16

typedef struct {
    const char *name;        /* archive and readme base name */
    const char *aminet;      /* Aminet directory, the readme's Type: */
} LMPackageDef;

typedef struct {
    char  latest[LM_VER_LEN];
    UBYTE net;               /* LM_NET_* */
} LMPackageState;

typedef struct {
    const char *name;        /* program file name; ENV:LocaleMaster/Paths/<name> */
    const char *drawer;      /* drawer its installer creates */
    UBYTE       package;     /* LM_PKG_* */
    UBYTE       kind;        /* LM_KIND_* */
    const char *components;  /* for ENV:LocaleMaster/Components, or NULL */
    ULONG       desc_id;     /* LMMSG_DESC_* */
} LMToolDef;

typedef struct {
    char path[256];          /* full path of the program, "" if not installed */
    char version[LM_VER_LEN];/* "" if the program has no $VER */
} LMToolState;

extern const LMPackageDef lm_packages[LM_PKG_COUNT];
extern LMPackageState     lm_pkg_state[LM_PKG_COUNT];
extern const LMToolDef    lm_tools[LM_TOOL_COUNT];
extern LMToolState        lm_tool_state[LM_TOOL_COUNT];

/* Find every installed tool and read its version. */
void lm_tools_scan(void);

BOOL lm_tool_installed(int tool);
/* TRUE when Aminet has a newer version of the tool's package. */
BOOL lm_tool_update_available(int tool);
/* TRUE when Aminet has a newer LocaleMaster. */
BOOL lm_self_update_available(void);
/* Packages that are installed and have a newer version on Aminet. */
int  lm_updates_count(void);

/* "1.0" from the $VER: string of a file; FALSE if it has none. */
BOOL lm_read_file_version(const char *path, char *out, int out_len);
/* <0, 0, >0 like strcmp, comparing dotted numbers ("1.10" > "1.9"). */
int  lm_version_compare(const char *a, const char *b);

/* Real path of PROGDIR: (the suite drawer) and of its parent. */
BOOL lm_suite_dir(char *out, int out_len);
BOOL lm_suite_parent_dir(char *out, int out_len);

/* Lock-free existence test that never shows "Please insert volume". */
BOOL lm_exists(const char *path);

#endif /* LM_TOOLS_H */
