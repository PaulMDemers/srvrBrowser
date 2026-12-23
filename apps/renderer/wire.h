#ifndef SB_RENDERER_WIRE_H
#define SB_RENDERER_WIRE_H

#include <stdbool.h>
#include <stdint.h>

/* A fresh local stream carries one request and one reply. No native structs,
 * addresses or handles cross the boundary. All words use big-endian order. */
enum {
    WIRE_FD = 3, WIRE_HEADER = 32,
    WIRE_RENDER = 1, WIRE_FRAME = 2, WIRE_REJECT = 3,
    WIRE_MAX_WIDTH = 1024, WIRE_MAX_HEIGHT = 768,
    WIRE_MAX_INPUT = 1024 * 1024, WIRE_MAX_SCROLL = 16 * 1024 * 1024
};
typedef struct {
    uint32_t kind, id, width, height, scroll, length, document_height;
} wire_header;

/* Encoding is separate from validation so tests can send invalid headers. */
void wire_encode(unsigned char bytes[WIRE_HEADER], const wire_header *header);
bool wire_decode(const unsigned char bytes[WIRE_HEADER], wire_header *header);
bool wire_request_valid(const wire_header *request);
bool wire_reply_valid(const wire_header *reply, const wire_header *request);
/* In-place 0x00RRGGBB to/from four bytes [0,R,G,B]. Reject out-of-range pixels. */
bool wire_pack_pixels(uint32_t *pixels, uint32_t count);
bool wire_unpack_pixels(uint32_t *pixels, uint32_t count);

#endif
