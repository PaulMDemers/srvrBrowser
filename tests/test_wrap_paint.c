#include "core/internal.h"
#include "reading_sweep.h"
#include <srvr_browser/srvrui.h>
#include <stdlib.h>

/* Explicit breaks supply an independent reference for a four-glyph column.
 * Only the visual result should agree. Soft breaks never enter the text. */
static void compare(sb_view *soft, sb_view *hard, int width, int scale, int scroll) {
    enum { HEIGHT = 100 };
    int stride = width * scale + 7;
    size_t bytes = (size_t)stride * HEIGHT * scale * sizeof(uint32_t);
    uint32_t *a = malloc(bytes), *b = malloc(bytes);
    assert(a && b);
    memset(a, 0xaa, bytes);
    memset(b, 0xaa, bytes);
    struct desk_canvas left, right;
    struct desk_rect area = {0, 0, width, HEIGHT};
    assert(!desk_canvas_init_scaled(&left, a, width, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&right, b, width, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(soft, &left, area, scroll));
    assert(!sb_srvrui_paint(hard, &right, area, scroll));
    assert(!memcmp(a, b, bytes));
    int ink = 0;
    for (int y = 0; y < HEIGHT * scale; ++y)
        for (int x = 0; x < width * scale; ++x)
            if (a[y * stride + x] != 0xffffff) ++ink;
    assert(ink > 0);
    free(a);
    free(b);
}

static void wbr_pixels(void) {
    const char *actual = "<p><a href='#x'>WWWW<wbr>WWWW</a></p>";
    const char *reference[] = {"<p><a href='#x'>WWWW<br>WWWW</a></p>",
                               "<p><a href='#x'>WWWW<span>WWWW</span></a></p>"};
    for (int wide = 0; wide < 2; ++wide) {
        sb_view *a = sb_srvrui_create(NULL), *b = sb_srvrui_create(NULL);
        assert(a && b && !sb_view_load_html(a, actual, strlen(actual)) &&
               !sb_view_load_html(b, reference[wide], strlen(reference[wide])));
        int single = a->measure(a->context, 16, "WWWW").width;
        int width = wide ? 2 * single : single;
        assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
        assert(!strcmp(sb_view_text(a), "WWWWWWWW"));
        assert(sb_view_height(a) == sb_view_height(b));
        compare(a, b, width, 1, 0);
        assert(!sb_view_select(a, 1, 7));
        assert(!sb_view_select(b, 1, wide ? 7 : 8));
        compare(a, b, width, 2, 0);
        sb_view_destroy(a); sb_view_destroy(b);
    }
}

static void white_space_pixels(void) {
    static const struct { const char *page, *reference, *text; } cases[] = {
        {"<p style='white-space:pre-line'><a href='#x'> AA  <span> BB </span>\r\n"
         "  CC \t\n\nDD</a></p>",
         "<p><a href='#x'>AA BB<br>CC<br><br>DD</a></p>", "AA BB\nCC\n\nDD"},
        {"<p><span style='white-space:pre-line'>AB&NewLine;</span><span> CD</span></p>",
         "<p>AB<br>CD</p>", "AB\nCD"},
        {"<p style='white-space:nowrap;overflow-wrap:anywhere'>"
         "<a href='#x'>AA   BB<wbr>CC\nDD<br>EE</a></p>",
         "<p style='white-space:pre'><a href='#x'>AA BBCC DD<br>EE</a></p>", "AA BBCC DD\nEE"},
        {"<p>x <nobr>aa  bb</nobr></p>", "<p>x <span style='white-space:pre'>aa bb</span></p>",
         "x aa bb"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        sb_view *a = sb_srvrui_create(NULL), *b = sb_srvrui_create(NULL);
        assert(a && b && !sb_view_load_html(a, cases[i].page, strlen(cases[i].page)) &&
               !sb_view_load_html(b, cases[i].reference, strlen(cases[i].reference)));
        for (int width = 30; width <= 150; width += 30) {
            assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
            assert(!strcmp(sb_view_text(a), cases[i].text));
            assert(!strcmp(sb_view_text(b), cases[i].text));
            assert(sb_view_height(a) == sb_view_height(b));
            assert(!sb_view_select(a, 0, 0) && !sb_view_select(b, 0, 0));
            compare(a, b, width, 1, 0);
            size_t end = strlen(cases[i].text) - 1;
            assert(!sb_view_select(a, 1, end) && !sb_view_select(b, 1, end));
            compare(a, b, width, 2, 0);
        }
        sb_view_destroy(a);
        sb_view_destroy(b);
    }
}

static void sweep(const char *path) {
    FILE *file = fopen(path, "rb");
    char html[8192], original[8192];
    assert(file);
    size_t size = fread(html, 1, sizeof html, file);
    assert(size && feof(file) && !ferror(file));
    fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, size) && !sb_view_layout(v, 320));
    const char *phrase = "OrchardGate_20261107_061500_Sparrows.wav";
    assert(sb_view_find(v, phrase, 0) && strlen(sb_view_text(v)) < sizeof original);
    strcpy(original, sb_view_text(v));
    sweep_reading_page(v, original, phrase);
    phrase = "CrêteOuest/Novembre/EntréeDuVerger/Moineaux";
    assert(sb_view_find(v, phrase, 0));
    sweep_reading_page(v, original, phrase);
    sb_view_destroy(v);
}

int main(int argc, char **argv) {
    assert(argc == 1 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    if (argc == 3) sweep(argv[1]);
    wbr_pixels();
    white_space_pixels();
    const char *word = "<p style='line-height:2;overflow-wrap:anywhere'>"
                       "<a href='#x'>WWWWWWWWWW</a></p>";
    const char *lines = "<p style='line-height:2'><a href='#x'>WWWW<br>WWWW<br>WW</a></p>";
    sb_view *soft = sb_srvrui_create(NULL), *hard = sb_srvrui_create(NULL);
    assert(soft && hard);
    assert(!sb_view_load_html(soft, word, strlen(word)));
    assert(!sb_view_load_html(hard, lines, strlen(lines)));
    for (int zoom = 100; zoom <= 150; zoom += 25) {
        int size = 16 * zoom / 100;
        int width = hard->measure(hard->context, size, "WWWW").width;
        assert(!sb_view_set_zoom(soft, zoom) && !sb_view_set_zoom(hard, zoom));
        assert(!sb_view_layout(soft, width) && !sb_view_layout(hard, width));
        assert(sb_view_height(soft) == 6 * size && sb_view_height(hard) == 6 * size);
        assert(!strcmp(sb_view_text(soft), "WWWWWWWWWW"));
        assert(!strcmp(sb_view_text(hard), "WWWW\nWWWW\nWW"));
        assert(!sb_view_select(soft, 0, 0) && !sb_view_select(hard, 0, 0));
        compare(soft, hard, width, 1, 0);
        assert(!sb_view_select(soft, 2, 9) && !sb_view_select(hard, 2, 11));
        compare(soft, hard, width, 2, size);
    }
    sb_view_destroy(soft);
    sb_view_destroy(hard);
    puts("Wrapped link pixels match explicit line breaks");
    return 0;
}
