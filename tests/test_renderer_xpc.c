#include "renderer_css_work.h"
#include "renderer_paint_work.h"
#include "client.h"
#include "renderer_xpc_admission.h"
#include "run.h"
#include "test_ids.h"
#include "wire.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <xpc/xpc.h>

static char *read_file(const char *path, size_t *length) {
    FILE *file = fopen(path, "rb");
    assert(file && !fseek(file, 0, SEEK_END));
    long n = ftell(file);
    assert(n > 0 && n <= WIRE_MAX_INPUT && !fseek(file, 0, SEEK_SET));
    char *bytes = malloc((size_t)n);
    assert(bytes && fread(bytes, 1, (size_t)n, file) == (size_t)n && !fclose(file));
    *length = (size_t)n;
    return bytes;
}
static xpc_object_t request(const wire_header *header, const void *body, size_t length) {
    unsigned char encoded[WIRE_HEADER];
    wire_encode(encoded, header);
    xpc_object_t object = xpc_dictionary_create(NULL, NULL, 0);
    assert(object);
    xpc_dictionary_set_data(object, "header", encoded, sizeof encoded);
    xpc_dictionary_set_data(object, "body", body, length);
    return object;
}
static xpc_object_t exchange(xpc_object_t object) {
    pid_t pid = 0;
    xpc_object_t reply = render_xpc_exchange(object, 30000, &pid, NULL);
    assert(reply && xpc_get_type(reply) == XPC_TYPE_DICTIONARY && pid > 0 && pid != getpid());
    static int reported = 0;
    if (!reported) { printf("renderer XPC peer pid=%ld\n", (long)pid); reported = 1; }
    return reply;
}
static void invalid(xpc_object_t object) {
    xpc_object_t reply = exchange(object);
    xpc_object_t marker = xpc_dictionary_get_value(reply, "invalid");
    assert(xpc_dictionary_get_count(reply) == 1 && marker &&
           xpc_get_type(marker) == XPC_TYPE_BOOL && xpc_dictionary_get_bool(reply, "invalid"));
    xpc_release(reply);
    xpc_release(object);
}
static void compare(const char *html, size_t length, uint32_t width, uint32_t height,
                    uint32_t scroll, uint32_t id) {
    wire_header sent = {.kind = WIRE_RENDER, .id = id, .width = width, .height = height,
                        .scroll = scroll, .length = (uint32_t)length};
    xpc_object_t object = request(&sent, html, length);
    xpc_object_t reply = exchange(object);
    assert(xpc_dictionary_get_count(reply) == 2);
    xpc_object_t header_value = xpc_dictionary_get_value(reply, "header");
    xpc_object_t body_value = xpc_dictionary_get_value(reply, "body");
    assert(header_value && body_value && xpc_get_type(header_value) == XPC_TYPE_DATA &&
           xpc_get_type(body_value) == XPC_TYPE_DATA);
    size_t header_length = 0, body_length = 0;
    const void *header_data = xpc_dictionary_get_data(reply, "header", &header_length);
    const void *body_data = xpc_dictionary_get_data(reply, "body", &body_length);
    wire_header got;
    assert(header_data && body_data && header_length == WIRE_HEADER && wire_decode(header_data, &got) &&
           wire_reply_valid(&got, &sent) && got.kind == WIRE_FRAME && body_length == got.length);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, (int)width));
    assert(got.document_height == (uint32_t)sb_view_height(view));
    size_t count = (size_t)width * height;
    uint32_t *expected = calloc(count, sizeof *expected), *actual = malloc(body_length);
    assert(expected && actual);
    memcpy(actual, body_data, body_length);
    assert(wire_unpack_pixels(actual, (uint32_t)count));
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, expected, (int)width, (int)height, (int)width));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, (int)width, (int)height}, (int)scroll));
    assert(!memcmp(actual, expected, body_length));
    free(actual);
    free(expected);
    sb_view_destroy(view);
    xpc_release(reply);
    xpc_release(object);
}
static void runner_recovery(const char *html, size_t length) {
    render_frame frame = {0};
    assert(render_xpc_run(html, length, 42, 320, 240, 0, 30000, &frame) == RENDER_OK);
    assert(frame.pixels && frame.id == 42 && frame.width == 320 && frame.height == 240);
    render_frame saved = frame;
    size_t bytes = (size_t)frame.width * frame.height * sizeof *frame.pixels;
    uint32_t *pixels = malloc(bytes);
    assert(pixels);
    memcpy(pixels, frame.pixels, bytes);
    assert(render_xpc_run(html, length, RENDER_TEST_DELAY, 320, 240, 0, 20, &frame) == RENDER_TIMEOUT);
    assert(frame.pixels == saved.pixels && frame.id == saved.id && frame.width == saved.width &&
           frame.height == saved.height && frame.scroll == saved.scroll &&
           frame.document_height == saved.document_height && !memcmp(frame.pixels, pixels, bytes));
    assert(render_xpc_run(html, length, RENDER_TEST_DISCONNECT, 320, 240, 0, 5000, &frame) == RENDER_FAILED);
    assert(frame.pixels == saved.pixels && frame.id == saved.id && frame.width == saved.width &&
           frame.height == saved.height && frame.scroll == saved.scroll &&
           frame.document_height == saved.document_height && !memcmp(frame.pixels, pixels, bytes));
    size_t css_length = 0;
    unsigned char *css_page = renderer_css_page(&css_length);
    assert(css_page && css_length);
    assert(render_xpc_run(css_page, css_length, 44, 320, 240, 0, 30000, &frame) ==
           RENDER_REJECTED);
    assert(frame.pixels == saved.pixels && frame.id == saved.id && frame.width == saved.width &&
           frame.height == saved.height && frame.scroll == saved.scroll &&
           frame.document_height == saved.document_height && !memcmp(frame.pixels, pixels, bytes));
    free(css_page);
    size_t paint_length = 0;
    unsigned char *paint_page = renderer_paint_page(&paint_length);
    assert(paint_page && paint_length);
    assert(render_xpc_run(paint_page, paint_length, 45, 320, 240, 0, 30000, &frame) ==
           RENDER_REJECTED);
    assert(frame.pixels == saved.pixels && frame.id == saved.id && frame.width == saved.width &&
           frame.height == saved.height && frame.scroll == saved.scroll &&
           frame.document_height == saved.document_height && !memcmp(frame.pixels, pixels, bytes));
    free(paint_page);
    assert(render_xpc_run(html, length, 43, 64, 64, 0, 30000, &frame) == RENDER_OK);
    assert(frame.pixels && frame.id == 43 && frame.width == 64 && frame.height == 64);
    free(pixels);
    render_frame_dispose(&frame);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *marker = fopen(RENDER_TEST_MARKER, "rb");
    assert(marker && fgetc(marker) == 'S' && !fclose(marker));
    size_t length;
    char *html = read_file(argv[1], &length);
    compare(html, length, 800, 600, 0, 1);
    compare(html, length, 320, 240, 150, 2);
    compare(html, length, WIRE_MAX_WIDTH, WIRE_MAX_HEIGHT, 0, 3);
    char deep[1000];
    size_t used = 0;
    for (int i = 0; i < 160; ++i) { memcpy(deep + used, "<div>", 5); used += 5; }
    wire_header sent = {.kind = WIRE_RENDER, .id = 4, .width = 64, .height = 64, .length = (uint32_t)used};
    xpc_object_t object = request(&sent, deep, used);
    xpc_object_t reply = exchange(object);
    size_t header_length = 0;
    const void *header_data = xpc_dictionary_get_data(reply, "header", &header_length);
    wire_header got;
    assert(xpc_dictionary_get_count(reply) == 1 && header_data && header_length == WIRE_HEADER &&
           wire_decode(header_data, &got) && wire_reply_valid(&got, &sent) && got.kind == WIRE_REJECT &&
           !xpc_dictionary_get_value(reply, "body"));
    xpc_release(reply); xpc_release(object);

    sent = (wire_header){.kind = WIRE_RENDER, .id = 0, .width = 64, .height = 64, .length = 3};
    invalid(request(&sent, "abc", 3));
    sent.id = 5;
    unsigned char valid_header[WIRE_HEADER];
    wire_encode(valid_header, &sent);
    object = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_data(object, "header", valid_header, sizeof valid_header);
    invalid(object);
    object = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_data(object, "header", valid_header, sizeof valid_header);
    xpc_dictionary_set_string(object, "body", "abc");
    invalid(object);
    object = request(&sent, "abc", 3);
    xpc_dictionary_set_bool(object, "extra", true);
    invalid(object);
    object = request(&sent, "ab", 2);
    invalid(object);
    object = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(object, "header", "not data");
    xpc_dictionary_set_data(object, "body", "abc", 3);
    invalid(object);
    object = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_data(object, "header", "short", 5);
    xpc_dictionary_set_data(object, "body", "abc", 3);
    invalid(object);
    object = xpc_dictionary_create(NULL, NULL, 0);
    unsigned char encoded[WIRE_HEADER];
    wire_encode(encoded, &sent);
    encoded[0] ^= 1;
    xpc_dictionary_set_data(object, "header", encoded, sizeof encoded);
    xpc_dictionary_set_data(object, "body", "abc", 3);
    invalid(object);
    sent.length = WIRE_MAX_INPUT + 1;
    unsigned char *oversized = calloc((size_t)sent.length, 1);
    assert(oversized);
    object = request(&sent, oversized, sent.length);
    free(oversized);
    invalid(object);
    sent.length = 3; sent.width = WIRE_MAX_WIDTH + 1;
    object = request(&sent, "abc", 3);
    invalid(object);
    compare(html, length, 64, 64, 0, 6);
    const char suffix[] = "--><p>Visible</p>";
    char *maximum = malloc(WIRE_MAX_INPUT);
    assert(maximum);
    memcpy(maximum, "<!--", 4);
    memset(maximum + 4, 'x', WIRE_MAX_INPUT - 4 - (sizeof suffix - 1));
    memcpy(maximum + WIRE_MAX_INPUT - (sizeof suffix - 1), suffix, sizeof suffix - 1);
    compare(maximum, WIRE_MAX_INPUT, 64, 64, 0, 7);
    free(maximum);
    pid_t pid = 123;
    object = xpc_string_create("not a dictionary");
    assert(object && !render_xpc_exchange(object, 1000, &pid, NULL) && pid == 0);
    xpc_release(object);
    pid = 123;
    object = request(&sent, "abc", 3);
    assert(!render_xpc_exchange(object, -1, &pid, NULL) && pid == 0);
    xpc_release(object);
    renderer_xpc_admission(NULL, NULL);
    runner_recovery(html, length);
    free(html);
    puts("XPC renderer tests passed");
    return 0;
}
