/*
 * lm_net.h - HTTP(S) downloads from Aminet over AICore's transport.
 */
#ifndef LM_NET_H
#define LM_NET_H

#include <exec/types.h>

#define LM_AMINET_HOST "aminet.net"

/* Called while a download runs (also about every 2 s while waiting for
 * data); done/total in bytes, total 0 if unknown. Return FALSE to cancel. */
typedef BOOL (*LMNetPoll)(ULONG done, ULONG total);

#define LM_GET_OK         0
#define LM_GET_NOT_FOUND  1   /* HTTP 404 */
#define LM_GET_ERROR      2   /* see err text */
#define LM_GET_CANCELLED  3
#define LM_GET_NO_STACK   4   /* bsdsocket.library is not there */

/* TRUE when a TCP/IP stack is running (bsdsocket.library opens). */
BOOL lm_net_stack_present(void);

/* Use HTTPS when AmiSSL is installed (plain HTTP otherwise). */
void lm_net_set_https(BOOL on);

/* GET http(s)://host/path. With to_file the body is written there; with
 * to_mem it is copied into to_mem (at most mem_size - 1 bytes, then a
 * terminating 0) and *got is its length. Follows up to 4 redirects. */
int lm_http_get(const char *host, const char *path,
                const char *to_file, char *to_mem, ULONG mem_size, ULONG *got,
                LMNetPoll poll, char *err, int err_len);

void lm_net_cleanup(void);

#endif /* LM_NET_H */
