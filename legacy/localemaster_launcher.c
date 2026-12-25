/* LocaleMaster - Amiga Locale Tools Launcher
 * Main dispatcher for locale development tools
 * 
 * Launches:
 * - CatalogMaster (catalog translation)
 * - FontMaster (font editor)
 * - KeymapMaster (keymap editor)
 * 
 * Compile: vc +aos68k -O2 -lamiga -o LocaleMaster localemaster_launcher.c
 */

#include <exec/types.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <string.h>
#include <dos/dostags.h>
#include <clib/alib_protos.h>

/* ReAction */
#include <classes/window.h>
#include <gadgets/layout.h>
#include <gadgets/button.h>
#include <gadgets/space.h>
#include <images/label.h>
#include <reaction/reaction.h>
#include <reaction/reaction_macros.h>

#include <proto/window.h>
#include <proto/layout.h>
#include <proto/button.h>
#include <proto/space.h>
#include <proto/label.h>

#define TOOL_CATALOG 1
#define TOOL_FONT 2
#define TOOL_KEYMAP 3
#define TOOL_QUIT 10

struct IntuitionBase *IntuitionBase = NULL;
struct Library *WindowBase = NULL;
struct Library *LayoutBase = NULL;
struct Library *ButtonBase = NULL;
struct Library *SpaceBase = NULL;
struct Library *LabelBase = NULL;

Object *main_window = NULL;
struct Window *window = NULL;

BOOL create_launcher_gui(void) {
    main_window = WindowObject,
        WA_Title, "LocaleMaster",
        WA_ScreenTitle, "LocaleMaster - Amiga Locale Tools Suite",
        WA_Width, 400,
            WA_Height, 280,
        WA_CloseGadget, TRUE,
        WA_DepthGadget, TRUE,
        WA_DragBar, TRUE,
        WA_Activate, TRUE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP,
        
        WINDOW_Layout, VLayoutObject,
            LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
            LAYOUT_SpaceOuter, TRUE,
            
            /* Title */
            LAYOUT_AddChild, LabelObject,
                LABEL_Text, "LocaleMaster",
                LABEL_Justification, LJ_CENTER,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            
            LAYOUT_AddChild, LabelObject,
                LABEL_Text, "Amiga Locale Development Tools",
                LABEL_Justification, LJ_CENTER,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            
            LAYOUT_AddChild, SpaceObject,
                SPACE_MinHeight, 20,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            
            /* CatalogMaster */
            LAYOUT_AddChild, ButtonObject,
                GA_ID, TOOL_CATALOG,
                GA_Text, "CatalogMaster - Online Automated Catalog Translation",
                GA_RelVerify, TRUE,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            
            LAYOUT_AddChild, SpaceObject,
                SPACE_MinHeight, 10,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            
            /* FontMaster */
            LAYOUT_AddChild, ButtonObject,
                GA_ID, TOOL_FONT,
                GA_Text, "FontMaster - Font Creator Converter and Editor",
                GA_RelVerify, TRUE,
                TAG_DONE),
            CHILD_WeightedHeight, 0,

            LAYOUT_AddChild, SpaceObject,
                SPACE_MinHeight, 10,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            
            /* KeymapMaster */
            LAYOUT_AddChild, ButtonObject,
                GA_ID, TOOL_KEYMAP,
                GA_Text, "KeymapMaster - Keymap Creator Converter and Editor",
                GA_RelVerify, TRUE,
                TAG_DONE),
            CHILD_WeightedHeight, 0,

            LAYOUT_AddChild, SpaceObject,
                TAG_DONE),
            
            /* Quit button */
            LAYOUT_AddChild, ButtonObject,
                GA_ID, TOOL_QUIT,
                GA_Text, "Quit",
                GA_RelVerify, TRUE,
                TAG_DONE),
            CHILD_WeightedHeight, 0,
            TAG_DONE),
        TAG_DONE);
    
    if (!main_window) return FALSE;
    
    window = (struct Window *)DoMethod(main_window, WM_OPEN, NULL);
    if (!window) {
        DisposeObject(main_window);
        main_window = NULL;
        return FALSE;
    }
    
    return TRUE;
}

