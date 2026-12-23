#include "paint.h"
#include "core/internal.h"
#include "renderer_css_work.h"
#include "renderer_paint_work.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned calls, stop; } poll_state;
static bool cancelled(void *context) {
    poll_state *state = context;
    ++state->calls;
    return state->stop && state->calls >= state->stop;
}
static void rejected(const wire_header *reply, const wire_header *request) {
    assert(reply->kind == WIRE_REJECT && !reply->length && !reply->document_height);
    assert(wire_reply_valid(reply, request));
}
static void equal_reply(const wire_header *a, const wire_header *b) {
    assert(a->kind == b->kind && a->id == b->id && a->width == b->width &&
           a->height == b->height && a->scroll == b->scroll && a->length == b->length &&
           a->document_height == b->document_height);
}
static void css_work(void) {
    size_t length;
    unsigned char *page = renderer_css_page(&length);
    sb_view *local = sb_srvrui_create(NULL);
    assert(local && !sb_view_load_html(local, page, length) && !sb_view_layout(local, 320));
    sb_view_destroy(local);
    wire_header request = {.kind = WIRE_RENDER, .id = 20, .width = 320, .height = 240,
                           .length = (uint32_t)length};
    wire_header reply;
    poll_state state = {.stop = 3};
    assert(!render_paint_cancelable(&request, page, &reply, cancelled, &state));
    rejected(&reply, &request);
    assert(state.calls == state.stop);

    /* The first poll precedes allocation. Every remaining poll in this
     * rejected load comes from the matching loop, before layout starts. */
    state = (poll_state){0};
    assert(!render_paint_cancelable(&request, page, &reply, cancelled, &state));
    rejected(&reply, &request);
    assert(state.calls == 1 + RENDER_STYLE_WORK / SB_STYLE_POLL);

    /* Half as many paragraphs fit one full style pass. Adding a media
     * rule requires a second pass, sharing the original allowance. */
    unsigned char *end = (unsigned char *)strstr((char *)page, "</style>");
    assert(end);
    size_t prefix = (size_t)(end - page) + sizeof("</style>") - 1;
    size_t half = prefix + (length - prefix) / 2;
    request.length = (uint32_t)half;
    uint32_t *pixels = render_paint(&request, page, &reply);
    assert(pixels && reply.kind == WIRE_FRAME && wire_reply_valid(&reply, &request));
    free(pixels);
    const char media[] = "<style>@media (min-width:1px){p{color:#123456}}</style>";
    assert(half + sizeof media < length);
    memcpy(page + half, media, sizeof media - 1);
    request.length = (uint32_t)(half + sizeof media - 1);
    assert(!render_paint(&request, page, &reply));
    rejected(&reply, &request);
    free(page);
}
static void packed_color(const uint32_t *pixels, size_t count, unsigned char red,
                         unsigned char green, unsigned char blue) {
    const unsigned char *bytes = (const unsigned char *)pixels;
    for (size_t i = 0; i < count; ++i) {
        assert(bytes[4 * i] == 0 && bytes[4 * i + 1] == red &&
               bytes[4 * i + 2] == green && bytes[4 * i + 3] == blue);
    }
}
static void paint_work(void) {
    size_t length = 0;
    unsigned char *page = renderer_paint_page(&length);
    assert(page && length <= WIRE_MAX_INPUT);
    wire_header request = {.kind = WIRE_RENDER, .id = 21, .width = 1024, .height = 768,
                           .length = (uint32_t)length};
    wire_header reply;

    /* Count the initial CSS polls independently: the next checks are the
     * explicit post-load and post-layout checks, followed by a paint poll. */
    poll_state style = {0};
    sb_view *view = sb_srvrui_create(NULL);
    assert(view);
    sb_style_budget budget = {.remaining = RENDER_STYLE_WORK, .until_poll = SB_STYLE_POLL,
                              .cancelled = cancelled, .context = &style};
    view->style_budget = &budget;
    assert(!sb_view_load_html(view, page, length) && !sb_view_layout(view, 1024));
    sb_view_destroy(view);

    poll_state during = {.stop = style.calls + 4};
    assert(!render_paint_cancelable(&request, page, &reply, cancelled, &during));
    assert(during.calls == during.stop);
    rejected(&reply, &request);

    /* The 2,048 full-viewport layers exceed the work allowance. */
    assert(!render_paint(&request, page, &reply));
    rejected(&reply, &request);

    /* The same document fits when each layer is clipped to a small canvas. */
    request.width = 32;
    request.height = 32;
    uint32_t *pixels = render_paint(&request, page, &reply);
    assert(pixels && reply.kind == WIRE_FRAME && wire_reply_valid(&reply, &request));
    packed_color(pixels, (size_t)request.width * request.height, 0x20, 0x40, 0x60);
    free(pixels);

    /* A full viewport scrolled below the document paints only the canvas. */
    request.width = 1024;
    request.height = 768;
    request.scroll = 2048;
    pixels = render_paint(&request, page, &reply);
    assert(pixels && reply.kind == WIRE_FRAME && wire_reply_valid(&reply, &request));
    packed_color(pixels, (size_t)request.width * request.height, 0xff, 0xff, 0xff);
    free(pixels);
    free(page);
}
int main(void) {
    css_work();
    paint_work();
    static const unsigned char html[] = "<style>body{background-color:#123456}</style><p>Visible</p>";
    wire_header request = {.kind = WIRE_RENDER, .id = 12, .width = 64, .height = 48,
                           .scroll = 7, .length = sizeof html - 1};
    wire_header baseline_reply;
    uint32_t *baseline = render_paint(&request, html, &baseline_reply);
    assert(baseline && baseline_reply.kind == WIRE_FRAME && wire_reply_valid(&baseline_reply, &request));

    for (unsigned stop = 1; stop <= 5; ++stop) {
        poll_state state = {.stop = stop};
        wire_header reply;
        assert(!render_paint_cancelable(&request, html, &reply, cancelled, &state));
        assert(state.calls == stop);
        rejected(&reply, &request);
        /* Each cancelled run leaves the renderer usable. */
        poll_state recovery = {0};
        uint32_t *pixels = render_paint_cancelable(&request, html, &reply, cancelled, &recovery);
        assert(pixels && recovery.calls == 5);
        equal_reply(&reply, &baseline_reply);
        assert(!memcmp(pixels, baseline, baseline_reply.length));
        free(pixels);
    }
    wire_header reply;
    uint32_t *pixels = render_paint_cancelable(&request, html, &reply, NULL, NULL);
    assert(pixels);
    equal_reply(&reply, &baseline_reply);
    assert(!memcmp(pixels, baseline, baseline_reply.length));
    free(pixels);

    poll_state state = {0};
    wire_header invalid = request;
    invalid.width = 0;
    assert(!render_paint_cancelable(&invalid, html, &reply, cancelled, &state));
    assert(state.calls == 0 && reply.kind == WIRE_REJECT && !reply.length);
    assert(!render_paint_cancelable(&request, NULL, &reply, cancelled, &state));
    assert(state.calls == 0);
    rejected(&reply, &request);
    assert(!render_paint_cancelable(NULL, html, &reply, cancelled, &state));
    assert(state.calls == 0 && reply.kind == WIRE_REJECT);
    assert(!render_paint_cancelable(&request, html, NULL, cancelled, &state));
    assert(state.calls == 0);

    unsigned char deep[800];
    for (size_t i = 0; i < sizeof deep; i += 5) memcpy(deep + i, "<div>", 5);
    wire_header too_deep = request;
    too_deep.length = sizeof deep;
    state = (poll_state){0};
    assert(!render_paint_cancelable(&too_deep, deep, &reply, cancelled, &state));
    rejected(&reply, &too_deep);
    assert(state.calls == 1);
    pixels = render_paint(&request, html, &reply);
    assert(pixels);
    equal_reply(&reply, &baseline_reply);
    assert(!memcmp(pixels, baseline, baseline_reply.length));
    free(pixels);
    free(baseline);
    puts("renderer paint cancellation passed");
    return 0;
}
