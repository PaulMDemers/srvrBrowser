#include "decode.h"
#include <stdlib.h>
#include <string.h>

int render_xpc_decode(xpc_object_t reply, const wire_header *request, render_frame *frame) {
    if (!reply || !request || !frame || !wire_request_valid(request)) return RENDER_INVALID;
    if (xpc_get_type(reply) != XPC_TYPE_DICTIONARY) return RENDER_FAILED;
    xpc_object_t header = xpc_dictionary_get_value(reply, "header");
    if (!header || xpc_get_type(header) != XPC_TYPE_DATA ||
        xpc_data_get_length(header) != WIRE_HEADER) return RENDER_FAILED;
    const unsigned char *encoded = xpc_data_get_bytes_ptr(header);
    wire_header decoded;
    if (!encoded || !wire_decode(encoded, &decoded) || !wire_reply_valid(&decoded, request))
        return RENDER_FAILED;
    if (decoded.kind == WIRE_REJECT) {
        size_t count = xpc_dictionary_get_count(reply);
        if (count == 1) return RENDER_REJECTED;
        xpc_object_t busy = xpc_dictionary_get_value(reply, "busy");
        return count == 2 && busy && xpc_get_type(busy) == XPC_TYPE_BOOL &&
               xpc_bool_get_value(busy) ? RENDER_BUSY : RENDER_FAILED;
    }
    if (xpc_dictionary_get_count(reply) != 2) return RENDER_FAILED;
    xpc_object_t body = xpc_dictionary_get_value(reply, "body");
    if (!body || xpc_get_type(body) != XPC_TYPE_DATA ||
        xpc_data_get_length(body) != decoded.length) return RENDER_FAILED;
    const void *bytes = xpc_data_get_bytes_ptr(body);
    if (!bytes) return RENDER_FAILED;
    uint32_t *pixels = malloc(decoded.length);
    if (!pixels) return RENDER_FAILED;
    memcpy(pixels, bytes, decoded.length);
    if (!wire_unpack_pixels(pixels, decoded.width * decoded.height)) {
        free(pixels);
        return RENDER_FAILED;
    }
    render_frame next = {.id = decoded.id, .width = decoded.width, .height = decoded.height,
                         .scroll = decoded.scroll, .document_height = decoded.document_height,
                         .pixels = pixels};
    render_frame_dispose(frame);
    *frame = next;
    return RENDER_OK;
}
