#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5 * size / 16, size, 0};
}

static size_t named(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static const sb_command *fill(const sb_view *v, const char *id) {
    size_t node = named(v, id);
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->node == node && c->op == SB_FILL) return c;
    }
    assert(!"missing fill");
    return NULL;
}

static void columns(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:120px;column-gap:3px;grid-template-columns:8px;"
        "grid-template-columns:var(--tracks,min-content max-content) auto;"
        "grid-template-columns:min-contentX 3px}"
        "#g.swap{--tracks:MAX-content min-CONTENT}#g>div{background:green}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b>aaa bb</div><div id=c></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    for (int pass = 0; pass < 3; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), pass == 1 ? "swap" : "", NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
            int first = pass == 1 ? 30 : 15;
            assert(a->x == 0 && a->w == first * z);
            assert(b->x == (first + 3) * z && b->w == (45 - first) * z);
            assert(c->x == 51 * z && c->w == 69 * z);
        }
    }
}

static void rows(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;grid-template:repeat(1,min-content max-content) 1fr / 50px;"
        "height:90px;row-gap:4px}#g>div{background:blue}</style>"
        "<div id=g><div id=a><div style='height:20px'></div></div>"
        "<div id=b><div style='height:10px'></div></div><div id=c></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
        assert(a->h == 20 * z && a->w == 50 * z);
        assert(b->y == 24 * z && b->h == 10 * z);
        assert(c->y == 38 * z && c->h == 52 * z);
    }
}

/* The first item is 30px on one line, or 15px when it breaks.
 * Its maximum contribution must floor both a fixed and a flexible cap. */
static void minmax(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:35px;height:70px;"
        "grid-template-columns:minmax(var(--floor,max-content),1fr) 15px;"
        "grid-template-columns:minmax(max-contentX,1fr) 4px;"
        "grid-template-rows:minmax(MAX-content,10px) 1fr}"
        "#g.tight{--floor:min-content}"
        "#g.fixed{grid-template-columns:minmax(max-content,10px) 15px}"
        "#g>div{background:blue}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b><div style='height:35px'></div></div>"
        "<div id=c></div></div>";
    const char *classes[] = {"", "tight", "fixed", ""};
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    for (int pass = 0; pass < 4; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), classes[pass], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
            assert(a->w == (pass == 1 ? 20 : 30) * z && b->x == a->w && b->w == 15 * z);
            assert(a->h == 35 * z && c->y == a->h && c->h == 35 * z);
        }
    }
}

/* Intrinsic maxima cap growth at the longest word or the full line.
 * A fixed floor can exceed the cap and an auto track takes the surplus. */
static void intrinsic_caps(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:140px;grid-template-columns:"
        "minmax(10px,min-content) minmax(10px,max-content) minmax(40px,max-content) auto;"
        "grid-template-columns:minmax(10px,min-contentX)}#g.tight{width:70px}"
        "#g>div{background:green}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b>aaa bb</div>"
        "<div id=c>aaa bb</div><div id=d></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    for (int pass = 0; pass < 3; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), pass == 1 ? "tight" : "", NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
            assert(a->w == 15 * z && b->w == (pass == 1 ? 15 : 30) * z);
            assert(c->x == a->w + b->w && c->w == 40 * z);
            if (pass != 1) assert(fill(v, "d")->w == 55 * z);
        }
    }
}

/* A stretched item's maximum applies after its track resolves. A
 * short row can shrink the box and a tall row can grow it up to the cap. */
static void measured_height(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:50px;height:30px;row-gap:4px;"
        "grid-template-rows:minmax(0px,max-content) 10px}"
        "#g.tall{height:90px;grid-template-rows:minmax(40px,min-content) 10px}"
        "#a{max-height:25px;background:green}#b{background:blue}</style>"
        "<div id=g><div id=a><div style='height:46px'></div></div><div id=b></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    for (int pass = 0; pass < 3; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), pass == 1 ? "tall" : "", NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            assert(fill(v, "a")->h == (pass == 1 ? 25 : 16) * z);
            assert(fill(v, "b")->y == (pass == 1 ? 44 : 20) * z);
        }
    }
}

/* A 15px longest word and a 30px line give distinct limits. A
 * max-content floor wins over a smaller min-content cap. */
