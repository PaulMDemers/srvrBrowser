/* A standalone, offscreen local host. Optionally save its two views as PPM. */
#include <srvr_browser/srvrui.h>
#include <srvr_browser/version.h>
#ifdef EMBED_CORETEXT
#include <srvr_browser/coretext.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "embed: %s (line %d)\n", #condition, __LINE__); \
        goto cleanup; \
    } \
} while (0)

static const char article[] =
    "<title>Field notes</title><style>body{background-color:#e7f1e8;"
    "color:#173b33;padding:8px}</style><h1>Field notes</h1>"
    "<p>Look for the first clear night.</p>"
    "<p><a href='#details'>Read details</a></p>"
    "<p><a href='https://example.invalid/'>Open outside page</a></p>"
    "<p id='details'>Bring a notebook.</p>";
static const char journal[] =
    "<title>Journal</title><style>body{background-color:#f4ebe1;"
    "color:#51372f;padding:8px}</style><h1>Journal</h1>"
    "<p>Record the weather and the time.</p>";

static sb_view *create_view(void) {
#ifdef EMBED_CORETEXT
    return sb_srvrui_create_coretext(NULL);
#else
    return sb_srvrui_create(NULL);
#endif
}
/* The host grants same-document fragments and rejects all other requests. */
static int navigate(sb_view *view, size_t link, int *scroll) {
    if (sb_view_activate(view, link) != SB_FOLLOW_LINK) return -1;
    const char *href = sb_view_link_href(view, link);
    if (!href) return -1;
    if (href[0] != '#') return 0;
    int destination = sb_view_fragment_y(view, href);
    if (destination < 0) return 0;
    *scroll = destination;
    return 1;
}
static int save_ppm(const char *path, const uint32_t *pixels, int width, int height) {
    FILE *file = fopen(path, "wb");
    if (!file) return -1;
    int failed = fprintf(file, "P6\n%d %d\n255\n", width, height) < 0;
    for (int i = 0; !failed && i < width * height; ++i) {
        unsigned char rgb[] = {(unsigned char)(pixels[i] >> 16),
                               (unsigned char)(pixels[i] >> 8), (unsigned char)pixels[i]};
        if (fwrite(rgb, 1, sizeof rgb, file) != sizeof rgb) failed = 1;
    }
    if (fclose(file)) failed = 1;
    return failed ? -1 : 0;
}
static int color_count(const uint32_t *pixels, int width, struct desk_rect frame, uint32_t color) {
    int count = 0;
    for (int y = frame.y; y < frame.y + frame.h; ++y)
        for (int x = frame.x; x < frame.x + frame.w; ++x)
            if (pixels[y * width + x] == color) ++count;
    return count;
}
int main(int argc, char **argv) {
    enum { WIDTH = 600, HEIGHT = 240 };
    struct desk_rect left = {10, 10, 280, 220}, right = {310, 10, 280, 220};
    sb_view *first = NULL, *second = NULL;
    uint32_t *pixels = NULL;
    struct desk_canvas canvas;
    int status = 1;
    CHECK(argc <= 2);
    pixels = malloc((size_t)WIDTH * HEIGHT * sizeof(*pixels));
    CHECK(pixels);
    first = create_view();
    second = create_view();
    CHECK(first && second);
    CHECK(!sb_view_load_html(first, article, strlen(article)) && !sb_view_layout(first, left.w));
    CHECK(!sb_view_load_html(second, journal, strlen(journal)) && !sb_view_layout(second, right.w));
    CHECK(strstr(sb_view_text(first), "first clear night"));
    CHECK(strstr(sb_view_text(second), "weather and the time"));

    int scroll = 0;
    size_t link = sb_view_focus_next(first, 0);
    CHECK(link && sb_view_link_href(first, link) && !strcmp(sb_view_link_href(first, link), "#details"));
    CHECK(navigate(first, link, &scroll) == 1 && scroll == sb_view_fragment_y(first, "#details"));
    int fragment_scroll = scroll;
    link = sb_view_focus_next(first, 0);
    CHECK(link && sb_view_link_href(first, link) &&
          !strcmp(sb_view_link_href(first, link), "https://example.invalid/"));
    CHECK(navigate(first, link, &scroll) == 0 && scroll == fragment_scroll);
    CHECK(!strcmp(sb_view_title(first), "Field notes") &&
          strstr(sb_view_text(first), "first clear night") &&
          strstr(sb_view_text(second), "weather and the time"));
    CHECK(!sb_view_focus(first, 0));

    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT; ++i) pixels[i] = 0xd5dadd;
    CHECK(!desk_canvas_init(&canvas, pixels, WIDTH, HEIGHT, WIDTH));
    CHECK(!sb_srvrui_paint(first, &canvas, left, 0));
    CHECK(!sb_srvrui_paint(second, &canvas, right, 0));
    CHECK(pixels[0] == 0xd5dadd);
    CHECK(color_count(pixels, WIDTH, left, 0xe7f1e8) > 100);
    CHECK(color_count(pixels, WIDTH, right, 0xf4ebe1) > 100);
    CHECK(color_count(pixels, WIDTH, left, 0x173b33) > 0);
    CHECK(color_count(pixels, WIDTH, right, 0x51372f) > 0);
    if (argc == 2) CHECK(!save_ppm(argv[1], pixels, WIDTH, HEIGHT));

    sb_view_destroy(first);
    first = NULL;
    right.w = 220;
    CHECK(!sb_view_layout(second, right.w) && !sb_srvrui_paint(second, &canvas, right, 0));
    CHECK(strstr(sb_view_text(second), "weather and the time"));
    sb_view_destroy(second);
    second = NULL;
    first = create_view();
    CHECK(first && !sb_view_load_html(first, article, strlen(article)) && !sb_view_layout(first, left.w));
    CHECK(!sb_srvrui_paint(first, &canvas, left, 0) && strstr(sb_view_text(first), "Field notes"));
    printf("SrvrBrowser %s: independent views rendered, fragment allowed, external navigation denied, lifecycle passed.\n",
           SB_VERSION_STRING);
    status = 0;
cleanup:
    sb_view_destroy(first);
    sb_view_destroy(second);
    free(pixels);
    return status;
}
