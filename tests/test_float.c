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
    assert(!"missing id"); return 0;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    size_t node = by_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_FILL && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static const sb_command *word(const sb_view *v, const char *text) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_TEXT && !strcmp(v->layout.commands[i].text, text))
            return &v->layout.commands[i];
    assert(!"missing word"); return NULL;
}

static void packing(void) {
    const char *html = "<div style='width:100px;height:100px'>"
        "<div id=a style='float:left;width:30px;height:20px;margin:2px;background:red'>A</div>"
        "<div id=b style='float:left;width:40px;height:30px;background:green'>B</div>"
        "<div id=c style='float:right;width:20px;height:40px;background:blue'>C</div>"
        "<div id=d style='float:left;width:40px;height:10px;background:orange'>D</div></div>";
    sb_view *v = page(html, 100);
    const sb_command *a = fill(v, "a"), *b = fill(v, "b"), *c = fill(v, "c"), *d = fill(v, "d");
    assert(a->x == 2 && a->y == 2 && a->w == 30 && a->h == 20);
    assert(b->x == 34 && b->y == 0 && b->w == 40 && b->h == 30);
    assert(c->x == 80 && c->y == 0 && c->w == 20 && c->h == 40);
    assert(d->x == 0 && d->y == 30 && d->w == 40 && d->h == 10);
    const char *s = sb_view_text(v), *pa = strstr(s, "A"), *pb = strstr(s, "B");
    const char *pc = strstr(s, "C"), *pd = strstr(s, "D");
    assert(pa && pb && pc && pd && pa < pb && pb < pc && pc < pd);
    assert(!sb_view_select(v, 0, strlen(s)));
    size_t len; const char *selection = sb_view_selection(v, &len);
    assert(selection && len == strlen(s) && !memcmp(selection, s, len));
    assert(!sb_view_layout(v, 200) && !sb_view_set_zoom(v, 200));
    a = fill(v, "a"); b = fill(v, "b"); c = fill(v, "c"); d = fill(v, "d");
    assert(a->x == 4 && a->y == 4 && b->x == 68 && c->x == 160 && d->y == 60);
    sb_view_destroy(v);
}

static void clear_sides(void) {
    const char *values[] = {"left", "right", "both"};
    const int expected[] = {20, 40, 40};
    for (size_t i = 0; i < 3; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html, "<div style='width:100px;height:80px'>"
            "<div style='float:left;width:20px;height:20px;background:red'></div>"
            "<div style='float:right;width:20px;height:40px;background:blue'></div>"
            "<div id=clear style='clear:%s;width:10px;height:5px;background:green'></div></div>", values[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html, 100);
        assert(fill(v, "clear")->y == expected[i]);
        sb_view_destroy(v);
    }
}

static void text_wrap(void) {
    const char *html = "<div style='width:80px;height:60px;line-height:16px'>"
        "<div style='float:left;width:20px;height:32px;background:red'></div>"
        "<a id=link href='#x'>AA BB CC DD EE FF GG HH II JJ</a></div>";
    sb_view *v = page(html, 80);
    assert(word(v, "AA")->x == 20 && word(v, "AA")->y == 0);
    assert(word(v, "DD")->x == 65 && word(v, "DD")->y == 0);
    assert(word(v, "EE")->x == 20 && word(v, "EE")->y == 16);
    assert(word(v, "HH")->x == 65 && word(v, "HH")->y == 16);
    assert(word(v, "II")->x == 0 && word(v, "II")->y == 32);
    size_t link = by_id(v, "link");
    assert(sb_view_link_at(v, 21, 1) == link && sb_view_link_at(v, 1, 33) == link);
    assert(!strcmp(sb_view_text(v), "AA BB CC DD EE FF GG HH II JJ"));
    sb_view_destroy(v);
}