void launch_tool(const char *tool_rel) {
    /* PROGDIR: is the AmigaOS assign that always points to the directory
     * containing this binary -- i.e. the suite root where CatalogMaster/,
     * FontMaster/, KeymapMaster/ all live as siblings.
     * Using it avoids any path-string or CurrentDir manipulation and
     * works correctly regardless of volume names with spaces. */
    char full_path[256];
    BPTR seg = 0;

    full_path[0] = '\0';
    strncat(full_path, "PROGDIR:", sizeof(full_path) - 1);
    strncat(full_path, tool_rel, sizeof(full_path) - 1 - strlen(full_path));

    seg = LoadSeg((STRPTR)full_path);

    if (seg) {
        struct TagItem tags[5];
        struct Process *proc;

        tags[0].ti_Tag  = NP_Seglist;
        tags[0].ti_Data = (ULONG)seg;
        tags[1].ti_Tag  = NP_FreeSeglist;
        tags[1].ti_Data = TRUE;
        tags[2].ti_Tag  = NP_Name;
        tags[2].ti_Data = (ULONG)tool_rel;
        tags[3].ti_Tag  = NP_StackSize;
        tags[3].ti_Data = 100000;
        tags[4].ti_Tag  = TAG_DONE;
        tags[4].ti_Data = 0;

        proc = CreateNewProc(tags);
        if (!proc)
            UnLoadSeg(seg);
    } else {
        struct EasyStruct es;
        es.es_StructSize   = sizeof(struct EasyStruct);
        es.es_Flags        = 0;
        es.es_Title        = "Launch Error";
        es.es_TextFormat   = "Could not load %s\nMake sure all tool drawers are\nsiblings of the LocaleMaster drawer.";
        es.es_GadgetFormat = "OK";
        EasyRequest(window, &es, NULL, full_path);
    }
}

void event_loop(void) {
    ULONG signals = 0;
    BOOL running = TRUE;
    ULONG result;
    UWORD code;
    
    while (running) {
        result = DoMethod(main_window, WM_HANDLEINPUT, &code);
        
        switch (result & WMHI_CLASSMASK) {
            case WMHI_CLOSEWINDOW:
                running = FALSE;
                break;
            
            case WMHI_GADGETUP:
                switch (result & WMHI_GADGETMASK) {
                    case TOOL_CATALOG:
                        launch_tool("CatalogMaster/CatalogMaster");
                        break;
                    
                    case TOOL_FONT:
                        launch_tool("FontMaster/FontMaster");
                        break;

                    case TOOL_KEYMAP:
                        launch_tool("KeymapMaster/KeymapMaster");
                        break;
                    
                    case TOOL_QUIT:
                        running = FALSE;
                        break;
                }
                break;
        }
        
        /* Don't wait if result is WMHI_LASTMSG */
        if ((result & WMHI_CLASSMASK) == WMHI_LASTMSG) {
            Wait(1L << window->UserPort->mp_SigBit);
        }
    }
}

void cleanup(void) {
    if (window) {
        DoMethod(main_window, WM_CLOSE);
        window = NULL;
    }
    
    if (main_window) {
        DisposeObject(main_window);
        main_window = NULL;
    }
    
    if (LabelBase) CloseLibrary(LabelBase);
    if (SpaceBase) CloseLibrary(SpaceBase);
    if (ButtonBase) CloseLibrary(ButtonBase);
    if (LayoutBase) CloseLibrary(LayoutBase);
    if (WindowBase) CloseLibrary(WindowBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
}

int main(int argc, char **argv) {
    int rc = 0;
    struct Process *proc;
    
    /* Open libraries */
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    if (!IntuitionBase) {
        printf("Cannot open intuition.library v39+\n");
        return 20;
    }

    /* Name our process if launched from WB */
    proc = (struct Process *)FindTask(NULL);
    if (proc && proc->pr_CLI == 0) {
        static char proc_name[] = "LocaleMaster";
        proc->pr_Task.tc_Node.ln_Name = proc_name;
    }
    
    WindowBase = OpenLibrary("window.class", 0);
    LayoutBase = OpenLibrary("gadgets/layout.gadget", 0);
    ButtonBase = OpenLibrary("gadgets/button.gadget", 0);
    SpaceBase = OpenLibrary("gadgets/space.gadget", 0);
    LabelBase = OpenLibrary("images/label.image", 0);
    
    if (!WindowBase || !LayoutBase || !ButtonBase || !SpaceBase || !LabelBase) {
        printf("Cannot open ReAction classes\n");
        rc = 20;
        goto done;
    }
    
    /* Create and show GUI */
    if (!create_launcher_gui()) {
        printf("Cannot create GUI\n");
        rc = 10;
        goto done;
    }
    
    /* Event loop */
    event_loop();
    
done:
    cleanup();
    return rc;
}
