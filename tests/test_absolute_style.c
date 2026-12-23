#include "core/internal.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}

static const sb_style *by_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return &view->doc.nodes[i].style;
    assert(!"missing element");
    return NULL;
}

static void lengths(sb_view *view) {
    const char html[] =
        "<style>html{font-size:15pt}body{font-size:1pc;line-height:14pt}"
        "#box{width:2.54cm;min-width:25.4MM;max-width:101.6q;"
        "height:6pc;min-height:72Pt;max-height:+1IN;"
        "margin:-.5in 1.27cm -12.7mm 50.8Q;padding:9pt 0.75pc 3.175mm .125in;"
        "border:1.5pt solid red;position:relative;top:-1pc;left:+.25in;"
        "text-indent:-4.5px;flex:2 3 .25in;gap:12pt .5pc;"
        "background-image:linear-gradient(red 1pc, blue 25.4mm)}"
        "#child{font-size:1.5em;width:2em;height:2rem}"
        "#grid{display:grid;grid-template-columns:repeat(2,1pc 1fr) 1in;"
        "grid-template-rows:repeat(2,6pt .125in)}"
        "</style><div id=box><span id=child>Text</span></div><div id=grid></div>";
    assert(!sb_view_load_html(view, html, strlen(html)));
    const sb_style *s = by_id(view, "box");
    assert(s->width == 96 && s->min_width == 96 && s->max_width == 96);
    assert(s->height == 96 && s->min_height == 96 && s->max_height == 96);
    for (int i = 0; i < 4; ++i) {
        assert(s->margin[i] == (i % 2 ? 48 : -48));
        assert(s->padding[i] == 12);
    }
    assert(s->font_size == 16 && s->line_kind == SB_LINE_LENGTH && s->line_height == 18667);
    assert(s->border == 2 && s->inset[0] == -16 && s->inset[3] == 24);
    assert(s->text_indent == -5 && !s->text_indent_percent);
    assert(s->flex == 2 * SB_FLEX_ONE && s->flex_shrink == 3 * SB_FLEX_ONE && s->flex_basis == 24);
    assert(s->row_gap == 16 && s->gap == 8 && !s->row_gap_percent && !s->gap_percent);
    assert(s->gradient.count == 2 && s->gradient.positions[0] == 16 && s->gradient.positions[1] == 96);
    s = by_id(view, "child");
    assert(s->font_size == 24 && s->line_height == 18667 && s->width == 48 && s->height == 40);
    s = by_id(view, "grid");
    assert(s->grid_count == 5 && s->grid_row_count == 4 && s->grid_columns[4] == -96);
    for (int i = 0; i < 4; ++i) {
        assert(s->grid_columns[i] == (i % 2 ? SB_FLEX_ONE : -16));
        assert(s->grid_rows[i] == (i % 2 ? -12 : -8));
    }
}

static void boundaries(sb_view *view) {
    const char html[] =
        "<style>#box{width:32767px;width:32767.000001px;width:342in;"
        "height:.49px;height:-1Q;height:1mmx;height:1.2.3pt;"
        "font-size:10.5pt;font-size:7.999px;font-size:96.000001px;"
        "line-height:12.3455px;line-height:1024.000001pc;"
        "padding:1pc;padding:1in 4Qjunk !important;margin:1pc;margin:-+1pt;"
        "flex-basis:0Q;flex-basis:++1in;gap:1pc;gap:2mm 3 Q;"
        "grid-template-columns:1pc 1fr;grid-template-columns:1ptX;"
        "grid-template-rows:1in;grid-template-rows:1frX;grid-template-rows:.01inX;"
        "border:1pt solid red;border:2ptx solid blue}"
        "</style><div id=box></div>";
    assert(!sb_view_load_html(view, html, strlen(html)));
    const sb_style *s = by_id(view, "box");
    assert(s->width == 32767 && s->height == INT_MIN);
    assert(s->font_size == 14 && s->line_height == 12346);
    for (int i = 0; i < 4; ++i) assert(s->padding[i] == 16 && s->margin[i] == 16);
    assert(s->flex_basis == INT_MIN && s->gap == 16 && s->row_gap == 16);
    assert(s->grid_count == 2 && s->grid_columns[0] == -16 && s->grid_columns[1] == SB_FLEX_ONE);
    assert(s->grid_row_count == 1 && s->grid_rows[0] == -96);
    assert(s->border == 1 && s->border_color == 0xff0000);
}

/* Compare exact ratios before rounding. Check extreme values without
 * allocating a viewport of that size. */
static void media(sb_view *view) {
    const char html[] =
        "<style>@media (width:2.54cm){#box{width:1pc}}"
        "@media (min-width:101.600001Q){#box{height:1pc}}"
        "@media (max-width:25.399999mm){#box{min-width:1pc}}"
        "@media (min-width:2147483646.999999px){#box{margin-top:1pc}}"
        "@media (max-width:2147483646.999999px){#box{margin-bottom:1pc}}"
        "@media (width:1inX),(width:++96px){#box{padding:1pc}}"
        "</style><div id=box></div>";
    assert(!sb_view_load_html(view, html, strlen(html)));
    const sb_style *s = by_id(view, "box");
    for (int zoom = 50; zoom <= 300; zoom += 25) {
        int exact = 96 * zoom / 100;
        for (int delta = -1; delta <= 1; ++delta) {
            assert(!sb_style_for_viewport(&view->doc, exact + delta, zoom));
            assert(s->width == (delta == 0 ? 16 : 0));
            assert(s->height == (delta > 0 ? 16 : 0));
            assert(s->min_width == (delta < 0 ? 16 : 0));
            assert(!s->padding[0]);
        }
    }
    assert(!sb_style_for_viewport(&view->doc, INT_MAX, 100));
    assert(s->margin[0] == 16 && !s->margin[2]);
    assert(!sb_style_for_viewport(&view->doc, INT_MAX - 1, 100));
    assert(!s->margin[0] && s->margin[2] == 16);
}

int main(void) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view);
    lengths(view);
    boundaries(view);
    media(view);
    sb_view_destroy(view);
    puts("absolute length cascade and media checks passed");
    return 0;
}
