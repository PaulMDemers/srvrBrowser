#include "paint.h"
#include "core/internal.h"
#include "srvrui/paint_internal.h"
#include <srvr_browser/srvrui.h>
#include <stdlib.h>

uint32_t *render_paint(const wire_header *request, const unsigned char *html, wire_header *reply) {
    return render_paint_cancelable(request, html, reply, NULL, NULL);
}

uint32_t *render_paint_cancelable(const wire_header *request, const unsigned char *html,
                                  wire_header *reply, bool (*cancelled)(void *), void *context) {
    if (!reply) return NULL;
    if (!request) {
        *reply = (wire_header){.kind = WIRE_REJECT};
        return NULL;
    }
    wire_header input = *request;
    request = &input;
    *reply = (wire_header){.kind = WIRE_REJECT};
    reply->id = request->id;
    reply->width = request->width;
    reply->height = request->height;
    reply->scroll = request->scroll;
    if (!wire_request_valid(request) || !html) return NULL;
    size_t count = (size_t)request->width * request->height;
    if (count > SIZE_MAX / sizeof(uint32_t) || (cancelled && cancelled(context))) return NULL;
    uint32_t *pixels = NULL;
    sb_style_budget budget = {.remaining = RENDER_STYLE_WORK, .until_poll = SB_STYLE_POLL,
                              .cancelled = cancelled, .context = context};
    sb_view *view = sb_srvrui_create(NULL);
    if (!view) return NULL;
    view->style_budget = &budget;
    if (sb_view_load_html(view, html, request->length) ||
        (cancelled && cancelled(context))) goto reject;
    if (sb_view_layout(view, (int)request->width) || (cancelled && cancelled(context))) goto reject;

    struct desk_canvas canvas;
    sb_paint_budget paint = {.remaining = RENDER_PAINT_WORK, .until_poll = SB_PAINT_POLL,
                             .cancelled = cancelled, .context = context};
    struct desk_rect frame = {0, 0, (int)request->width, (int)request->height};
    pixels = malloc(count * sizeof *pixels);
    if (!pixels || desk_canvas_init(&canvas, pixels, (int)request->width, (int)request->height,
                                    (int)request->width) ||
        sb_srvrui_paint_budgeted(view, &canvas, frame, (int)request->scroll, &paint) ||
        (cancelled && cancelled(context))) goto reject;
    if (!wire_pack_pixels(pixels, (uint32_t)count) || (cancelled && cancelled(context))) goto reject;

    reply->kind = WIRE_FRAME;
    reply->length = (uint32_t)(count * sizeof *pixels);
    reply->document_height = (uint32_t)sb_view_height(view);
    sb_view_destroy(view);
    return pixels;

reject:
    free(pixels);
    sb_view_destroy(view);
    return NULL;
}