static void content_range(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:60px;height:65px;grid-template-columns:"
        "minmax(min-content,max-content) minmax(max-content,min-content) 1fr;"
        "grid-template-rows:minmax(min-content,max-content) 1fr}"
        "#g.wide{width:100px}#g.narrow{width:15px}#g.mid{width:50px}"
        "#g>div{background:green}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b>aaa bb</div><div></div><div id=c></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const char *classes[] = {"", "narrow", "mid", "wide", ""};
    const int widths[] = {30, 15, 20, 30, 30};
    for (int pass = 0; pass < 5; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), classes[pass], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c");
            assert(a->w == widths[pass] * z && b->x == a->w && b->w == 30 * z);
            assert(c->y == a->h && a->h == b->h && c->y + c->h == 65 * z);
            assert(a->h == (widths[pass] < 30 ? 32 : 16) * z);
        }
    }
}

/* The first track can grow from a 15px word to a 30px line. Percentage
 * limits use the grid width before gaps, even when that width is intrinsic. */
static void fit_columns(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:80px;background:black;gap:4px;"
        "grid-template-columns:repeat(1,FIT-CONTENT( 25% )) 10px;"
        "grid-template-columns:fit-content(-5px) 10px;"
        "grid-template-columns:fit-content(1fr) 10px;"
        "grid-template-columns:fit-content(5px)foo 10px}"
        "#g.wide{width:160px}#g.tight{width:36px;grid-template-columns:fit-content(80px) 10px}"
        "#g.min{width:min-content}#g.max{width:max-content}"
        "#g>div{background:green}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    const char *classes[] = {"", "wide", "tight", "min", "max", ""};
    const int widths[] = {20, 30, 22, 15, 15, 20};
    const int totals[] = {80, 160, 36, 29, 44, 80};
    for (int pass = 0; pass < 6; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), classes[pass], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b");
            assert(fill(v, "g")->w == totals[pass] * z);
            assert(a->w == widths[pass] * z && b->x == a->w + 4 * z && b->w == 10 * z);
        }
    }
}

/* Exercise the minimum independently on each axis. Hidden overflow
 * permits shrinking below the child's size, while clip preserves it. */
static void fit_minimum(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:100px;height:80px;gap:4px;"
        "grid-template:fit-content(25%) 1fr / fit-content(var(--cap,32px)) 1fr}"
        "#g>div{background:green}#g.zero #a{min-width:0;min-height:0}"
        "#g.hidden #a{overflow:hidden}#g.clip #a{overflow:clip}"
        "#g.floor #a{min-width:40px;min-height:25px}"
        "#g.edge #a{padding:3px;border:1px solid black;margin:2px;min-width:30px;min-height:20px}"
        "#g.short{--cap:0px}#g.short #a{overflow:auto}</style>"
        "<div id=g><div id=a><div style='width:60px;height:50px'></div></div>"
        "<div id=b></div><div id=c></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const char *classes[] = {"", "zero", "hidden", "clip", "floor", "edge", "short", ""};
    const int widths[] = {60, 32, 32, 60, 40, 42, 0, 60};
    const int heights[] = {50, 20, 20, 50, 25, 32, 20, 50};
    for (int pass = 0; pass < 8; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), classes[pass], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *b = fill(v, "b");
            assert(b->x == (widths[pass] + 4) * z && b->x + b->w == 100 * z);
            assert(b->h == heights[pass] * z);
            if (widths[pass]) {
                const sb_command *c = fill(v, "c");
                assert(c->y == b->h + 4 * z && c->y + c->h == 80 * z);
            }
        }
    }
}

/* Each implicit side repeats from its own edge of the explicit grid.
 * The preceding column takes the last value, the next takes the first. */
static void implicit_content(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;gap:4px;width:160px;height:120px;grid-template:12px / 10px;"
        "grid-auto-columns:var(--pattern,min-content MAX-CONTENT);grid-auto-rows:10px max-content;"
        "grid-auto-columns:min-contentx 12px;grid-auto-rows:max-content 22px!bad}"
        "#g.swap{--pattern:max-content min-content;grid-auto-rows:min-content 8px}"
        "#g>div{background:green}#a{grid-row:-3;grid-column:-3}#b{grid-row:1;grid-column:1}"
        "#c{grid-row:2;grid-column:2}#d{grid-row:3;grid-column:3}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b></div><div id=c>aaa bb</div>"
        "<div id=d>aaa bb</div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 180));
    for (int pass = 0; pass < 3; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), pass == 1 ? "swap" : "", NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c"), *d = fill(v, "d");
            assert(a->x == 0 && a->y == 0 && a->w == (pass == 1 ? 15 : 30) * z);
            assert(a->h == (pass == 1 ? 8 : 16) * z);
            assert(b->x == a->w + 4 * z && b->y == a->h + 4 * z && b->w == 10 * z && b->h == 12 * z);
            assert(c->x == b->x + 14 * z && c->y == b->y + 16 * z);
            assert(c->w == (pass == 1 ? 30 : 15) * z && c->h == (pass == 1 ? 16 : 10) * z);
            assert(d->x == c->x + c->w + 4 * z && d->y == c->y + c->h + 4 * z);
            assert(d->w == a->w && d->h == a->h);
        }
    }
    const char flow[] =
        "<style>#g{display:grid;width:90px;grid:40px / auto-flow min-content max-content;"
        "grid-auto-columns:min-content max-content auto}#g>div{background:green}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b>aaa bb</div><div id=c>aaa bb</div></div>";
    assert(!sb_view_load_html(v, flow, strlen(flow)) && !sb_view_layout(v, 180));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "a")->w == 15 * z && fill(v, "b")->w == 30 * z);
        assert(fill(v, "c")->x == 45 * z && fill(v, "c")->w == 45 * z);
    }
}

