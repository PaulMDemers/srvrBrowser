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
                         "<div id=n%d style='background:red'></div>", i);
            assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
        }
        assert(used + sizeof "</div>" <= sizeof html); strcpy(html + used, "</div>");
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            for (int i = 0; i < count; ++i) {
                char id[8]; snprintf(id, sizeof id, "n%d", i);
                const sb_command *r = fill(view, id);
                assert((row ? r->y : r->x) == positions[i] * zoom &&
                       (row ? r->h : r->w) == sizes[i] * zoom);
            }
        }
        sb_view_destroy(view);
    }
}
static void definite_tracks(void) {
    const int p[] = {0,44,68}, sizes[] = {40,20,32};
    tracks("minmax(10px,40%) minmax(20%,10px) 1fr",100,4,3,p,sizes);
    tracks("minmax(10%,40%) minmax(20%,0%) 1fr",100,4,3,p,sizes);
    const int po[] = {0,60}, so[] = {60,50};
    tracks("minmax(60px,70px) minmax(50px,80px)",80,0,2,po,so);
    const int pf[] = {0,30}, sf[] = {30,20};
    tracks("minmax(30px,10px) minmax(10px,20px)",100,0,2,pf,sf);
    const int pd[] = {0,20}, sd[] = {20,30};
    tracks("minmax(10px,20px) minmax(10px,40px)",50,0,2,pd,sd);
    const int pm[] = {0,20}, sm[] = {20,30};
    tracks("minmax(10px,80px) minmax(30px,1fr)",50,0,2,pm,sm);
    const int pr[] = {0,24,58}, sr[] = {20,30,42};
    tracks("minmax(10px,20px) minmax(10px,30px) 1fr",100,4,3,pr,sr);
}
static void empty_max_content(void) {
    const char html[] = "<div id=g style='display:grid;width:max-content;height:10px;"
        "grid-template-columns:minmax(10px,20px) minmax(5px,30px);column-gap:4px;"
        "background:red'></div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        assert(fill(view, "g")->w == 54 * zoom);
    }
    sb_view_destroy(view);
}
static void max_content_flex_item(void) {
    for (int fixed = 0; fixed < 2; ++fixed) for (int populated = 0; populated < 2; ++populated) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;width:100px'>"
            "<div id=g style='display:grid;width:max-content;height:10px;min-width:0;"
            "grid-template-columns:%s;background:red'>%s</div>"
            "<div id=s style='width:10px;height:10px;flex:none;background:blue'></div></div>",
            fixed ? "minmax(5px,10px) minmax(10px,20px)" : "10px 20px",
            populated ? "<div id=a style='background:green'></div><div id=b style='background:yellow'></div>" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            assert(fill(view, "g")->w == 30 * zoom && fill(view, "s")->x == 30 * zoom &&
                   fill(view, "s")->w == 10 * zoom);
            if (populated) assert(fill(view, "a")->w == 10 * zoom &&
                                  fill(view, "b")->x == 10 * zoom && fill(view, "b")->w == 20 * zoom);
        }
        sb_view_destroy(view);
    }
}
static void flex_automatic_minimum(void) {
    static const struct {
        int parent, grid, sibling_x;
        const char *columns, *sibling_style;
    } cases[] = {
        {100,30,30,"10px 20px",""},
        {20,30,30,"10px 20px","flex:none;"},
        {20,15,15,"minmax(5px,10px) minmax(10px,20px)","flex:none;"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<div style='display:flex;width:%dpx'>"
            "<div id=g style='display:grid;width:max-content;height:10px;"
            "grid-template-columns:%s;background:red'></div>"
            "<div id=s style='%swidth:10px;height:10px;background:blue'></div></div>",
            cases[i].parent, cases[i].columns, cases[i].sibling_style);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = page(html);
        for (int zoom = 1; zoom <= 2; ++zoom) {
            assert(!sb_view_set_zoom(view, zoom * 100));
            assert(fill(view, "g")->w == cases[i].grid * zoom &&
                   fill(view, "s")->x == cases[i].sibling_x * zoom &&
                   fill(view, "s")->w == 10 * zoom);
        }
        sb_view_destroy(view);
    }
}
static void max_height_versus_height(void) {
    for (int explicit_placement = 0; explicit_placement < 2; ++explicit_placement) {
        for (int definite = 0; definite < 2; ++definite) {
            char html[1024];
            int n = snprintf(html, sizeof html,
                "<div id=g style='display:grid;width:40px;%s:26px;"
                "grid-template-columns:40px;grid-template-rows:minmax(10px,20px) minmax(10px,40px);"
                "row-gap:2px;background:red'>"
                "<div id=a style='%sbackground:blue'></div>"
                "<div id=b style='%sbackground:green'></div></div>",
                definite ? "height" : "max-height",
                explicit_placement ? "grid-area:1/1;" : "",
                explicit_placement ? "grid-area:2/1;" : "");
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *view = page(html);
            for (int zoom = 1; zoom <= 2; ++zoom) {
                assert(!sb_view_set_zoom(view, zoom * 100));
                assert(fill(view, "g")->h == 26 * zoom &&
                       fill(view, "a")->y == 0 &&
                       fill(view, "a")->h == (definite ? 12 : 20) * zoom &&
                       fill(view, "b")->y == (definite ? 14 : 22) * zoom &&
                       fill(view, "b")->h == (definite ? 12 : 40) * zoom);
            }
            sb_view_destroy(view);
        }
    }
}
/* Resolve percentage endpoints after measuring the grid. Reversing source
 * order exercises numbered placement during the measurement pass. */
