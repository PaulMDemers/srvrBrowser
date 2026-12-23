#define _DARWIN_C_SOURCE
#include "input.h"
#ifdef SB_RENDER_XPC
#include "xpc/run.h"
#define PROGRAM "SrvrRender"
#else
#define PROGRAM "srvr-render"
#endif
#include "process.h"
#include "wire.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int number(const char *s, uint32_t limit, uint32_t *out) {
    if (!*s) return -1;
    uint32_t n = 0;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return -1;
        unsigned digit = (unsigned)(*s - '0');
        if (n > (limit - digit) / 10u) return -1;
        n = n * 10u + digit;
    }
    *out = n;
    return 0;
}

static int write_ppm(const render_frame *frame) {
    if (printf("P6\n%u %u\n255\n", frame->width, frame->height) < 0) return -1;
    for (uint32_t y = 0; y < frame->height; ++y) {
        unsigned char rgb[WIRE_MAX_WIDTH * 3];
        for (uint32_t x = 0; x < frame->width; ++x) {
            uint32_t color = frame->pixels[y * frame->width + x];
            rgb[3 * x] = (unsigned char)(color >> 16);
            rgb[3 * x + 1] = (unsigned char)(color >> 8);
            rgb[3 * x + 2] = (unsigned char)color;
        }
        if (fwrite(rgb, 3, frame->width, stdout) != frame->width) return -1;
    }
    return fflush(stdout);
}

int main(int argc, char **argv) {
    uint32_t width = 800, height = 600, scroll = 0;
    if ((argc != 2 && argc != 4 && argc != 5) || isatty(STDOUT_FILENO) ||
        (argc >= 4 && (number(argv[2], WIRE_MAX_WIDTH, &width) || !width ||
                       number(argv[3], WIRE_MAX_HEIGHT, &height) || !height)) ||
        (argc == 5 && number(argv[4], WIRE_MAX_SCROLL, &scroll))) {
        fprintf(stderr, "Usage: " PROGRAM " file.html [width height [scroll]] > page.ppm\n");
        return 2;
    }
    size_t length = 0;
    unsigned char *html = render_load_file(argv[1], &length);
    if (!html) {
        fprintf(stderr, "Expected a readable local HTML file of 1 to %d bytes\n", WIRE_MAX_INPUT);
        return 1;
    }
    render_frame frame = {0};
#ifdef SB_RENDER_XPC
    int result = render_xpc_run(html, length, 1, width, height, scroll, 10000, &frame);
#else
    char *helper = render_helper_path();
    int result = helper ? render_run(helper, html, length, 1, width, height, scroll,
                                     10000, &frame) : RENDER_FAILED;
    free(helper);
#endif
    free(html);
    if (result != RENDER_OK) {
        fprintf(stderr, "%s\n", result == RENDER_REJECTED ? "Renderer rejected the page" :
                result == RENDER_BUSY ? "Renderer busy, try again" :
                result == RENDER_TIMEOUT ? "Renderer timed out" : "Renderer unavailable or failed");
        return 1;
    }
    int failed = write_ppm(&frame);
    render_frame_dispose(&frame);
    if (failed) fprintf(stderr, "Could not write PPM image\n");
    return failed ? 1 : 0;
}
