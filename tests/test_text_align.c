#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html, int width) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
    return v;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing id");
    return 0;
}
static const sb_command *text(const sb_view *v, const char *word) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->text && !strcmp(c->text, word)) return c;
    }
    assert(!"missing text");
    return NULL;
}
static void aligned(const char *value, int expected) {
    char html[512];
    int n = snprintf(html, sizeof html,
        "<style>html,body,p{margin:0;padding:0}p{text-align:%s}</style><p>Word</p>", value);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = page(html, 101);
    assert(text(v, "Word")->x == expected);
    sb_view_destroy(v);
}
static void calculated_indent(void) {
    const char *html =
        "<div style='width:200px;--px:3px;text-indent:calc(50% - var(--px))'>"
        "<p style='width:100px;padding:0 10px;text-indent:var(--bad)'>first<br>second</p>"
        "<p style='width:80px;text-indent:inherit'>third</p>"
        "<p style='width:80px;text-indent:calc(25% - 30px)'>fourth</p>"
        "<p style='text-indent:initial'>last</p></div>";
    sb_view *v = page(html, 320);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 320 * z));
        assert(text(v,"first")->x == 57 * z && text(v,"second")->x == 10 * z);
        assert(text(v,"third")->x == 37 * z && text(v,"fourth")->x == -10 * z);
        assert(text(v,"last")->x == 0);
    }
    sb_view_destroy(v);
}
int main(void) {
    calculated_indent();
    aligned("left", 0);
    aligned("start", 0);
    aligned("center", 40); /* floor((101 - 20) / 2) */
    aligned("right", 81);
    aligned("end", 81);
    aligned("invalid", 0);

    const char *cascade = "<style>html,body,p{margin:0;padding:0}"
                          "body{text-align:right}p{text-align:left}"
                          "#outer{text-align:center}#outer{text-align:invalid}"
                          "#inline{text-align:right}</style>"
                          "<p id=outer><span id=inline>Wide</span></p>"
                          "<p id=inherited>Next</p>";
    sb_view *v = page(cascade, 101);
    assert(v->doc.nodes[by_id(v, "outer")].style.text_align == SB_ALIGN_CENTER);
    assert(v->doc.nodes[by_id(v, "inline")].style.text_align == SB_ALIGN_RIGHT);
    assert(text(v, "Wide")->x == 40); /* inline alignment does not move the line */
    assert(text(v, "Next")->x == 0); /* p rule overrides inherited body */
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}body{text-align:right}</style>"
             "<p id=p>Inherit</p>", 100);
    assert(v->doc.nodes[by_id(v, "p")].style.text_align == SB_ALIGN_RIGHT);
    assert(text(v, "Inherit")->x == 65);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}"
             "p{text-align:center;font-size:20px;line-height:20px}</style>"
             "<p><a id=link href='#x'>A BB CCC</a><br>D</p>", 31);
    const sb_command *a = text(v, "A"), *bb = text(v, "BB");
    const sb_command *ccc = text(v, "CCC"), *d = text(v, "D");
    assert(a->x == 5 && bb->x == 15 && a->y == bb->y);
    assert(ccc->x == 8 && ccc->y == a->y + 20);
    assert(d->x == 13 && d->y == ccc->y + 20);
    size_t link = by_id(v, "link");
    assert(sb_view_link_at(v, ccc->x + 1, ccc->y + 1) == link);
    assert(sb_view_link_at(v, ccc->x - 1, ccc->y + 1) == 0);
    assert(!sb_view_select(v, ccc->text_offset, ccc->text_offset + 3));
    assert(sb_view_selection_y(v) == ccc->y);
    assert(sb_view_caret_at(v, ccc->x, ccc->y + 1) == ccc->text_offset);
    assert(!sb_view_layout(v, 51));
    assert(text(v, "A")->x == 5); /* A BB CCC occupies 40px */
    assert(text(v, "D")->x == 23);
    sb_view_destroy(v);

    /* Explicit inherit overrides a prior winning declaration on the child. */
    v = page("<style>html,body,p{margin:0;padding:0}body{text-align:right}"
             "p{text-align:left}#target{text-align:inherit}</style><p id=target>Word</p>", 100);
    assert(v->doc.nodes[by_id(v, "target")].style.text_align == SB_ALIGN_RIGHT);
    assert(text(v, "Word")->x == 80);
    sb_view_destroy(v);

    v = page("<style>html,body,pre{margin:0;padding:0}pre{text-align:center}"
             "</style><pre>One\nTwo</pre>", 100);
    assert(text(v, "One")->x == 42 && text(v, "Two")->x == 42);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}p{text-align:left}"
             "@media(max-width:100px){p{text-align:right}}</style><p>Word</p>", 101);
    unsigned parses = v->parses;
    assert(text(v, "Word")->x == 0);
    assert(!sb_view_layout(v, 100));
    assert(v->parses == parses && text(v, "Word")->x == 80);
    assert(!sb_view_layout(v, 101));
    assert(v->parses == parses && text(v, "Word")->x == 0);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}p{text-align:right}</style>"
             "<p>Overlongword</p>", 20);
    assert(text(v, "Overlongword")->x == 0);
    sb_view_destroy(v);

    v = page("<style>html,body,p{margin:0;padding:0}p{text-align:center}</style>"
             "<p><input id=check type=checkbox></p>", 100);
    int x, y, w, h;
    size_t check = by_id(v, "check");
    assert(!sb_view_control_box(v, check, &x, &y, &w, &h));
    assert(w == 18 && h == 18 && x == 41);
    assert(sb_view_target_at(v, x + 1, y + 1) == check);
    sb_view_destroy(v);

    v = page("<p style='width:50px;text-indent:20px;text-align-last:right'>"
             "<a href='#x'>aa bb cc</a></p>", 100);
    a = text(v, "aa"); bb = text(v, "bb"); ccc = text(v, "cc");
    assert(a->x == 20 && bb->x == 35 && a->y == bb->y);
    assert(ccc->x == 40 && ccc->y == a->y + 16);
    assert(sb_view_link_at(v, ccc->x + 1, ccc->y + 1) == ccc->link);
    assert(!sb_view_select(v, 0, 8) && !strcmp(sb_view_text(v), "aa bb cc"));
    sb_view_destroy(v);

    v = page("<p style='width:35px;text-align:right;text-align-last:left'>"
             "a bb ccc<br>d</p>", 100);
    assert(text(v, "a")->x == 15 && text(v, "bb")->x == 25);
    assert(text(v, "ccc")->x == 0 && text(v, "d")->x == 0);
    sb_view_destroy(v);

    v = page("<p style='width:40px;text-indent:50%'>aa<br>bb</p>", 100);
    assert(text(v, "aa")->x == 20 && text(v, "bb")->x == 0);
    sb_view_destroy(v);
    v = page("<p style='text-indent:-10px'>abc</p>", 100);
    assert(text(v, "abc")->x == -10);
    assert(!sb_view_set_zoom(v, 150) && text(v, "abc")->x == -15);
    sb_view_destroy(v);
    v = page("<p style='text-indent:-10px'><a id=negative href='#x'>abcd</a></p>", 100);
    const sb_command *negative = text(v, "abcd");
    assert(negative->x == -10 && negative->w == 20 && !negative->fully_clipped);
    link = by_id(v, "negative");
    assert(sb_view_link_at(v, 0, negative->y + 1) == link &&
           sb_view_link_at(v, 9, negative->y + 1) == link &&
           sb_view_link_at(v, 10, negative->y + 1) == 0 &&
           sb_view_link_at(v, -1, negative->y + 1) == 0);
    assert(!sb_view_select(v, 0, 4) && sb_view_selection_y(v) == negative->y);
    sb_view_destroy(v);
    v = page("<p style='margin-left:20px;text-indent:-10px'>"
             "<a id=overhang href='#x'>abcd</a></p>", 100);
    negative = text(v, "abcd");
    link = by_id(v, "overhang");
    assert(negative->x == 10 && sb_view_link_at(v, 10, negative->y + 1) == link &&
           sb_view_link_at(v, 29, negative->y + 1) == link &&
           sb_view_link_at(v, 9, negative->y + 1) == 0);
    sb_view_destroy(v);
    v = page("<p style='margin-left:20px;border:2px solid red;overflow:hidden;"
             "text-indent:-10px'><a id=clipped href='#x'>abcd</a></p>", 100);
    negative = text(v, "abcd");
    assert(negative->x == 12 && negative->w == 20);
    link = by_id(v, "clipped");
    assert(sb_view_link_at(v, 21, negative->y + 1) == 0 &&
           sb_view_link_at(v, 22, negative->y + 1) == link &&
           sb_view_link_at(v, 31, negative->y + 1) == link);
    sb_view_destroy(v);
    v = page("<div style='margin-left:20px;overflow:hidden'><p style='text-indent:-10px'>"
             "<a id=ancestorclip href='#x'>abcd</a></p></div>", 100);
    negative = text(v, "abcd");
    link = by_id(v, "ancestorclip");
    assert(negative->x == 10 && sb_view_link_at(v, 19, negative->y + 1) == 0 &&
           sb_view_link_at(v, 20, negative->y + 1) == link);
    sb_view_destroy(v);

    v = page("<div style='text-indent:10px'><p>A</p>B</div>", 100);
    assert(text(v, "A")->x == 10 && text(v, "B")->x == 0);
    sb_view_destroy(v);
    v = page("<p style='text-indent:10px'><br>after</p>", 100);
    assert(text(v, "after")->x == 0 && text(v, "after")->y == 16);
    sb_view_destroy(v);
    v = page("<p style='width:20px;text-indent:10px;text-align:right'>longword</p>", 100);
    assert(text(v, "longword")->x == 10);
    sb_view_destroy(v);
    puts("text alignment checks passed");
    return 0;
}
