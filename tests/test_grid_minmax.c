#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 180));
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
static void tracks(const char *definition, int extent, int gap, int count,
                   const int *positions, const int *sizes) {
    for (int row = 0; row < 2; ++row) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:grid;width:%dpx;height:%dpx;grid-template-%s:%s;"
            "grid-template-%s:10px;gap:%dpx;place-content:start'>",
            row ? 10 : extent, row ? extent : 10, row ? "rows" : "columns", definition,
            row ? "columns" : "rows", gap);
        assert(n > 0 && (size_t)n < sizeof html); size_t used = (size_t)n;
        for (int i = 0; i < count; ++i) {
            n = snprintf(html + used, sizeof html - used,
                "<div id=n%d style='background:#aa0000'></div>", i);
            assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
        }
        assert(used + sizeof "</div>" <= sizeof html); strcpy(html + used, "</div>");
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            for (int i = 0; i < count; ++i) {
                char id[8]; snprintf(id, sizeof id, "n%d", i); const sb_command *r = fill(view,id);
                assert((row ? r->y : r->x) == positions[i]*zoom &&
                       (row ? r->h : r->w) == sizes[i]*zoom);
            }
        }
        sb_view_destroy(view);
    }
}
static void definite_tracks(void) {
    /* Two successive minima freeze before the final fraction is resolved. */
    const int p1[] = {0,60,90}, s1[] = {60,30,10};
    tracks("minmax(60px,1fr) minmax(30px,1fr) 1fr",100,0,3,p1,s1);
    tracks("minmax(60%,1fr) minmax(30%,1fr) 1fr",100,0,3,p1,s1);
    const int pg[] = {0,64,88}, sg[] = {60,20,12};
    tracks("minmax(60px,1fr) minmax(20px,1fr) 1fr",100,4,3,pg,sg);
    const int pr[] = {0,30,60}, sr[] = {30,30,40};
    tracks("repeat(2,minmax(30px,1fr)) 2fr",100,0,3,pr,sr);
    tracks("repeat(2,minmax(30px,1fr)) minmax(auto,2fr)",100,0,3,pr,sr);
    const int pz[] = {0,30}, sz[] = {30,70};
    tracks("minmax(30px,0fr) minmax(0px,1fr)",100,0,2,pz,sz);
    const int pp[] = {0,40}, sp[] = {40,15};
    tracks("minmax(40px,.25fr) minmax(10px,.25fr)",100,0,2,pp,sp);
    const int po[] = {0,60}, so[] = {60,50};
    tracks("minmax(60px,1fr) minmax(50px,1fr)",80,0,2,po,so);
    /* An exactly met minimum must not freeze and redistribute partial fr. */
    const int px[] = {0,60,90}, sx[] = {60,30,33};
    tracks(".5fr minmax(30px,.25fr) 33px",153,0,3,px,sx);
}
static void nested_and_intrinsic(void) {
    const char *html = "<div style='display:grid;width:100px;height:100px;"
        "grid-template-columns:minmax(60px,1fr) 1fr;grid-template-rows:minmax(30px,1fr) 1fr'>"
        "<div id=a style='background:#aa0000'><div id=child style='width:50%;height:50%;"
        "background:#0000aa'></div></div><div id=b style='background:#aa0000'></div>"
        "<div id=c style='background:#aa0000'></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"a")->w == 60 && fill(view,"a")->h == 50 &&
           fill(view,"b")->x == 60 && fill(view,"b")->w == 40 && fill(view,"c")->y == 50);
    assert(fill(view,"child")->w == 30 && fill(view,"child")->h == 25);
    sb_view_destroy(view);
    /* Fixed minima determine the simple intrinsic 1fr/2fr row ratio. */
    html = "<div id=grid style='display:grid;width:20px;grid-template-columns:20px;"
        "grid-template-rows:minmax(10px,1fr) minmax(20px,2fr);background:#eeeeee'>"
        "<div id=a style='background:#aa0000'><div style='height:5px'></div></div>"
        "<div id=b style='background:#aa0000'><div style='height:15px'></div></div></div>";
    view = page(html);
    assert(fill(view,"grid")->h == 30 && fill(view,"a")->y == 0 && fill(view,"a")->h == 10 &&
           fill(view,"b")->y == 10 && fill(view,"b")->h == 20);
    sb_view_destroy(view);
}
/* Auto-height fractional flex tracks can leave a child's content larger
 * than its stretched grid area. Geometry below was measured in Chrome. */
