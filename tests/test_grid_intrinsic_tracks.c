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

int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    columns(v);
    rows(v);
    minmax(v);
    intrinsic_caps(v);
    measured_height(v);
    content_range(v);
    sb_view_destroy(v);
    puts("intrinsic column and row tracks passed");
    return 0;
}
