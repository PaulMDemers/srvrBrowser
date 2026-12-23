#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int x, y, w, h; uint32_t color; const char *href; } rect;
typedef struct { const rect *items; size_t count; } frame;
static void check(sb_view *view, const frame *expected, int zoom, int scale) {
    int width = 140 * zoom, height = 130 * zoom;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    int stride = width * scale + 3;
    size_t count = (size_t)stride * height * scale;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    assert(pixels);
    for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, scale));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    for (int y = 0; y < height * scale; ++y) for (int x = 0; x < stride; ++x) {
        int dx = x / scale / zoom, dy = y / scale / zoom;
        uint32_t color = 0xffffff; const char *href = NULL;
        if (x >= width * scale) color = 0xaaaaaaaa;
        else for (size_t i = 0; i < expected->count; ++i) {
            const rect *r = &expected->items[i];
            if (dx >= r->x && dx < r->x+r->w && dy >= r->y && dy < r->y+r->h) {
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
static void all_scales(sb_view *view, const frame *f) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, f, zoom, scale);
}
static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 140));
    return view;
}
static void auto_height_absolute(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:100px;padding:10px;overflow:visible;background:#eeeeee}"
        ".abs{position:absolute;left:10px;top:0;width:20px;height:50%;display:block;"
        "background:#aa0000}.sibling{height:60px}</style><div class=parent>"
        "<a class=abs href=child></a><div class=sibling></div></div>";
    /* Later sibling establishes 60px content + 20px padding. */
    const rect rects[] = {{0,0,120,80,0xeeeeee,NULL}, {10,0,20,40,0xaa0000,"child"}};
    const frame expected = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html); all_scales(view, &expected); sb_view_destroy(view);
}
static void nested_and_clamped(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{width:100px;height:100px;max-height:60px;background:#eeeeee}"
        ".middle{width:60px;height:50%;background:#aa0000}"
        ".child{display:block;width:20px;height:50%;background:#0000aa}</style>"
        "<div class=parent><div class=middle><a class=child href=child></a></div></div>";
    const rect rects[] = {{0,0,100,60,0xeeeeee,NULL}, {0,0,60,30,0xaa0000,NULL},
                          {0,0,20,15,0x0000aa,"child"}};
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
        ".parent.tall{height:100px}.child{position:absolute;left:10px;top:10px;"
        "width:20px;height:50%;display:block;background:#aa0000}"
        ".after{width:20px;height:10px;background:#0000aa}</style>"
        "<div id=parent class=parent><a class=child href=child></a></div><div class=after></div>";
    const char script[] = "function grow(){let n=document.querySelector('#parent');"
        "n.className='parent tall';return n.className==='parent tall';}"
        "function restore(){let n=document.querySelector('#parent');n.className='parent';"
        "return n.className==='parent';}";
    const rect old_rects[] = {{0,0,100,80,0xeeeeee,NULL}, {10,10,20,40,0xaa0000,"child"},
                              {0,80,20,10,0x0000aa,NULL}};
    const rect new_rects[] = {{0,0,100,100,0xeeeeee,NULL}, {10,10,20,50,0xaa0000,"child"},
                              {0,100,20,10,0x0000aa,NULL}};
    const frame old = {old_rects, sizeof old_rects / sizeof old_rects[0]};
    const frame tall = {new_rects, sizeof new_rects / sizeof new_rects[0]};
    sb_view *view = page(html);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, &old);
    stage(realm, "grow"); check(view, &old, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, &tall);
    stage(realm, "restore"); check(view, &tall, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); all_scales(view, &old);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    auto_height_absolute(); nested_and_clamped(); scripted_resize();
    puts("percentage height paint and hits passed"); return 0;
}
