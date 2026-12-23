#include "core/internal.h"
#include "srvrui/paint_internal.h"
#include "srvrui/provider.h"
#include <assert.h>
#include <stdio.h>

enum { WIDTH = 188, HEIGHT = 100, STRIDE = WIDTH * 2 + 5 };
static uint32_t pixels[STRIDE * HEIGHT * 2];
static const struct desk_rect frame = {3, 4, WIDTH - 6, HEIGHT - 8};

static sb_view *page(const char *html) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    return v;
}

static const sb_command *run(const sb_view *v, const char *text) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, text)) return c;
    }
    assert(!"missing text");
    return NULL;
}

static void paint(sb_view *v, int scale, int scroll) {
    struct desk_canvas canvas;
    memset(pixels, 0xaa, sizeof pixels);
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, STRIDE, scale));
    assert(!sb_srvrui_paint(v, &canvas, frame, scroll));
    assert(pixels[0] == 0xaaaaaaaa && pixels[STRIDE - 1] == 0xaaaaaaaa);
}

static void stroke(int x, int y, int width, uint32_t color, int scale) {
    assert(x >= 0 && y >= 0 && width > 0 && x + width <= frame.w && y < frame.h);
    for (int row = 0; row < scale; ++row)
        for (int i = 0; i < width * scale; ++i)
            assert(pixels[((y + frame.y) * scale + row) * STRIDE +
                          (x + frame.x) * scale + i] == color);
}

static void nested(int scale) {
    sb_view *v = page("<p style='color:red;text-decoration:underline'>"
                      "<span style='text-decoration:overline blue'>"
                      "<s style='color:green'><span style='color:black;text-decoration:none'>"
                      "MMMM</span></s></span></p>");
    const sb_command *c = run(v, "MMMM");
    int y = c->y;
    int under = y + v->measure(v->context, 16, "").ascent + 2;
    int through = y + c->h / 2;
    paint(v, scale, 0);
    stroke(c->x, y, c->w, 0x0000ff, scale);
    stroke(c->x, through, c->w, 0x008000, scale);
    stroke(c->x, under, c->w, 0xff0000, scale);
    assert(!sb_view_select(v, 1, 3));
    int advance = v->measure(v->context, 16, "M").width;
    paint(v, scale, 0);
    stroke(c->x, through, advance, 0x008000, scale);
    stroke(c->x + advance, through, advance * 2, 0xffffff, scale);
    stroke(c->x + advance, under, advance * 2, 0xffffff, scale);
    stroke(c->x + 3 * advance, under, advance, 0xff0000, scale);
    sb_view_destroy(v);
}

static void links(int scale) {
    sb_view *v = page("<p><a href='#a' style='text-decoration:none'>AB</a> "
                      "<a href='#b'><img alt=CD></a></p>");
    const sb_command *off = run(v, "AB"), *on = run(v, "CD");
    int y = v->measure(v->context, 16, "").ascent + 2;
    assert(off->link && on->link && sb_view_link_at(v, off->x + 1, off->y + 1) == off->link);
    paint(v, scale, 0);
    stroke(off->x, off->y + y, off->w, 0xffffff, scale);
    stroke(on->x, on->y + y, on->w, 0x1459aa, scale);
    assert(!sb_view_focus(v, off->link));
    paint(v, scale, 0);
    stroke(off->x, off->y + y, off->w, 0xffdc77, scale);
    assert(!sb_view_focus(v, on->link));
    paint(v, scale, 0);
    stroke(on->x, on->y + y, on->w, 0x102a43, scale);
    stroke(on->x, on->y + y + 1, on->w, 0x102a43, scale);
    sb_view_destroy(v);
}

static void clipping(int scale) {
    sb_view *v = page("<div style='width:33px;text-decoration:line-through red'>"
                      "WWWWWW<br>WWWW</div>");
    const sb_command *c = run(v, "WWWW");
    assert(c->w > 33 && c->y > 0);
    paint(v, scale, c->y);
    stroke(0, c->h / 2, 33, 0xff0000, scale);
    stroke(33, c->h / 2, 10, 0xffffff, scale);
    sb_view_destroy(v);
}

/* Paint a synthetic fallback glyph through all three lines. Underline and
 * overline are behind its ink. The strike stays visible above the glyph. */
static sb_metrics fallback_measure(int size, const char *text) {
    (void)size; (void)text;
    return (sb_metrics){16, 15, 7};
}
static int fallback_draw(struct desk_canvas *canvas, int size, int x, int y, const char *text,
                         uint32_t color) {
    (void)size; (void)text;
    desk_fill(canvas, (struct desk_rect){x + 4, y, 8, 22}, color);
    return 0;
}
static void fallback(int scale) {
    sb_fallback provider = {.measure = fallback_measure, .draw = fallback_draw};
    sb_view *v = sb_srvrui_with_fallback(NULL, &provider);
    const char *html = "<p style='text-decoration:underline overline line-through blue'>国</p>";
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, frame.w));
    const sb_command *c = run(v, "国");
    paint(v, scale, 0);
    stroke(c->x, c->y, 4, 0x0000ff, scale);
    stroke(c->x + 4, c->y, 8, 0, scale);
    stroke(c->x, c->y + 11, 16, 0x0000ff, scale);
    stroke(c->x + 4, c->y + 21, 8, 0, scale);
    stroke(c->x + 12, c->y + 21, 4, 0x0000ff, scale);
    sb_view_destroy(v);
}

static void budget(void) {
    sb_view *v = page("<p style='text-decoration:underline overline line-through'>AB</p>");
    const sb_command *c = run(v, "AB");
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, WIDTH, HEIGHT, STRIDE));
    assert(!sb_view_select(v, 0, 2));
    uint64_t cost = (uint64_t)frame.w * frame.h + v->layout.count * SB_PAINT_COMMAND +
                    (uint64_t)c->w * (c->h + 6);
    sb_paint_budget exact = {.remaining = cost};
    assert(!sb_srvrui_paint_budgeted(v, &canvas, frame, 0, &exact) && !exact.remaining);
    sb_paint_budget shortfall = {.remaining = cost - 1};
    assert(sb_srvrui_paint_budgeted(v, &canvas, frame, 0, &shortfall) == -1);
    assert(canvas.clip.x == 0 && canvas.clip.y == 0 && canvas.clip.w == WIDTH && canvas.clip.h == HEIGHT);
    sb_view_destroy(v);
}

int main(void) {
    for (int scale = 1; scale <= 2; ++scale) {
        nested(scale);
        links(scale);
        clipping(scale);
        fallback(scale);
    }
    budget();
    puts("Text decoration paint checks passed");
    return 0;
}
