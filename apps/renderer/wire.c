#include "wire.h"
#include <limits.h>
#include <string.h>

static void put_word(unsigned char *bytes, uint32_t word) {
    bytes[0] = (unsigned char)(word >> 24);
    bytes[1] = (unsigned char)(word >> 16);
    bytes[2] = (unsigned char)(word >> 8);
    bytes[3] = (unsigned char)word;
}

static uint32_t get_word(const unsigned char *bytes) {
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | bytes[3];
}

void wire_encode(unsigned char bytes[WIRE_HEADER], const wire_header *h) {
    memcpy(bytes, "SBR1", 4);
    put_word(bytes + 4, h->kind);
    put_word(bytes + 8, h->id);
    put_word(bytes + 12, h->width);
    put_word(bytes + 16, h->height);
    put_word(bytes + 20, h->scroll);
    put_word(bytes + 24, h->length);
    put_word(bytes + 28, h->document_height);
}

bool wire_decode(const unsigned char bytes[WIRE_HEADER], wire_header *h) {
    if (memcmp(bytes, "SBR1", 4)) return false;
    *h = (wire_header){
        .kind = get_word(bytes + 4), .id = get_word(bytes + 8),
        .width = get_word(bytes + 12), .height = get_word(bytes + 16),
        .scroll = get_word(bytes + 20), .length = get_word(bytes + 24),
        .document_height = get_word(bytes + 28)
    };
    return true;
}

bool wire_request_valid(const wire_header *h) {
    return h->kind == WIRE_RENDER && h->id && !h->document_height &&
           h->width && h->width <= WIRE_MAX_WIDTH &&
           h->height && h->height <= WIRE_MAX_HEIGHT &&
           h->scroll <= WIRE_MAX_SCROLL && h->length && h->length <= WIRE_MAX_INPUT;
}

bool wire_reply_valid(const wire_header *h, const wire_header *request) {
    if (!wire_request_valid(request) || h->id != request->id ||
        h->width != request->width || h->height != request->height ||
        h->scroll != request->scroll) return false;
    if (h->kind == WIRE_REJECT) return !h->length && !h->document_height;
    /* Request bounds apply before multiplication, including to the echo. */
    return h->kind == WIRE_FRAME && h->document_height <= INT_MAX &&
           h->length == 4u * request->width * request->height;
}

bool wire_pack_pixels(uint32_t *pixels, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        if (pixels[i] > 0xffffffu) return false;
        put_word((unsigned char *)&pixels[i], pixels[i]);
    }
    return true;
}

bool wire_unpack_pixels(uint32_t *pixels, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t word = get_word((const unsigned char *)&pixels[i]);
        if (word > 0xffffffu) return false;
        pixels[i] = word;
    }
    return true;
}
