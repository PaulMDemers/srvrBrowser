#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    (void)size;
    return (sb_metrics){.width = (int)strlen(text) * 8, .ascent = 12, .descent = 4};
}
static size_t id(const sb_view *v, const char *name) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, name)) return i;
    assert(!"missing list item");
    return 0;
}
static const sb_command *marker(const sb_view *v, const char *name) {
    size_t item = id(v, name);
    const sb_command *result = NULL;
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->node == item && c->text_offset == SIZE_MAX) {
            assert(!result);
            result = c;
        }
    }
    return result;
}
static void has_marker(const sb_view *v, const char *name, const char *expected) {
    const sb_command *m = marker(v, name);
    assert(m && !strcmp(m->text, expected));
}
static const sb_command *word(const sb_view *v, const char *text) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->text_offset != SIZE_MAX && !strcmp(c->text, text)) return c;
    }
    assert(!"missing item text");
    return NULL;
}
static void load(sb_view *v, const char *html, int width) {
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, width));
}
static void numbered(sb_view *v) {
    const char *html = "<ol start='-2'><li id=a>alpha<li id=b value='0'>beta"
                       "<li id=c>gamma<li id=d value='2147483647'>delta"
                       "<li id=e>epsilon</ol>"
                       "<ol reversed start='-2147483648'><li id=f>phi<li id=g>gee"
                       "<li id=h value=0>aitch<li id=i>eye</ol>"
                       "<ul><li id=u>unordered</ul>";
    load(v, html, 400);
    has_marker(v, "a", "-2.");
    has_marker(v, "b", "0.");
    has_marker(v, "c", "1.");
    has_marker(v, "d", "2147483647.");
    has_marker(v, "e", "2147483648.");
    has_marker(v, "f", "-2147483648.");
    has_marker(v, "g", "-2147483649.");
    has_marker(v, "h", "0.");
    has_marker(v, "i", "-1.");
    has_marker(v, "u", "-");
    const sb_command *wide = marker(v, "d"), *a = marker(v, "a");
    const sb_command *alpha = word(v, "alpha"), *delta = word(v, "delta");
    assert(alpha->x == delta->x && alpha->x - (wide->x + wide->w) == 5 &&
           alpha->x - (a->x + a->w) == 5);
    assert(wide->w == (int)strlen("2147483648.") * 8);
    const char *plain = sb_view_text(v);
    assert(strstr(plain, "alpha") && strstr(plain, "epsilon") && !strstr(plain, "2147483648"));
    assert(!sb_view_select(v, 0, strlen(plain)));
    size_t length = 0;
    const char *selected = sb_view_selection(v, &length);
    assert(selected && length == strlen(plain) && !memcmp(selected, plain, length));
}
static void nested_and_visible(sb_view *v) {
    const char *html = "<style>@media (max-width:300px){.gone{display:none}}</style>"
        "<ol reversed><li id=one>first<li id=two class=gone>second"
        "<li id=three>third<ol start=8><li id=inner>inside<li id=inner2>deeper</ol>"
        "<li id=four>fourth<li id=inline style='display:inline'>inline"
        "<section><li id=indirect>indirect</li></section></ol>";
    load(v, html, 400);
    has_marker(v, "one", "4.");
    has_marker(v, "two", "3.");
    has_marker(v, "three", "2.");
    has_marker(v, "four", "1.");
    has_marker(v, "inner", "8.");
    has_marker(v, "inner2", "9.");
    assert(!marker(v, "inline") && !marker(v, "indirect"));
    uint64_t parses = v->parses;
    assert(!sb_view_layout(v, 250) && v->parses == parses);
    has_marker(v, "one", "3.");
    assert(!marker(v, "two"));
    has_marker(v, "three", "2.");
    has_marker(v, "four", "1.");
    has_marker(v, "inner", "8.");
    assert(!sb_view_layout(v, 400) && v->parses == parses);
    has_marker(v, "one", "4.");
    has_marker(v, "two", "3.");
}
int main(void) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view);
    numbered(view);
    nested_and_visible(view);
    sb_view_destroy(view);
    puts("List numbering tests passed");
    return 0;
}
