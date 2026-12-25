/*
 * lm_lha.h - LhA archive extraction (-lh0-, -lh4-, -lh5-, -lh6-, -lh7-,
 * -lhd- directories; header levels 0, 1 and 2). Every file is checked
 * against the CRC-16 stored in its header.
 */
#ifndef LM_LHA_H
#define LM_LHA_H

#include <exec/types.h>

/* Called now and then with archive bytes done/total; FALSE cancels. */
typedef BOOL (*LMLhaPoll)(ULONG done, ULONG total);

#define LM_LHA_OK         0
#define LM_LHA_OPEN       1   /* cannot open the archive */
#define LM_LHA_FORMAT     2   /* not an LhA archive / damaged header */
#define LM_LHA_METHOD     3   /* compression method not supported */
#define LM_LHA_CRC        4   /* a file does not match its CRC */
#define LM_LHA_WRITE      5   /* cannot create a file or drawer */
#define LM_LHA_PATH       6   /* a member tries to leave the target drawer */
#define LM_LHA_MEMORY     7
#define LM_LHA_CANCELLED  8

/* Unpack archive into dest_dir (created if missing). On failure the
 * member's name is copied to bad_name (may be NULL). */
int lm_lha_extract(const char *archive, const char *dest_dir, LMLhaPoll poll,
                   char *bad_name, int bad_len);

#endif /* LM_LHA_H */
