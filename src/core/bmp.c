#include "core/internal.h"

#include <limits.h>
#include <stdint.h>

static uint16_t u16(const unsigned char *p) {
    return (uint16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8);
}
static uint32_t u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static int64_t signed32(uint32_t n) {
    return n <= INT32_MAX ? (int64_t)n : (int64_t)n - INT64_C(4294967296);
}
int sb_decode_bmp(sb_document *doc, sb_node *node, const unsigned char *data, size_t length) {
    uint32_t offset, dib, file_size;
    int64_t width, signed_height, height;
    size_t row, total, count, y, x;
    uint32_t *pixels;
    if (!doc || !node || !data || length < 54 || data[0] != 'B' || data[1] != 'M') return -1;
    file_size = u32(data + 2); offset = u32(data + 10); dib = u32(data + 14);
    if (dib < 40 || (uint64_t)14 + dib > length || offset < (uint64_t)14 + dib ||
        offset > length || file_size < offset || file_size > length) return -1;
    width = signed32(u32(data + 18)); signed_height = signed32(u32(data + 22));
    if (width <= 0 || width > INT_MAX || signed_height == 0 || signed_height == INT32_MIN ||
        u16(data + 26) != 1 || u16(data + 28) != 24 || u32(data + 30) != 0) return -1;
    height = signed_height < 0 ? -signed_height : signed_height;
    if (height > INT_MAX || (uint64_t)width > (SIZE_MAX - 3) / 3) return -1;
    row = ((size_t)width * 3 + 3) & ~(size_t)3;
    if ((uint64_t)height > SIZE_MAX / row) return -1;
    total = row * (size_t)height;
    if (total > length - offset || total > file_size - offset ||
        (uint64_t)width * (uint64_t)height > SIZE_MAX / sizeof(uint32_t)) return -1;
    count = (size_t)width * (size_t)height;
    pixels = sb_alloc(&doc->arena, count * sizeof(*pixels));
    if (!pixels) return -1;
    for (y = 0; y < (size_t)height; ++y) {
        size_t source_y = signed_height < 0 ? y : (size_t)height - 1 - y;
        const unsigned char *p = data + offset + source_y * row;
        for (x = 0; x < (size_t)width; ++x)
            pixels[y * (size_t)width + x] = (uint32_t)p[x * 3 + 2] << 16 |
                (uint32_t)p[x * 3 + 1] << 8 | p[x * 3];
    }
    node->pixels = pixels; node->image_width = (int)width; node->image_height = (int)height;
    return 0;
}