static void flex_items_ignore_float(void) {
    const char *html = "<div style='display:flex;width:80px;gap:5px'>"
        "<div id=a style='float:right;width:20px;height:20px;background:red'>A</div>"
        "<div id=b style='float:left;clear:both;width:20px;height:20px;background:blue'>B</div></div>";
    sb_view *v = page(html, 80);
    assert(fill(v, "a")->x == 0 && fill(v, "a")->y == 0);
    assert(fill(v, "b")->x == 25 && fill(v, "b")->y == 0);
    sb_view_destroy(v);
}

static void pending_line(void) {
    /* The preceding line is complete when the float is too wide to fit.
     * Neither packing nor relative positioning may move those glyphs. */
    sb_view *v = page("<div style='width:80px;line-height:16px'>ABCDE"
                      "<div id=f style='float:right;position:relative;left:1px;"
                      "width:60px;height:20px;background:red'></div>XY</div>", 80);
    assert(word(v, "ABCDE")->x == 0 && word(v, "ABCDE")->y == 0);
    assert(fill(v, "f")->x == 21 && fill(v, "f")->y == 16);
    assert(word(v, "XY")->x == 0 && word(v, "XY")->y == 16);
    sb_view_destroy(v);
}

static void boundary_cases(void) {
    /* Floats remain in the shared formatting context after a zero-height
     * wrapper; the following sibling's text wraps beside the float. */
    const char *html = "<div style='width:80px;line-height:16px'>"
        "<div><div id=f style='float:left;width:20px;height:32px;background:red'></div></div>"
        "<div>AA BB CC DD EE FF GG HH II</div></div>";
    sb_view *v = page(html, 80);
    assert(fill(v, "f")->y == 0);
    assert(word(v, "AA")->x == 20 && word(v, "AA")->y == 0);
    assert(word(v, "EE")->x == 20 && word(v, "EE")->y == 16);
    assert(word(v, "II")->x == 0 && word(v, "II")->y == 32);
    sb_view_destroy(v);

    /* Overflow establishes a formatting context that contains its float. */
    html = "<div style='width:80px'><div id=box style='overflow:hidden;background:blue'>"
           "<div style='float:left;width:20px;height:32px;background:red'></div></div>"
           "<div id=after style='height:5px;background:green'></div></div>";
    v = page(html, 80);
    assert(fill(v, "box")->h == 32 && fill(v, "after")->y == 32);
    sb_view_destroy(v);

    /* A zero-height float occupies no line-height, even at full width. */
    html = "<div style='width:80px;line-height:16px'>"
           "<div style='float:left;width:80px;height:0'></div>AA</div>";
    v = page(html, 80);
    assert(word(v, "AA")->x == 0 && word(v, "AA")->y == 0);
    sb_view_destroy(v);

    html = "<div style='width:80px;line-height:16px'>"
           "<div style='float:left;width:80px;height:20px;background:red'></div>AA</div>";
    v = page(html, 80);
    assert(word(v, "AA")->x == 0 && word(v, "AA")->y == 20);
    sb_view_destroy(v);

    html = "<div style='width:80px;line-height:16px'>"
           "<div style='float:left;width:60px;height:20px;background:red'></div>ABCDEFGH</div>";
    v = page(html, 80);
    assert(word(v, "ABCDEFGH")->x == 0 && word(v, "ABCDEFGH")->y == 20);
    sb_view_destroy(v);

    html = "<div style='width:80px'><div id=a style='float:inline-start;width:20px;height:20px;"
           "background:red'></div><div id=b style='float:inline-end;width:20px;height:30px;"
           "background:blue'></div><div><div id=clear style='clear:both;width:10px;height:5px;"
           "background:green'></div></div></div>";
    v = page(html, 80);
    assert(fill(v, "a")->x == 0 && fill(v, "b")->x == 60);
    assert(fill(v, "clear")->y == 30);
    sb_view_destroy(v);
}

int main(void) {
    packing(); clear_sides(); text_wrap(); flex_items_ignore_float(); pending_line(); boundary_cases();
    puts("float layout checks passed");
    return 0;
}
