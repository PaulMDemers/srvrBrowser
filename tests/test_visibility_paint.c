#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char html[] =
    "<style>body{margin:0;background:white}"
    ".panel{display:flex;width:80px;height:20px;background:#eeeeee}"
    ".panel.off{visibility:hidden}.keep{visibility:visible}"
    "a{display:block;width:20px;height:16px}"
    ".one{background:#aa0000}.two{background:#0000aa}.three{background:#008800}"
    ".after{width:80px;height:10px;background:#ff8800}"
    "</style><div id=panel class=panel><a class=one href=one></a>"
    "<a class='two keep' href=two></a><a class=three href=three></a></div>"
    "<div class=after></div>";
static const char script[] =
    "function hide(){let node=document.querySelector('#panel');"
    "node.className='panel off';return node.className==='panel off';}"
    "function show(){let node=document.querySelector('.panel');"
    "node.className='panel';return node.className==='panel';}";

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

/* The hidden panel still reserves 20px before the orange following block.
 * Its second link overrides visibility and remains painted and interactive. */
static void check(sb_view *view, int hidden, int zoom, int scale) {
    int width = 90 * zoom, height = 35 * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale / zoom, dy = y / scale / zoom;
        uint32_t expected = 0xffffff;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else if (dx < 80 && dy < 20) {
            expected = hidden ? 0xffffff : 0xeeeeee;
            if (dy < 16 && dx < 20 && !hidden) expected = 0xaa0000;
            else if (dy < 16 && dx >= 20 && dx < 40) expected = 0x0000aa;
            else if (dy < 16 && dx >= 40 && dx < 60 && !hidden) expected = 0x008800;
        } else if (dx < 80 && dy >= 20 && dy < 30) expected = 0xff8800;
        assert(pixels[(size_t)y * stride + x] == expected);
    }
    const int x[] = {5, 25, 45};
    const char *href[] = {"one", "two", "three"};
    for (int i = 0; i < 3; ++i) {
        size_t hit = sb_view_link_at(view, x[i] * zoom, 5 * zoom);
        if (hidden && i != 1) assert(!hit);
        else assert(hit && !strcmp(sb_view_link_href(view, hit), href[i]));
    }
    assert(!sb_view_link_at(view, 65 * zoom, 5 * zoom));
    assert(!sb_view_link_at(view, 5 * zoom, 25 * zoom));
    free(pixels);
}

/* A hidden positioned overlay must not block the link beneath it. Its
 * explicitly visible child extends past the 40px padding box, whose overflow
 * clip trims the child at x=42 (after the 2px hidden border). */
static void clipped_overlay(void) {
    const char page[] =
        "<style>body{margin:0;background:white}"
        ".stage{position:relative;width:80px;height:30px}"
        ".under{display:block;width:80px;height:30px;background:#aa0000}"
        ".overlay{position:absolute;left:0;top:0;width:40px;height:20px;"
        "border:2px solid #00ff00;background:#00ff00;overflow:hidden;visibility:hidden}"
        ".escape{position:absolute;left:30px;top:0;width:20px;height:16px;"
        "display:block;visibility:visible;background:#0000aa}"
        "</style><div class=stage><a class=under href=under></a>"
        "<div class=overlay><a class=escape href=above></a></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, page, strlen(page)) && !sb_view_layout(view, 90));
    for (int zoom = 1; zoom <= 2; ++zoom) for (int scale = 1; scale <= 2; ++scale) {
        int width = 90 * zoom, height = 34 * zoom;
        assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
        int stride = width * scale + 3;
        size_t count = (size_t)stride * height * scale;
        uint32_t *pixels = malloc(count * sizeof(*pixels));
        assert(pixels);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
        for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
            int dx = x / scale / zoom, dy = y / scale / zoom;
            uint32_t expected = 0xffffff;
            if (x >= width * scale) expected = 0xaaaaaaaa;
            else if (dx < 80 && dy < 30) {
                expected = 0xaa0000;
                if (dx >= 32 && dx < 42 && dy >= 2 && dy < 18) expected = 0x0000aa;
            }
            assert(pixels[(size_t)y * stride + x] == expected);
        }
        const int x[] = {1, 31, 32, 41, 42, 43, 60};
        for (size_t i = 0; i < sizeof x / sizeof x[0]; ++i) {
            size_t hit = sb_view_link_at(view, x[i] * zoom, 5 * zoom);
            const char *href = x[i] >= 32 && x[i] < 42 ? "above" : "under";
            assert(hit && !strcmp(sb_view_link_href(view, hit), href));
        }
        size_t above = sb_view_link_at(view, 35 * zoom, 5 * zoom);
        size_t below = sb_view_link_at(view, 35 * zoom, 18 * zoom);
        assert(above && below && !strcmp(sb_view_link_href(view, above), "above") &&
               !strcmp(sb_view_link_href(view, below), "under"));
        free(pixels);
    }
    sb_view_destroy(view);
}

/* A propagated background paints the canvas even when its source element is
 * hidden; the second page also paints a visible body over the html canvas. */
static void propagated_canvas(void) {
    const char *pages[] = {
        "<style>body{margin:0;height:10px;background:red;visibility:hidden}</style><body></body>",
        "<style>html{background:green;visibility:hidden}"
        "body{margin:0;height:10px;background:red;visibility:visible}</style><body></body>"
    };
    const uint32_t corners[] = {0xff0000, 0x008000};
    for (size_t i = 0; i < sizeof pages / sizeof pages[0]; ++i) {
        enum { width = 64, height = 40, stride = 67 };
        uint32_t pixels[stride * height];
        for (size_t j = 0; j < sizeof pixels / sizeof pixels[0]; ++j) pixels[j] = 0xaaaaaaaa;
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, pages[i], strlen(pages[i])) &&
               !sb_view_layout(view, width));
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, 1));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
        assert(pixels[30 * stride + 60] == corners[i]);
        assert(pixels[5 * stride + 5] == 0xff0000);
        assert(pixels[5 * stride + width] == 0xaaaaaaaa);
        sb_view_destroy(view);
    }
}

int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 90));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (int scale = 1; scale <= 2; ++scale) check(view, 0, 1, scale);
    size_t first = sb_view_link_at(view, 5, 5), second = sb_view_link_at(view, 25, 5);
    assert(sb_view_focus_next(view, 0) == first);
    stage(realm, "hide");
    check(view, 0, 1, 1); /* Staged styles are invisible to the committed frame. */
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, 1, zoom, scale);
    assert(!sb_view_focused_link(view));
    assert(sb_view_focus_next(view, 0) == second && sb_view_focus_next(view, 0) == second);
    stage(realm, "show");
    check(view, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, 0, zoom, scale);
    assert(sb_view_link_at(view, 10, 10) == first && sb_view_link_at(view, 50, 10) == second);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    clipped_overlay();
    propagated_canvas();
    puts("visibility scripted paint and interaction passed");
    return 0;
}
