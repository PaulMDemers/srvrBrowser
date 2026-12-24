#include "renderer_css_work.h"
#include "renderer_paint_work.h"
#include "process.h"
#include "wire.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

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
static void compare_frame(const render_frame *frame, const char *html, size_t length) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, (int)frame->width));
    assert(frame->document_height == (uint32_t)sb_view_height(view));
    size_t count = (size_t)frame->width * frame->height;
    uint32_t *pixels = calloc(count, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, (int)frame->width, (int)frame->height, (int)frame->width));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, (int)frame->width, (int)frame->height},
                            (int)frame->scroll));
    assert(!memcmp(frame->pixels, pixels, count * sizeof *pixels));
    free(pixels);
    sb_view_destroy(view);
}
static int descriptors(void) {
    int count = 0;
    for (int fd = 0; fd < 1024; ++fd) {
        errno = 0;
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF) ++count;
    }
    return count;
}
static void unchanged(const render_frame *frame, const render_frame *before, const uint32_t *pixels) {
    assert(frame->id == before->id && frame->width == before->width && frame->height == before->height &&
           frame->scroll == before->scroll && frame->document_height == before->document_height &&
           frame->pixels == before->pixels &&
           !memcmp(frame->pixels, pixels, (size_t)frame->width * frame->height * sizeof *pixels));
}
int main(int argc, char **argv) {
    assert(argc == 4 && argv[1][0] == '/' && argv[2][0] == '/');
    size_t length;
    char *html = read_file(argv[3], &length);
    render_frame frame = {0};
    int baseline = descriptors();
    assert(render_run(argv[1], html, length, 1, 800, 600, 0, 10000, &frame) == RENDER_OK);
    assert(frame.id == 1 && frame.width == 800 && frame.height == 600 && frame.scroll == 0);
    compare_frame(&frame, html, length);
    assert(render_run(argv[1], html, length, 2, 320, 240, 150, 10000, &frame) == RENDER_OK);
    assert(frame.id == 2 && frame.width == 320 && frame.height == 240 && frame.scroll == 150);
    compare_frame(&frame, html, length);
    render_frame before = frame;
    size_t count = (size_t)frame.width * frame.height;
    uint32_t *snapshot = malloc(count * sizeof *snapshot);
    assert(snapshot);
    memcpy(snapshot, frame.pixels, count * sizeof *snapshot);
    assert(render_run(argv[1], NULL, 1, 3, 320, 240, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, 0, 3, 320, 240, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, WIRE_MAX_INPUT + 1, 3, 320, 240, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 3, 320, 240, 0, 1000, NULL) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 0, 320, 240, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 3, 0, 240, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 3, WIRE_MAX_WIDTH + 1, 240, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 3, 320, WIRE_MAX_HEIGHT + 1, 0, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 3, 320, 240, WIRE_MAX_SCROLL + 1, 1000, &frame) == RENDER_INVALID);
    assert(render_run(argv[1], html, length, 3, 320, 240, 0, 0, &frame) == RENDER_INVALID);
    assert(render_run("relative", html, length, 3, 320, 240, 0, 1000, &frame) == RENDER_INVALID);
    unchanged(&frame, &before, snapshot);
    errno = 0;
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    assert(render_run("/", html, length, 3, 320, 240, 0, 1000, &frame) == RENDER_FAILED);
    unchanged(&frame, &before, snapshot);
    assert(descriptors() == baseline);
    /* Darwin may briefly report a child while a failed spawn is reaped. */
    errno = 0;
    pid_t state = waitpid(-1, NULL, WNOHANG);
    for (int i = 0; state == 0 && i < 50; ++i) {
        int slept;
        do slept = poll(NULL, 0, 1); while (slept < 0 && errno == EINTR);
        assert(slept == 0);
        errno = 0;
        state = waitpid(-1, NULL, WNOHANG);
    }
    assert(state == -1 && errno == ECHILD);
    const char *bad[] = {"exit", "stale", "oversize", "truncated-header", "truncated-body", "trailing", "nonzero", "bad-pixel"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        assert(render_run(argv[2], bad[i], strlen(bad[i]), 10 + (uint32_t)i, 320, 240, 0, 10000, &frame) == RENDER_FAILED);
        unchanged(&frame, &before, snapshot);
    }
    assert(render_run(argv[2], "reject", 6, 30, 320, 240, 0, 10000, &frame) == RENDER_REJECTED);
    unchanged(&frame, &before, snapshot);
    assert(render_run(argv[2], "timeout", 7, 31, 320, 240, 0, 500, &frame) == RENDER_TIMEOUT);
    unchanged(&frame, &before, snapshot);
    assert(render_run(argv[2], "close-hang", 10, 32, 320, 240, 0, 500, &frame) == RENDER_TIMEOUT);
    unchanged(&frame, &before, snapshot);
    char deep[1200];
    size_t used = 0;
    for (int i = 0; i < 160; ++i) { memcpy(deep + used, "<div>", 5); used += 5; }
    assert(render_run(argv[1], deep, used, 33, 320, 240, 0, 10000, &frame) == RENDER_REJECTED);
    unchanged(&frame, &before, snapshot);
    size_t css_length = 0;
    unsigned char *css_page = renderer_css_page(&css_length);
    assert(css_page && css_length);
    assert(render_run(argv[1], css_page, css_length, 34, 320, 240, 0, 10000, &frame) ==
           RENDER_REJECTED);
    unchanged(&frame, &before, snapshot);
    free(css_page);
    size_t paint_length = 0;
    unsigned char *paint_page = renderer_paint_page(&paint_length);
    assert(paint_page && paint_length);
    assert(render_run(argv[1], paint_page, paint_length, 35, 320, 240, 0, 10000, &frame) ==
           RENDER_REJECTED);
    unchanged(&frame, &before, snapshot);
    free(paint_page);
    free(snapshot);
    for (uint32_t i = 0; i < 6; ++i) {
        assert(render_run(argv[1], html, length, 40 + i, 320, 240, 150, 10000, &frame) == RENDER_OK);
        compare_frame(&frame, html, length);
    }
    assert(render_run(argv[1], html, length, 55, WIRE_MAX_WIDTH, WIRE_MAX_HEIGHT, 0, 10000, &frame) == RENDER_OK);
    compare_frame(&frame, html, length);
    int file = open("/dev/null", O_RDONLY);
    assert(file >= 0);
    int sentinel = fcntl(file, F_DUPFD, 100);
    assert(sentinel >= 100);
    close(file);
    char probe[32];
    int probe_length = snprintf(probe, sizeof probe, "fd:%d", sentinel);
    assert(probe_length > 0 && (size_t)probe_length < sizeof probe);
    assert(render_run(argv[2], probe, (size_t)probe_length, 56, 32, 32, 0, 10000, &frame) == RENDER_OK);
    assert(fcntl(sentinel, F_GETFD) != -1);
    close(sentinel);
    render_frame_dispose(&frame);
    free(html);
    assert(descriptors() == baseline);
    errno = 0;
    assert(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
    puts("renderer process tests passed");
    return 0;
}