/* The same implicit pattern slot can have a different growth limit at
 * each occurrence. A narrow fit-content cap cannot erase a long word. */
static void implicit_limits(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:100px;height:60px;grid:60px / auto-flow "
        "minmax(5px,max-content) fit-content(20%);grid-auto-columns:var(--tracks,"
        "minmax(5px,max-content) fit-content(20%))}"
        "#g.swap{--tracks:minmax(min-content,max-content) minmax(max-content,10px)}"
        "#g>div{background:green}</style>"
        "<div id=g><div id=a>aa</div><div id=b>aaa bb</div>"
        "<div id=c>aaa bb</div><div id=d>aaaaa</div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    for (int pass = 0; pass < 3; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), pass == 1 ? "swap" : "", NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            int b = pass == 1 ? 30 : 20;
            assert(fill(v, "a")->w == 10 * z && fill(v, "b")->w == b * z);
            assert(fill(v, "c")->x == (10 + b) * z && fill(v, "c")->w == 30 * z);
            assert(fill(v, "d")->x == (40 + b) * z && fill(v, "d")->w == 25 * z);
        }
    }
}

/* A fixed maximum caps the automatic content contribution. It cannot
 * reduce a specified minimum or discard the item's outer edges. */
static void automatic_floors(sb_view *v) {
    const char *styles[] = {"", "min-width:28px;min-height:28px", "padding:4px", "width:23px;height:23px"};
    const int floors[] = {6, 28, 8, 23};
    for (int explicit = 0; explicit <= 1; ++explicit) for (int i = 0; i < 4; ++i) {
        const char *prefix = explicit ? "template" : "auto";
        char html[512];
        int n = snprintf(html, sizeof html,
            "<style>#g{display:grid;width:40px;height:40px;gap:2px;"
            "grid-%s-columns:minmax(auto,6px) auto;grid-%s-rows:minmax(auto,6px) auto}"
            "#a{grid-column:1;grid-row:1;%s}#b{grid-column:2;grid-row:2;background:green}</style>"
            "<div id=g><div id=a><div style='width:35px;height:35px'></div></div><div id=b></div></div>",
            prefix, prefix, styles[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        assert(!sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, 160));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            const sb_command *b = fill(v, "b");
            assert(b->x == (floors[i] + 2) * z && b->y == b->x);
            assert(b->w == (38 - floors[i]) * z && b->h == b->w);
        }
    }
}

/* The cyclic maximum first contributes the full line to the grid's
 * intrinsic width. The resolved cap limits an automatic floor, while an
 * intrinsic floor can still force the track above that cap. */
static void percentage_maximum(sb_view *v) {
    const char html[] =
        "<style>#g{display:grid;width:max-content;background:red;grid-template-rows:60px;"
        "grid-template-columns:minmax(var(--floor,auto),25%) 10px}"
        "#g.word{--floor:min-content}#g.line{--floor:max-content}"
        "#g>div{background:green}</style>"
        "<div id=g><div id=a>aaa bb</div><div id=b></div></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 160));
    const char *classes[] = {"", "word", "line", ""};
    const int widths[] = {10, 15, 30, 10};
    for (int pass = 0; pass < 4; ++pass) {
        if (pass) assert(!sb_document_update(v, named(v, "g"), classes[pass], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            assert(fill(v, "g")->w == 40 * z && fill(v, "a")->w == widths[pass] * z);
            assert(fill(v, "b")->x == widths[pass] * z && fill(v, "b")->w == 10 * z);
        }
    }
}
int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    columns(v);
    rows(v);
    minmax(v);
    intrinsic_caps(v);
    measured_height(v);
    content_range(v);
    percentage_maximum(v);
    fit_columns(v);
    fit_minimum(v);
    implicit_content(v);
    implicit_limits(v);
    automatic_floors(v);
    sb_view_destroy(v);
    puts("intrinsic column and row tracks passed");
    return 0;
}
