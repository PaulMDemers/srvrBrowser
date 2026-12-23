#include "wire.h"
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    wire_header request = {.kind = WIRE_RENDER, .id = 0x01020304,
        .width = WIRE_MAX_WIDTH, .height = WIRE_MAX_HEIGHT,
        .scroll = WIRE_MAX_SCROLL, .length = WIRE_MAX_INPUT};
    const unsigned char expected[WIRE_HEADER] = {
        'S', 'B', 'R', '1', 0, 0, 0, 1, 1, 2, 3, 4,
        0, 0, 4, 0, 0, 0, 3, 0, 1, 0, 0, 0,
        0, 16, 0, 0, 0, 0, 0, 0
    };
    unsigned char bytes[WIRE_HEADER];
    wire_header decoded;
    wire_encode(bytes, &request);
    assert(!memcmp(bytes, expected, sizeof bytes));
    assert(wire_decode(expected, &decoded));
    assert(decoded.kind == request.kind && decoded.id == request.id && decoded.width == request.width &&
           decoded.height == request.height && decoded.scroll == request.scroll &&
           decoded.length == request.length && decoded.document_height == 0);
    bytes[3] = '0';
    assert(!wire_decode(bytes, &decoded));
    assert(wire_request_valid(&request));
    wire_header minimum = {.kind = WIRE_RENDER, .id = 1, .width = 1, .height = 1, .length = 1};
    assert(wire_request_valid(&minimum));

#define BAD_REQUEST(field, value) do { wire_header bad = request; bad.field = (value); \
    assert(!wire_request_valid(&bad)); } while (0)
    BAD_REQUEST(kind, WIRE_FRAME); BAD_REQUEST(id, 0);
    BAD_REQUEST(width, 0); BAD_REQUEST(width, WIRE_MAX_WIDTH + 1);
    BAD_REQUEST(height, 0); BAD_REQUEST(height, WIRE_MAX_HEIGHT + 1);
    BAD_REQUEST(scroll, WIRE_MAX_SCROLL + 1);
    BAD_REQUEST(length, 0); BAD_REQUEST(length, WIRE_MAX_INPUT + 1);
    BAD_REQUEST(document_height, 1);
#undef BAD_REQUEST

    wire_header reply = request;
    reply.kind = WIRE_FRAME;
    reply.length = 4u * request.width * request.height;
    reply.document_height = INT_MAX;
    assert(wire_reply_valid(&reply, &request));
    reply.document_height = 0;
    assert(wire_reply_valid(&reply, &request));
#define BAD_REPLY(field, value) do { wire_header bad = reply; bad.field = (value); \
    assert(!wire_reply_valid(&bad, &request)); } while (0)
    BAD_REPLY(kind, WIRE_RENDER); BAD_REPLY(id, request.id + 1);
    BAD_REPLY(width, request.width - 1); BAD_REPLY(height, request.height - 1);
    BAD_REPLY(scroll, request.scroll - 1); BAD_REPLY(length, reply.length - 1);
    BAD_REPLY(document_height, (uint32_t)INT_MAX + 1u);
#undef BAD_REPLY
    wire_header malformed = request;
    malformed.width = 0;
    assert(!wire_reply_valid(&reply, &malformed));
    reply.kind = WIRE_REJECT;
    reply.length = 0;
    assert(wire_reply_valid(&reply, &request));
    reply.length = 1;
    assert(!wire_reply_valid(&reply, &request));
    reply.length = 0;
    reply.document_height = 1;
    assert(!wire_reply_valid(&reply, &request));
    reply.document_height = 0;
    reply.id++;
    assert(!wire_reply_valid(&reply, &request));

    uint32_t pixels[] = {0, 0x123456, 0xffffff};
    const unsigned char packed[] = {0, 0, 0, 0, 0, 0x12, 0x34, 0x56, 0, 0xff, 0xff, 0xff};
    assert(wire_pack_pixels(pixels, 3) && !memcmp(pixels, packed, sizeof packed));
    assert(wire_unpack_pixels(pixels, 3) && pixels[0] == 0 && pixels[1] == 0x123456 &&
           pixels[2] == 0xffffff);
    uint32_t bad_pixel = 0x01000000;
    assert(!wire_pack_pixels(&bad_pixel, 1));
    const unsigned char invalid[] = {1, 0, 0, 0};
    memcpy(&bad_pixel, invalid, sizeof invalid);
    assert(!wire_unpack_pixels(&bad_pixel, 1));
    puts("renderer wire tests passed");
    return 0;
}
