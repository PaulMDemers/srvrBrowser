#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int x, y, w, h; uint32_t color; const char *href; } rectangle;
typedef struct { const rectangle *rects; size_t count; } frame;

/* Rectangles are back-to-front expected output, not layout command data. */
static void check(sb_view *view, const frame *f, int zoom, int scale) {
    int width = 100 * zoom, height = 60 * zoom;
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
        else for (size_t i = 0; i < f->count; ++i) {
            const rectangle *r = &f->rects[i];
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
static void all_scales(sb_view *view, const frame *f) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int scale = 1; scale <= 2; ++scale) check(view, f, zoom, scale);
}
static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    return view;
}
static void stage(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void auto_and_zero(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;left:20px;top:10px;width:20px;height:20px;"
        "overflow:visible;background:#aa0000}.parent.zero{z-index:0}"
        ".behind{position:absolute;left:-10px;top:5px;width:30px;height:10px;"
        "display:block;z-index:-1;background:#0000aa}.spacer{height:40px}</style>"
        "<div id=parent class=parent><a class=behind href=behind></a></div>"
        "<div class=spacer></div>";
    const char script[] =
        "function zero(){let n=document.querySelector('#parent');n.className='parent zero';"
        "return n.className==='parent zero';}"
        "function reset(){let n=document.querySelector('#parent');n.className='parent';"
        "return n.className==='parent';}";
    /* Auto parent paints its red background over the negative child; a
     * numeric-zero parent paints that child within its own context instead. */
    const rectangle auto_rects[] = {{10,15,30,10,0x0000aa,"behind"},
                                    {20,10,20,20,0xaa0000,NULL}};
    const rectangle zero_rects[] = {{20,10,20,20,0xaa0000,NULL},
                                    {10,15,30,10,0x0000aa,"behind"}};
    const frame auto_frame = {auto_rects, sizeof auto_rects / sizeof auto_rects[0]};
    const frame zero_frame = {zero_rects, sizeof zero_rects / sizeof zero_rects[0]};
    sb_view *view = page(html);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    all_scales(view, &auto_frame);
    stage(realm, "zero"); check(view, &auto_frame, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, &zero_frame);
    stage(realm, "reset"); check(view, &zero_frame, 1, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    all_scales(view, &auto_frame);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void ancestor_clip(void) {
    const char html[] = "<style>body{margin:0;background:white}.offset{padding-left:10px}"
        ".clip{width:40px;height:30px;overflow:hidden}"
        ".parent{position:relative;left:20px;width:20px;height:20px;"
        "overflow:visible;background:#aa0000}"
        ".behind{position:absolute;left:-30px;top:5px;width:50px;height:10px;"
        "display:block;z-index:-1;background:#0000aa}</style>"
        "<div class=offset><div class=clip><div class=parent>"
        "<a class=behind href=behind></a></div></div></div>";
    /* The escaped blue child starts at x=0 but the ancestor clip starts at
     * x=10; the red auto parent covers its rightmost 20px. */
    const rectangle rects[] = {{10,5,40,10,0x0000aa,"behind"},
                               {30,0,20,20,0xaa0000,NULL}};
    const frame expected = {rects, sizeof rects / sizeof rects[0]};
    sb_view *view = page(html);
    all_scales(view, &expected);
    sb_view_destroy(view);
}

static void nested_auto(int equal_z) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}"
        ".parent{position:relative;left:20px;top:10px;width:20px;height:20px;"
        "overflow:visible;background:#aa0000}.inner{position:relative;height:0;overflow:visible}"
        "a{position:absolute;left:-10px;top:5px;width:30px;height:10px;display:block}"
        ".first{z-index:-1;background:#008800}.second{z-index:%d;background:#0000aa}"
        ".spacer{height:40px}</style><div class=parent>"
        "<div class=inner><a class=first href=first></a></div>"
        "<div class=inner><a class=second href=second></a></div></div><div class=spacer></div>",
        equal_z ? -1 : -2);
    assert(n > 0 && (size_t)n < sizeof html);
    const rectangle rects[] = {
        {10,15,30,10,0x008800,"first"},
        {10,15,30,10,0x0000aa,"second"},
        {20,10,20,20,0xaa0000,NULL}
    };
    /* Lower z blue lies behind green, while equal-z blue follows green. */
    const rectangle lower[] = {
        {10,15,30,10,0x0000aa,"second"},
        {10,15,30,10,0x008800,"first"},
        {20,10,20,20,0xaa0000,NULL}
    };
    const frame expected = equal_z ? (frame){rects, 3} : (frame){lower, 3};
    sb_view *view = page(html);
    all_scales(view, &expected);
    sb_view_destroy(view);
}
/* A high positive descendant of an auto parent participates in the outer
 * context; numeric zero traps it below the later sibling's positive level. */
static void positive_escape(int zero) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:30px;height:20px;overflow:visible;background:#aa0000}"
        ".parent.zero{z-index:0}.high{position:absolute;left:10px;top:5px;width:30px;"
        "height:10px;display:block;z-index:10;background:#008800}"
        ".later{position:relative;left:20px;top:-20px;width:30px;height:20px;"
        "display:block;z-index:1;background:#0000aa}</style>"
        "<div class='parent%s'><a class=high href=high></a></div>"
        "<a class=later href=later></a>", zero ? " zero" : "");
    assert(n > 0 && (size_t)n < sizeof html);
    const rectangle escaped[] = {
        {0,0,30,20,0xaa0000,NULL}, {20,0,30,20,0x0000aa,"later"},
        {10,5,30,10,0x008800,"high"}
    };
    const rectangle trapped[] = {
        {0,0,30,20,0xaa0000,NULL}, {10,5,30,10,0x008800,"high"},
        {20,0,30,20,0x0000aa,"later"}
    };
    const frame expected = zero ? (frame){trapped, 3} : (frame){escaped, 3};
    sb_view *view = page(html);
    all_scales(view, &expected);
    sb_view_destroy(view);
}

/* Out-of-flow content remains paintable and interactive even when every
 * in-flow ancestor has zero height and no later spacer extends the page. */
static void zero_height_parent(void) {
    const char html[] = "<style>body{margin:0;background:white}"
        ".parent{position:relative;width:60px;height:0;overflow:visible}"
        "a{position:absolute;left:5px;top:5px;width:20px;height:10px;"
        "display:block;background:#aa0000}</style>"
        "<div class=parent><a href=one></a></div>";
    const rectangle rects[] = {{5,5,20,10,0xaa0000,"one"}};
    const frame expected = {rects, 1};
    sb_view *view = page(html);
    all_scales(view, &expected);
    sb_view_destroy(view);
}

int main(void) {
    auto_and_zero();
    ancestor_clip();
    nested_auto(0);
    nested_auto(1);
    positive_escape(0);
    positive_escape(1);
    zero_height_parent();
    puts("negative stacking paint and hits passed");
    return 0;
}
