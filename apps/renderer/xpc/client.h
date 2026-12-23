#ifndef SB_RENDERER_XPC_CLIENT_H
#define SB_RENDERER_XPC_CLIENT_H
#include "../process.h"
#include <sys/types.h>
#include <stdint.h>
#include <xpc/xpc.h>

/* Private test transport. Returns a retained reply dictionary, or NULL.
 * The optional process ID is diagnostic only. Never use it for authorization. */
xpc_object_t render_xpc_exchange(xpc_object_t request, int timeout_ms, pid_t *pid,
                                 int *status);
/* Internal shared deadline and cancellation helpers for a whole render. */
int render_xpc_deadline(int timeout_ms, int cancel_fd, uint64_t *deadline);
int render_xpc_check(int cancel_fd, uint64_t deadline);
xpc_object_t render_xpc_exchange_until(xpc_object_t request, uint64_t deadline,
                                       int cancel_fd, pid_t *pid, int *status);
#endif
