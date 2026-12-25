/*
 * lm_update.h - Aminet version checks, and installing or updating a
 * package by running its own installer.
 */
#ifndef LM_UPDATE_H
#define LM_UPDATE_H

#include <exec/types.h>

/* Read Version: from every package's Aminet readme. quiet: no requester
 * when the network is missing (used for the check at start). */
void lm_check_updates(BOOL quiet);

/* Download, unpack and run the installer of a package. want_tool is the
 * tool the user asked for (or -1), so e.g. KeymapSwitch gets ticked in the
 * VirtKey installer. TRUE when the installer finished. */
BOOL lm_install_package(int pkg, int want_tool);

/* Install every package that has a newer version on Aminet, LocaleMaster
 * itself last. */
void lm_update_all(void);

/* Start a tool the way Workbench does (icon tool types, stack). */
BOOL lm_launch_tool(int tool);

/* ENV:LocaleMaster/Mirror: a drawer holding <Name>.readme and <Name>.lha
 * (a local copy of the Aminet files). When set, checks and installs read
 * from it instead of Aminet; no network is needed. TRUE and the drawer in
 * out when set. */
BOOL lm_update_mirror(char *out, int out_len);

/* Set when LocaleMaster's own installer finished: offer a restart. */
extern BOOL lm_self_updated;

#endif /* LM_UPDATE_H */
