#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    return view;
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void fixed_and_constraints(void) {
    const char *styles[] = {"", "max-width:40px;", "min-width:70px;"};
    const int widths[] = {52, 40, 70};
    for (int i = 0; i < 3; ++i) {
        char html[640];
        int n = snprintf(html, sizeof html,
            "<div style='width:100px'><div id=g style='display:grid;width:max-content;%s"
            "grid-template-columns:20px 30px;column-gap:2px;background:red'>"
            "<div style='height:10px'></div><div style='height:10px'></div></div></div>", styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert(fill(view, "g")->w == widths[i]);
        sb_view_destroy(view);
    }
    const char html[] = "<div style='width:100px'><div id=g style='display:grid;width:max-content;"
        "margin-left:auto;margin-right:auto;padding:3px;border:2px solid blue;"
        "grid-template-columns:20px 30px;column-gap:2px;background:red'>"
        "<div style='height:10px'></div><div style='height:10px'></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "g")->x == 19 && fill(view, "g")->w == 62);
    assert(!sb_view_set_zoom(view, 200));
    assert(fill(view, "g")->x == 38 && fill(view, "g")->w == 124);
    sb_view_destroy(view);
}
static void implicit_patterns(void) {
    const char html[] = "<div id=g style='display:grid;width:max-content;"
        "grid-template-columns:10px 20px;grid-template-rows:10px;grid-auto-columns:5px 7px;"
        "column-gap:2px;background:red'>"
        "<div style='grid-column:-4 / -3;grid-row:1 / 2'></div>"
        "<div style='grid-column:3 / 5;grid-row:1 / 2'></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "g")->w == 57);
    sb_view_destroy(view);
}
static void intrinsic_auto_tracks(void) {
    const char *html[] = {
        "<div id=g style='display:grid;width:max-content;grid-template-columns:10px;"
        "grid-template-rows:10px;grid-auto-columns:auto;column-gap:2px;background:red'>"
        "<div style='grid-row:1 / 2;width:10px'></div><div style='grid-row:1 / 2;width:20px'></div>"
        "<div style='grid-row:1 / 2;width:30px'></div></div>",
        "<div id=g style='display:grid;width:max-content;grid-auto-flow:column;"
        "grid-template-rows:10px;column-gap:2px;background:red'>"
        "<div style='width:15px'></div><div style='width:25px'></div></div>"
    };
    const int widths[] = {64, 42};
    for (int i = 0; i < 2; ++i) {
        sb_view *view = page(html[i]);
        assert(fill(view, "g")->w == widths[i]);
        sb_view_destroy(view);
    }
}
static void plain_text(void) {
    const char html[] = "<div style='width:20px'><div id=a style='width:max-content;background:red'>"
        "aaaa bbbb</div></div>";
    sb_view *view = page(html);
    assert(fill(view, "a")->w == 45);
    sb_view_destroy(view);
}
static void auto_text_and_empty_tracks(void) {
    const char *html[] = {
        "<div id=g style='display:grid;width:max-content;background:red'>"
        "<div>aaaa bbbb</div></div>",
        "<div id=g style='display:grid;width:max-content;height:10px;"
        "grid-template-columns:10px 20px;column-gap:2px;background:red'></div>",
        "<div id=g style='display:grid;width:max-content;height:10px;"
        "grid-auto-columns:30px;padding:2px;background:red'></div>"
    };
    const int widths[] = {45, 32, 4};
    for (int i = 0; i < 3; ++i) {
        sb_view *view = page(html[i]);
        assert(fill(view, "g")->w == widths[i]);
        sb_view_destroy(view);
    }
}

/* The cyclic percentage gap contributes zero to intrinsic width, then
 * resolves against the resulting 50px content box during track placement. */
static void cyclic_percentage_gap(void) {
    const char html[] = "<div id=g style='display:grid;width:max-content;height:10px;"
        "grid-template-columns:20px 30px;column-gap:10%;justify-content:start;background:red'>"
        "<div id=a style='background:blue'></div><div id=b style='background:green'></div></div>";
    sb_view *view = page(html);
    assert(fill(view, "g")->w == 50 && fill(view, "a")->x == 0 &&
           fill(view, "a")->w == 20 && fill(view, "b")->x == 25 &&
           fill(view, "b")->w == 30);
    sb_view_destroy(view);
}

static sb_metrics font_measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
static void inherited_ch_width(void) {
    const char html[] = "<div id=parent style='font-size:16px;width:4ch;background:red'>"
        "<div id=child style='font-size:32px;width:inherit;height:10px;background:blue'></div></div>";
    sb_view *view = sb_view_create(font_measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    assert(fill(view, "parent")->w == 32 && fill(view, "child")->w == 32);
    sb_view_destroy(view);
}

int main(void) {
    fixed_and_constraints(); implicit_patterns(); intrinsic_auto_tracks(); plain_text();
    auto_text_and_empty_tracks(); cyclic_percentage_gap(); inherited_ch_width();
    return 0;
}
