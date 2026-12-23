#ifndef SB_RENDERER_XPC_DECODE_H
#define SB_RENDERER_XPC_DECODE_H

#include "../process.h"
#include "../wire.h"
#include <xpc/xpc.h>

/* The initialized frame changes only after a complete, valid frame reply. */
int render_xpc_decode(xpc_object_t reply, const wire_header *request, render_frame *frame);

#endif