static void fractional_intrinsic_rows(void) {
    const char *html = "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;"
        "grid-template-rows:minmax(10px,.75fr) 1fr;background:#eeeeee'>"
        "<div id=a style='background:#aa0000'><div style='height:12px'></div></div>"
        "<div id=b style='background:#aa0000'><div style='height:4px'></div></div></div>";
    sb_view *view = page(html);
    assert(fill(view,"grid")->h == 20 && fill(view,"a")->y == 0 && fill(view,"a")->h == 10 &&
           fill(view,"b")->y == 10 && fill(view,"b")->h == 10);
    sb_view_destroy(view);
    for (int min = 0; min < 2; ++min) {
        char input[768];
        int n = snprintf(input, sizeof input,
            "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;gap:2px;"
            "grid-template-rows:minmax(1px,.5fr) minmax(0,1.5fr);background:#eeeeee'>"
            "<div id=a style='%s;background:#aa0000'><div style='height:9px'></div></div>"
            "<div id=b style='background:#aa0000'><div style='height:2px'></div></div></div>",
            min ? "min-height:8px" : "");
        assert(n > 0 && (size_t)n < sizeof input);
        view = page(input);
        assert(fill(view,"grid")->h == 20 && fill(view,"a")->y == 0 &&
               fill(view,"a")->h == (min ? 8 : 5) &&
               fill(view,"b")->y == 7 && fill(view,"b")->h == 13);
        sb_view_destroy(view);
    }
}

/* Measured auto-height percentage minima, including 0% versus 0px. */
static void intrinsic_percentage_minima(void) {
    static const struct { const char *rows; int total, first, second; } cases[] = {
        {"minmax(75%,1fr) 1fr", 24,18,6},
        {"minmax(0%,.5fr) minmax(0,1.5fr)", 30,8,22},
        {"minmax(0px,.5fr) minmax(0,1.5fr)", 24,6,18}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[768];
        int n = snprintf(html, sizeof html,
            "<div id=grid style='display:grid;width:30px;grid-template-columns:30px;"
            "grid-template-rows:%s;background:#eeeeee'>"
            "<div id=a style='background:#aa0000'><div style='height:12px'></div></div>"
            "<div id=b style='background:#aa0000'><div style='height:4px'></div></div></div>",
            cases[i].rows);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        assert(fill(view,"grid")->h == cases[i].total && fill(view,"a")->y == 0 &&
               fill(view,"a")->h == cases[i].first && fill(view,"b")->y == cases[i].first &&
               fill(view,"b")->h == cases[i].second);
        sb_view_destroy(view);
    }
}

/* A fixed maximum cannot shrink either track below its intrinsic minimum. */
static void minimum_above_maximum(void) {
    const char html[] =
        "<div style='display:grid;width:64px;height:60px;gap:4px;"
        "grid-template-columns:minmax(min-content,20px) 1fr;"
        "grid-template-rows:minmax(min-content,12px) 1fr'>"
        "<div id=a style='background:red'><div style='width:38px;height:23px'></div></div>"
        "<div></div><div></div><div id=b style='background:blue'></div></div>";
    sb_view *view = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(view, z * 100));
        const sb_command *a = fill(view, "a"), *b = fill(view, "b");
        assert(a->w == 38 * z && a->h == 23 * z);
        assert(b->x == 42 * z && b->y == 27 * z && b->w == 22 * z && b->h == 33 * z);
    }
    sb_view_destroy(view);
}

/* Only 16px would remain after the gap and fixed track. A single
 * item can raise a bare fr (or minmax(auto,1fr)) above that size. */
static void automatic_minimum(void) {
    static const struct { const char *style; int track; } cases[] = {
        {"", 46}, {"overflow:clip", 46}, {"overflow:hidden", 16}, {"overflow:auto", 16},
        {"min-width:0;min-height:0", 16}, {"min-width:23px;min-height:23px", 23},
        {"max-width:25px;max-height:25px", 25}, {"padding:2px;border:1px solid red", 52},
        {"width:60%;height:60%", 46}
    };
    const char *tracks[] = {"1fr", "minmax(auto,1fr)", "minmax(0px,1fr)", "minmax(auto,30px)"};
    for (size_t mode = 0; mode < sizeof tracks / sizeof tracks[0]; ++mode) {
        const char *track = tracks[mode];
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            char html[512];
            int length = snprintf(html, sizeof html,
                "<!doctype html><div style='display:grid;width:30px;height:30px;gap:4px;"
                "grid-template-columns:%s 10px;grid-template-rows:%s 10px'>"
                "<div id=a style='background:green;%s'><div style='width:46px;height:46px'></div></div>"
                "<div></div><div></div><div id=b style='background:blue'></div></div>",
                track, track, cases[i].style);
            assert(length > 0 && (size_t)length < sizeof html);
            sb_view *view = page(html);
            for (int z = 1; z <= 2; ++z) {
                assert(!sb_view_set_zoom(view, z * 100));
                const sb_command *b = fill(view, "b");
                int size = mode == 2 ? 16 : cases[i].track;
                if (mode == 3 && size > 30) size = 30;
                int start = (size + 4) * z;
                assert(b->x == start && b->y == start && b->w == 10 * z && b->h == 10 * z);
                if (strstr(cases[i].style, "60%")) {
                    const sb_command *a = fill(view, "a");
                    int expected = ((start - 4 * z) * 6 + 5) / 10;
                    assert(a->w == expected && a->h == expected);
                }
            }
            sb_view_destroy(view);
        }
    }
}

int main(void) {
    definite_tracks(); nested_and_intrinsic(); fractional_intrinsic_rows(); intrinsic_percentage_minima();
    minimum_above_maximum(); automatic_minimum();
    puts("grid minmax geometry passed"); return 0;
}
