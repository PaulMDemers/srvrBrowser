#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Host adapter for this single pinned XHTML fixture. Keep the normal XML
 * loader script-free. Layout supplies the initial style flush and the test
 * host issues the same assignment as the fixture's load handler. */
#define ASSIGNMENT "document.getElementById(\"test\").className = \"foo\";"
enum { WIDTH = 400, HEIGHT = 360 };

static sb_view *load(const char *directory, int reference) {
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/dynamic-sibling-combinator-001%s.xht",
                     directory, reference ? "-ref" : "");
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t length = fread(html, 1, sizeof html - 1, file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    html[length] = 0;
    sb_view *view = sb_srvrui_create(NULL);
    assert(view);
    if (!reference) {
        char *start = strstr(html, "<script ");
        char *end = strstr(html, "</script>");
        char *assignment = strstr(html, ASSIGNMENT);
        assert(start && end && assignment && start < assignment && assignment < end);
        assert(sb_view_load_xhtml(view, html, length) == -1);
        end += strlen("</script>");
        memset(start, ' ', (size_t)(end - start));
    }
    assert(!sb_view_load_xhtml(view, html, length) && !sb_view_layout(view, WIDTH));
    assert(sb_view_height(view) > 0 && sb_view_height(view) <= HEIGHT);
    return view;
}

static void paint(sb_view *view, int scale, uint32_t *pixels, uint32_t color) {
    struct desk_canvas canvas;
    int stride = WIDTH * scale;
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, WIDTH, HEIGHT}, 0));
    /* Verify each line contains ink of the expected color. Empty or clipped
     * frames and a color change affecting only the first sibling must fail. */
    int h = sb_view_height(view) * scale;
    for (int line = 0; line < 10; ++line) {
        int ink = 0;
        for (int y = h * line / 10; y < h * (line + 1) / 10; ++y)
            for (int x = 0; x < stride; ++x)
                if (pixels[(size_t)y * stride + x] == color) ++ink;
        assert(ink > 10);
    }
}

static void compare(const char *directory, int scale) {
    sb_view *page = load(directory, 0), *reference = load(directory, 1);
    assert(sb_view_height(page) == sb_view_height(reference));
    size_t bytes = (size_t)WIDTH * HEIGHT * scale * scale * sizeof(uint32_t);
    uint32_t *before = malloc(bytes), *after = malloc(bytes), *expected = malloc(bytes);
    assert(before && after && expected);
    paint(page, scale, before, 0xff0000);
    paint(reference, scale, expected, 0x008000);
    assert(memcmp(before, expected, bytes));

    const char script[] = "function update(){" ASSIGNMENT "}";
    sb_script_result result = {0};
    sb_script_realm *realm = NULL;
    assert(sb_script_dom_create(page, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(page, scale, after, 0xff0000);
    assert(!memcmp(before, after, bytes));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    paint(page, scale, after, 0x008000);
    assert(!memcmp(after, expected, bytes));
    free(before);
    free(after);
    free(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(reference);
    sb_view_destroy(page);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    compare(argv[1], 1);
    compare(argv[1], 2);
    puts("WPT dynamic-sibling-combinator-001 host adapter passed");
    return 0;
}
