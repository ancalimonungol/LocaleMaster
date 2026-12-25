/*
 * lm_gui.h - the LocaleMaster window: one card per tool, a status bar with
 * a progress gauge, and LocaleMaster's own version line.
 */
#ifndef LM_GUI_H
#define LM_GUI_H

#include <exec/types.h>
#include <intuition/intuition.h>

BOOL lm_gui_open(void);
void lm_gui_close(void);

/* Run until the user quits. */
void lm_gui_run(void);

/* The check at start (Settings > Check for Updates at Start). */
void lm_gui_startup_check(void);

/* Rebuild every card from lm_tool_state / lm_pkg_state. */
void lm_gui_refresh(void);

/* Status bar text; progress gauge (total 0 hides the percentage). */
void lm_gui_status(const char *text);
void lm_gui_progress(ULONG done, ULONG total);

/* Busy mode: card buttons off, Cancel on. */
void lm_gui_busy(BOOL on);

/* Handle pending window input while busy. FALSE when the user cancelled
 * (Cancel button, close gadget). */
BOOL lm_gui_poll(void);

/* EasyRequest on the LocaleMaster window; body may use %s for s1 and s2.
 * Returns the gadget number (1 = first ... 0 = last). */
LONG lm_gui_request(const char *body, const char *gadgets, const char *s1, const char *s2);

struct Window *lm_gui_window(void);

/* Settings (ENVARC:LocaleMaster/...) */
extern BOOL lm_opt_check_at_start;
extern BOOL lm_opt_use_https;
extern BOOL lm_opt_keep_downloads;

#endif /* LM_GUI_H */