static void cyclic_ranges(void) {
    const char html[] =
        "<div id=g style='display:grid;width:60px;grid-template-columns:60px;"
        "grid-template-rows:minmax(10px,50%) minmax(50%,10px) 20px;background:red'>"
        "<div id=c style='grid-area:3/1;background:green'></div>"
        "<div id=b style='grid-area:2/1;background:blue'></div>"
        "<div id=a style='grid-area:1/1;background:red'><div style='height:30px'></div></div></div>"
        "<div id=end style='height:5px;background:green'></div>";
    sb_view *view = page(html);
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        /* 30 + 10 + 20 determines a 60px height. The 30px floor on the
         * second row wins over its 10px cap. Only 10px remain for row one. */
        assert(fill(view, "g")->h == 60 * zoom && fill(view, "end")->y == 60 * zoom);
        assert(fill(view, "a")->y == 0 && fill(view, "a")->h == 10 * zoom);
        assert(fill(view, "b")->y == 10 * zoom && fill(view, "b")->h == 30 * zoom);
        assert(fill(view, "c")->y == 40 * zoom && fill(view, "c")->h == 20 * zoom);
    }
    sb_view_destroy(view);
}
static void intrinsic_ranges(void) {
    static const struct {
        const char *range;
        int minimum, maximum;
    } cases[] = {
        {"minmax(20%,30px)", 44, 50},
        {"minmax(10px,50%)", 30, 44},
        {"minmax(20%,50%)", 44, 44},
        {"minmax(100%,10px)", 30, 30},
        {"50%", 44, 44},
        {"0%", 44, 44},
        {"minmax(auto,0%)", 44, 44},
        {"minmax(min-content,10%)", 44, 44},
        {"minmax(max-content,10%)", 44, 44}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        for (int max = 0; max <= 1; ++max) {
            char html[512];
            int n = snprintf(html, sizeof html,
                "<div id=g style='display:grid;width:%s-content;grid-template-columns:%s 20px;"
                "grid-template-rows:10px;background:red'>"
                "<div id=a style='background:blue'><div style='width:24px;height:5px'></div></div>"
                "<div id=b style='background:green'></div></div>",
                max ? "max" : "min", cases[i].range);
            assert(n > 0 && (size_t)n < sizeof html);
            sb_view *view = page(html);
            for (int zoom = 1; zoom <= 2; ++zoom) {
                assert(!sb_view_set_zoom(view, zoom * 100));
                int width = max ? cases[i].maximum : cases[i].minimum;
                assert(fill(view, "g")->w == width * zoom && fill(view, "b")->w == 20 * zoom);
                assert(fill(view, "a")->w == fill(view, "b")->x);
                if (!strcmp(cases[i].range, "minmax(auto,0%)")) assert(!fill(view,"a")->w);
                if (strstr(cases[i].range, "-content,")) assert(fill(view,"a")->w == 24 * zoom);
            }
            sb_view_destroy(view);
        }
    }
}
int main(void) {
    definite_tracks(); empty_max_content(); max_content_flex_item(); flex_automatic_minimum();
    max_height_versus_height(); cyclic_ranges(); intrinsic_ranges();
    puts("grid fixed minmax geometry passed"); return 0;
}
