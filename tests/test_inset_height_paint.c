#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int x, y, w, h; uint32_t color; const char *href; } rectangle;
typedef struct { const rectangle *rects; size_t count; } expected_frame;

/* Later rectangles paint over earlier ones. Coordinates are CSS pixels;
 * explicit rectangles encode the overflow-clipped area independently. */
static void check(sb_view *view, const expected_frame *frame, int zoom, int scale) {
    int width = 140 * zoom, height = 130 * zoom;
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
        const char *href = NULL;
        if (x >= width * scale) expected = 0xaaaaaaaa;
        else for (size_t i = 0; i < frame->count; ++i) {
            const rectangle *r = &frame->rects[i];
            if (dx >= r->x && dx < r->x + r->w && dy >= r->y && dy < r->y + r->h) {
                expected = r->color;
                href = r->href;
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
static void all_scales(sb_view *view, const expected_frame *frame) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, frame, zoom, scale);
}
static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 140));
    return view;
}

static void nested_flex(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:100px;height:100px;padding:10px;background:#eeeeee}"
        ".box{position:absolute;top:10px;bottom:20px;left:10px;width:40px;"
        "margin:3px 0 7px;padding:4px;border:2px solid #111111;background:#aa0000;"
        "overflow:hidden;display:flex;flex-direction:column;justify-content:space-between}"
        "a{display:block;width:20px;height:10px}.first{background:#0000aa}"
        ".last{position:relative;top:10px;background:#008800}</style>"
        "<div class=parent><div class=box><a class=first href=first></a>"
        "<a class=last href=last></a></div></div>";
    /* 120px padding-box height - insets 30 - margins 10 - edges 12 = 68px.
     * The second link is shifted down and clipped at the padding-box edge. */
    const rectangle rects[] = {
        {0,0,120,120,0xeeeeee,NULL}, {10,13,52,80,0x111111,NULL},
        {12,15,48,76,0xaa0000,NULL}, {16,19,20,10,0x0000aa,"first"},
        {16,87,20,4,0x008800,"last"}
    };
    const expected_frame frame = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html);
    all_scales(view, &frame);
    sb_view_destroy(view);
}

static void later_in_flow_sibling(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:80px;background:#eeeeee}"
        ".fill{position:absolute;top:5px;bottom:15px;left:10px;width:20px;"
        "display:block;background:#aa0000}.sibling{height:60px}</style>"
        "<div class=parent><a class=fill href=fill></a><div class=sibling></div></div>";
    const rectangle rects[] = {{0,0,80,60,0xeeeeee,NULL}, {10,5,20,40,0xaa0000,"fill"}};
    const expected_frame frame = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html);
    all_scales(view, &frame);
    sb_view_destroy(view);
}

/* Deferring the first and last stretched boxes must preserve their original
 * equal-z painting and hit order around the fixed-height positioned sibling. */
static void interleaved_positioned(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:80px;background:#eeeeee}"
        "a{position:absolute;display:block;width:20px}"
        ".first{left:5px;top:5px;bottom:15px;background:#aa0000}"
        ".middle{left:15px;top:10px;height:25px;background:#0000aa}"
        ".last{left:20px;top:15px;bottom:5px;background:#008800}"
        ".sibling{height:60px}</style><div class=parent>"
        "<a class=first href=first></a><a class=middle href=middle></a>"
        "<a class=last href=last></a><div class=sibling></div></div>";
    const rectangle rects[] = {
        {0,0,80,60,0xeeeeee,NULL}, {5,5,20,40,0xaa0000,"first"},
        {15,10,20,25,0x0000aa,"middle"}, {20,15,20,40,0x008800,"last"}
    };
    const expected_frame frame = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html);
    all_scales(view, &frame);
    sb_view_destroy(view);
}

static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void scripted_height(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:80px;height:100px;background:#eeeeee}"
        ".parent.short{height:60px}.fill{position:absolute;top:10px;bottom:10px;left:10px;"
        "width:20px;display:block;background:#aa0000}.after{width:80px;height:10px;"
        "background:#0000aa}</style><div id=parent class=parent>"
        "<a class=fill href=fill></a></div><div class=after></div>";
    const char script[] =
        "function shorten(){let n=document.querySelector('#parent');n.className='parent short';"
        "return n.className==='parent short';}"
        "function restore(){let n=document.querySelector('#parent');n.className='parent';"
        "return n.className==='parent';}";
    const rectangle tall_rects[] = {{0,0,80,100,0xeeeeee,NULL}, {10,10,20,80,0xaa0000,"fill"},
                                    {0,100,80,10,0x0000aa,NULL}};
    const rectangle short_rects[] = {{0,0,80,60,0xeeeeee,NULL}, {10,10,20,40,0xaa0000,"fill"},
                                     {0,60,80,10,0x0000aa,NULL}};
    const expected_frame tall = {tall_rects, sizeof tall_rects / sizeof tall_rects[0]};
    const expected_frame short_frame = {short_rects, sizeof short_rects / sizeof short_rects[0]};
    sb_view *view = page(html);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, &tall);
    stage(realm, "shorten");
    check(view, &tall, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, &short_frame);
    stage(realm, "restore");
    check(view, &short_frame, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, &tall);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}
int main(void) {
    nested_flex();
    later_in_flow_sibling();
    interleaved_positioned();
    scripted_height();
    puts("opposing vertical insets paint passed");
    return 0;
}
