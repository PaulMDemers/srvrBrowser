#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int x, y, w, h; uint32_t color; const char *href; } item;
typedef struct { int w, h, border, clip; item items[3]; } frame;

/* Expected rectangles are fixed independently of layout commands. */
static void check(sb_view *view, const frame *f, int zoom, int scale, int frame_scale) {
    int width = 110 * zoom, height = 50 * zoom;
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
        int dx = x / scale / frame_scale, dy = y / scale / frame_scale;
        uint32_t expected = 0xffffff;
        const char *href = NULL;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else {
            if (dx < f->w && dy < f->h) {
                expected = dx < f->border || dx >= f->w - f->border ||
                           dy < f->border || dy >= f->h - f->border ? 0x111111 : 0xeeeeee;
            }
            int inside_clip = !f->clip || (dx >= f->border && dx < f->w - f->border &&
                                           dy >= f->border && dy < f->h - f->border);
            if (inside_clip) for (int i = 0; i < 3; ++i) {
                const item *a = &f->items[i];
                if (dx >= a->x && dx < a->x + a->w && dy >= a->y && dy < a->y + a->h) {
                    expected = a->color;
                    href = a->href;
                }
            }
        }
        assert(pixels[(size_t)y * stride + x] == expected);
        if (scale == 1 && x < width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (href) assert(hit && !strcmp(sb_view_link_href(view, hit), href));
            else assert(!hit);
        }
    }
    free(pixels);
}

static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 110));
    return view;
}
static void all_scales_with_zoom2(sb_view *view, const frame *f, const frame *zoom2) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale)
            check(view, zoom == 2 && zoom2 ? zoom2 : f, zoom, scale, zoom == 2 && zoom2 ? 1 : zoom);
}
static void all_scales(sb_view *view, const frame *f) {
    all_scales_with_zoom2(view, f, NULL);
}

static void flex_positioned(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".box{position:relative;display:flex;width:1in;height:1pc;padding:1pt;"
        "border:1Q solid #111111;gap:2.5px;background:#eeeeee}a{display:block}"
        ".first{width:1cm;height:3mm;margin-left:1mm;margin-top:1pt;background:#aa0000}"
        ".second{width:1pc;height:9pt;margin-left:1Q;background:#0000aa}"
        ".absolute{position:absolute;left:0.5pc;top:3pt;width:0.25in;height:0.5pc;"
        "background:#008800}</style><div class=box>"
        "<a class=first href=first></a><a class=second href=second></a>"
        "<a class=absolute href=absolute></a></div>";
    const frame expected = {100,20,1,0, {
        {6,3,38,11,0xaa0000,"first"}, {48,2,16,12,0x0000aa,"second"},
        {9,5,24,8,0x008800,"absolute"}}};
    /* At 200%, the 2.5px gap is exactly 5 physical pixels. At 100% it
     * snaps to 3, so doubling the 100% position would add one pixel. */
    const frame expected_zoom2 = {200,40,2,0, {
        {12,6,76,22,0xaa0000,"first"}, {95,4,32,24,0x0000aa,"second"},
        {18,10,48,16,0x008800,"absolute"}}};
    sb_view *view = page(html);
    all_scales_with_zoom2(view, &expected, &expected_zoom2);
    sb_view_destroy(view);
}

static void grid_positioned(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".box{position:relative;display:grid;width:80px;height:40px;"
        "grid-template-columns:20px 20px;grid-template-rows:20px;gap:5px;"
        "border:2px solid #111111;overflow:hidden;background:#eeeeee}a{display:block}"
        ".first{width:20px;height:20px;background:#aa0000}"
        ".second{width:20px;height:20px;background:#0000aa}"
        ".absolute{position:absolute;right:-5px;bottom:5px;width:20px;height:16px;"
        "background:#008800}</style><div class=box>"
        "<a class=first href=first></a><a class=second href=second></a>"
        "<a class=absolute href=absolute></a></div>";
    const frame expected = {84,44,2,1, {
        {2,2,20,20,0xaa0000,"first"}, {27,2,20,20,0x0000aa,"second"},
        {67,21,20,16,0x008800,"absolute"}}};
    sb_view *view = page(html);
    all_scales(view, &expected);
    sb_view_destroy(view);
}

/* With equal stacking levels, the absolute child paints in source order
 * between the two relative flex items. Its order:100 is ignored. The three
 * overlapping intervals leave red, green, then blue visible. */
static void interleaved_paint(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".box{position:relative;display:flex;width:60px;height:20px;background:#eeeeee}"
        "a{display:block;width:20px;height:16px}"
        ".first{position:relative;left:5px;background:#aa0000}"
        ".absolute{position:absolute;left:10px;top:0;order:100;background:#008800}"
        ".second{position:relative;left:-5px;background:#0000aa}</style>"
        "<div class=box><a class=first href=first></a>"
        "<a class=absolute href=absolute></a><a class=second href=second></a></div>";
    const frame expected = {60,20,0,0, {
        {5,0,20,16,0xaa0000,"first"}, {10,0,20,16,0x008800,"absolute"},
        {15,0,20,16,0x0000aa,"second"}}};
    sb_view *view = page(html);
    all_scales(view, &expected);
    sb_view_destroy(view);
}

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void scripted_reflow(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".box{position:relative;display:flex;width:90px;height:20px;gap:5px;background:#eeeeee}"
        "a,.move{display:block;width:20px;height:16px}"
        ".first{background:#aa0000}.second{background:#0000aa}.move a{background:#008800}"
        ".positioned{position:absolute;left:50px;top:2px}</style>"
        "<div class=box><a class=first href=first></a>"
        "<div id=move class='move positioned'><a href=absolute></a></div>"
        "<a class=second href=second></a></div>";
    const char script[] = "function flow(){let n=document.querySelector('#move');"
        "n.className='move';return n.className==='move';}"
        "function position(){let n=document.querySelector('#move');"
        "n.className='move positioned';return n.className==='move positioned';}";
    const frame positioned = {90,20,0,0, {
        {0,0,20,16,0xaa0000,"first"}, {25,0,20,16,0x0000aa,"second"},
        {50,2,20,16,0x008800,"absolute"}}};
    const frame flow = {90,20,0,0, {
        {0,0,20,16,0xaa0000,"first"}, {50,0,20,16,0x0000aa,"second"},
        {25,0,20,16,0x008800,"absolute"}}};
    sb_view *view = page(html);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, &positioned);
    stage(realm, "flow");
    check(view, &positioned, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, &flow);
    stage(realm, "position");
    check(view, &flow, 1, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, &positioned);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}
int main(void) {
    flex_positioned();
    grid_positioned();
    interleaved_paint();
    scripted_reflow();
    puts("absolute flex and grid item pixels passed");
    return 0;
}
