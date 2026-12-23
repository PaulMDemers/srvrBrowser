#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int x, y, w, h; uint32_t color; const char *href; } rect;
typedef struct { const rect *items; size_t count; } frame;

/* Full-frame expected rectangles and link targets are independent of layout. */
static void check(sb_view *view, const frame *expected, int zoom, int scale) {
    int width = 150 * zoom, height = 130 * zoom;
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
        uint32_t color = 0xffffff;
        const char *href = NULL;
        if (x >= width * scale) color = 0xaaaaaaaa;
        else for (size_t i = 0; i < expected->count; ++i) {
            const rect *r = &expected->items[i];
            if (dx >= r->x && dx < r->x + r->w && dy >= r->y && dy < r->y + r->h) {
                color = r->color; href = r->href;
            }
        }
        assert(pixels[(size_t)y * stride + x] == color);
        if (scale == 1 && x < width) {
            size_t hit = sb_view_link_at(view, x, y);
            if (href) assert(hit && !strcmp(sb_view_link_href(view, hit), href));
            else assert(!hit);
        }
    }
    free(pixels);
}
static void all_scales(sb_view *view, const frame *expected) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, expected, zoom, scale);
}
static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 150));
    return view;
}
static void padding_box(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:100px;height:80px;padding:10px;"
        "border:2px solid #111111;background:#eeeeee}"
        ".child{position:absolute;inset:10% 20% 30% 40%;display:block;background:#aa0000}"
        "</style><div class=parent><a class=child href=child></a></div>";
    /* Padding box: 120x100, origin (2,2). Left/right are 48/24;
     * top/bottom are 10/30, leaving a 48x60 child. */
    const rect rects[] = {{0,0,124,104,0x111111,NULL}, {2,2,120,100,0xeeeeee,NULL},
                          {50,12,48,60,0xaa0000,"child"}};
    const frame expected = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html); all_scales(view, &expected); sb_view_destroy(view);
}
static void shorthand(void) {
    static const struct { const char *inset; int x, y, w, h; } cases[] = {
        {"10%", 20,18,20,10}, {"10% 5px", 15,18,20,10},
        {"5px 10% 20%", 20,15,20,10}, {"-5% 10% 20% -5%", 10,10,15,6}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0;background:white}.outer{padding:10px}"
            ".parent{position:relative;width:100px;height:80px;overflow:hidden;background:#eeeeee}"
            ".child{position:absolute;inset:%s;width:20px;height:10px;display:block;"
            "background:#aa0000}</style><div class=outer><div class=parent>"
            "<a class=child href=child></a></div></div>", cases[i].inset);
        assert(n > 0 && (size_t)n < sizeof html);
        const rect rects[] = {{10,10,100,80,0xeeeeee,NULL},
                              {cases[i].x,cases[i].y,cases[i].w,cases[i].h,0xaa0000,"child"}};
        const frame expected = {rects, sizeof rects / sizeof rects[0]};
        sb_view *view = page(html); all_scales(view, &expected); sb_view_destroy(view);
    }
}
static void inheritance(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:100px;height:80px;background:#eeeeee}"
        ".box{position:absolute;top:10%;left:10%;width:50px;height:40px;background:#aa0000}"
        ".child{position:absolute;top:inherit;left:inherit;width:10px;height:10px;"
        "display:block;background:#0000aa}</style><div class=parent>"
        "<div class=box><a class=child href=child></a></div></div>";
    /* Inherited percentages resolve again against the 50x40 child box. */
    const rect rects[] = {{0,0,100,80,0xeeeeee,NULL}, {10,8,50,40,0xaa0000,NULL},
                          {15,12,10,10,0x0000aa,"child"}};
    const frame expected = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html); all_scales(view, &expected); sb_view_destroy(view);
}
static void relative_position(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{width:100px;height:80px;background:#eeeeee}"
        ".child{position:relative;top:10%;left:20%;width:20px;height:10px;"
        "display:block;background:#aa0000}</style><div class=parent>"
        "<a class=child href=child></a></div>";
    const rect rects[] = {{0,0,100,80,0xeeeeee,NULL}, {20,8,20,10,0xaa0000,"child"}};
    const frame expected = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html); all_scales(view, &expected); sb_view_destroy(view);
}
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void scripted_resize(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:100px;height:80px;background:#eeeeee}"
        ".parent.wide{width:120px;height:100px}.child{position:absolute;inset:10% 20%;"
        "display:block;background:#aa0000}.after{width:20px;height:10px;background:#0000aa}"
        "</style><div id=parent class=parent><a class=child href=child></a></div>"
        "<div class=after></div>";
    const char script[] = "function widen(){let n=document.querySelector('#parent');"
        "n.className='parent wide';return n.className==='parent wide';}"
        "function restore(){let n=document.querySelector('#parent');n.className='parent';"
        "return n.className==='parent';}";
    const rect old_rects[] = {{0,0,100,80,0xeeeeee,NULL}, {20,8,60,64,0xaa0000,"child"},
                              {0,80,20,10,0x0000aa,NULL}};
    const rect new_rects[] = {{0,0,120,100,0xeeeeee,NULL}, {24,10,72,80,0xaa0000,"child"},
                              {0,100,20,10,0x0000aa,NULL}};
    const frame old = {old_rects, sizeof old_rects / sizeof old_rects[0]};
    const frame wide = {new_rects, sizeof new_rects / sizeof new_rects[0]};
    sb_view *view = page(html);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, &old);
    stage(realm, "widen"); check(view, &old, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, &wide);
    stage(realm, "restore"); check(view, &wide, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, &old);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    padding_box(); shorthand(); inheritance(); relative_position(); scripted_resize();
    puts("percentage inset pixels and hits passed");
    return 0;
}
