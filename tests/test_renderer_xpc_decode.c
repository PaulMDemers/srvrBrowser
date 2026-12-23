#include "decode.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xpc/xpc.h>

static xpc_object_t frame_reply(const wire_header *header, const void *body, size_t length) {
    unsigned char encoded[WIRE_HEADER];
    wire_encode(encoded, header);
    xpc_object_t reply = xpc_dictionary_create(NULL, NULL, 0);
    assert(reply);
    xpc_dictionary_set_data(reply, "header", encoded, sizeof encoded);
    if (body) xpc_dictionary_set_data(reply, "body", body, length);
    return reply;
}
static void unchanged(const render_frame *frame, const render_frame *before, const uint32_t pixels[4]) {
    assert(frame->pixels == before->pixels && frame->id == before->id && frame->width == before->width &&
           frame->height == before->height && frame->scroll == before->scroll &&
           frame->document_height == before->document_height && !memcmp(frame->pixels, pixels, 4 * sizeof *pixels));
}
static void malformed(xpc_object_t reply, const wire_header *request,
                      render_frame *frame, const render_frame *before, const uint32_t pixels[4]) {
    assert(render_xpc_decode(reply, request, frame) == RENDER_FAILED);
    unchanged(frame, before, pixels);
    xpc_release(reply);
}
int main(void) {
    wire_header request = {.kind = WIRE_RENDER, .id = 17, .width = 2, .height = 2,
                           .scroll = 5, .length = 8};
    wire_header header = {.kind = WIRE_FRAME, .id = 17, .width = 2, .height = 2,
                          .scroll = 5, .length = 16, .document_height = 77};
    const unsigned char body[] = {0,0x12,0x34,0x56, 0,0xab,0xcd,0xef,
                                  0,0,0,0, 0,0xff,0xff,0xff};
    const uint32_t pixels[] = {0x123456, 0xabcdef, 0, 0xffffff};
    render_frame frame = {0};
    xpc_object_t reply = frame_reply(&header, body, sizeof body);
    assert(render_xpc_decode(reply, &request, &frame) == RENDER_OK);
    assert(frame.id == 17 && frame.width == 2 && frame.height == 2 && frame.scroll == 5 &&
           frame.document_height == 77 && frame.pixels && !memcmp(frame.pixels, pixels, sizeof pixels));
    xpc_release(reply);
    render_frame before = frame;
    wire_header rejected = header;
    rejected.kind = WIRE_REJECT; rejected.length = 0; rejected.document_height = 0;
    reply = frame_reply(&rejected, NULL, 0);
    assert(render_xpc_decode(reply, &request, &frame) == RENDER_REJECTED);
    unchanged(&frame, &before, pixels);
    xpc_release(reply);
    reply = frame_reply(&rejected, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", true);
    assert(render_xpc_decode(reply, &request, &frame) == RENDER_BUSY);
    unchanged(&frame, &before, pixels);
    xpc_release(reply);
    reply = frame_reply(&rejected, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", false);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&rejected, NULL, 0);
    xpc_dictionary_set_uint64(reply, "busy", 1);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&rejected, NULL, 0);
    xpc_dictionary_set_string(reply, "busy", "true");
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&rejected, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", true);
    xpc_dictionary_set_bool(reply, "extra", true);
    malformed(reply, &request, &frame, &before, pixels);
    wire_header stale_rejection = rejected;
    ++stale_rejection.id;
    reply = frame_reply(&stale_rejection, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", true);
    malformed(reply, &request, &frame, &before, pixels);
    wire_header bad_rejection = rejected;
    bad_rejection.length = 1;
    reply = frame_reply(&bad_rejection, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", true);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&header, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", true);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&header, body, sizeof body);
    xpc_dictionary_set_bool(reply, "busy", true);
    malformed(reply, &request, &frame, &before, pixels);
    reply = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_bool(reply, "busy", true);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&rejected, body, 0);
    malformed(reply, &request, &frame, &before, pixels);
    wire_header bad = header; bad.id++;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    bad = header; bad.width++;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    bad = header; bad.height++;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    bad = header; bad.scroll++;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    bad = header; bad.length++;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    bad = header; bad.document_height = UINT32_MAX;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    bad = header; bad.kind = WIRE_RENDER;
    malformed(frame_reply(&bad, body, sizeof body), &request, &frame, &before, pixels);
    malformed(frame_reply(&header, body, sizeof body - 1), &request, &frame, &before, pixels);
    unsigned char longer[sizeof body + 1];
    memcpy(longer, body, sizeof body); longer[sizeof body] = 0;
    malformed(frame_reply(&header, longer, sizeof longer), &request, &frame, &before, pixels);
    unsigned char invalid_pixel[sizeof body];
    memcpy(invalid_pixel, body, sizeof body); invalid_pixel[0] = 1;
    malformed(frame_reply(&header, invalid_pixel, sizeof invalid_pixel), &request, &frame, &before, pixels);
    reply = frame_reply(&header, body, sizeof body);
    xpc_dictionary_set_bool(reply, "extra", true);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&header, NULL, 0);
    malformed(reply, &request, &frame, &before, pixels);
    reply = frame_reply(&header, body, sizeof body);
    xpc_dictionary_set_string(reply, "body", "wrong type");
    malformed(reply, &request, &frame, &before, pixels);
    unsigned char encoded[WIRE_HEADER + 1];
    wire_encode(encoded, &header);
    encoded[WIRE_HEADER] = 0;
    reply = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_data(reply, "header", encoded, WIRE_HEADER - 1);
    xpc_dictionary_set_data(reply, "body", body, sizeof body);
    malformed(reply, &request, &frame, &before, pixels);
    reply = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_data(reply, "header", encoded, sizeof encoded);
    xpc_dictionary_set_data(reply, "body", body, sizeof body);
    malformed(reply, &request, &frame, &before, pixels);
    reply = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(reply, "header", "wrong type");
    xpc_dictionary_set_data(reply, "body", body, sizeof body);
    malformed(reply, &request, &frame, &before, pixels);
    encoded[0] ^= 1;
    reply = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_data(reply, "header", encoded, WIRE_HEADER);
    xpc_dictionary_set_data(reply, "body", body, sizeof body);
    malformed(reply, &request, &frame, &before, pixels);
    reply = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_bool(reply, "invalid", true);
    malformed(reply, &request, &frame, &before, pixels);
    malformed(xpc_string_create("not a dictionary"), &request, &frame, &before, pixels);
    render_frame_dispose(&frame);
    puts("XPC renderer decode tests passed");
    return 0;
}
