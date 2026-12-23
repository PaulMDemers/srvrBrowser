#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ACUTE "\xcc\x81"
#define MAN "\xf0\x9f\x91\xa8"
#define WOMAN "\xf0\x9f\x91\xa9"
#define GIRL "\xf0\x9f\x91\xa7"
#define ZWJ "\xe2\x80\x8d"
#define FAMILY MAN ZWJ WOMAN ZWJ GIRL
#define FLAG "\xf0\x9f\x87\xba\xf0\x9f\x87\xb8"

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int count = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80) ++count;
    return (sb_metrics){count * 5, size, 0};
}
static size_t node_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"node missing");
    return 0;
}
static const sb_command *run_at(const sb_view *v, size_t offset) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->text && c->text_offset != SIZE_MAX &&
            offset >= c->text_offset && offset - c->text_offset < strlen(c->text)) return c;
    }
    assert(!"text run missing");
    return NULL;
}
static void selected(sb_view *v, const char *expected) {
    size_t n = 0;
    const char *s = sb_view_selection(v, &n);
    assert(s && n == strlen(expected) && !memcmp(s, expected, n));
}
static void field_selection(sb_view *v, size_t field, size_t a, size_t b) {
    size_t anchor = SIZE_MAX, focus = SIZE_MAX;
    assert(!sb_view_field_selection(v, field, &anchor, &focus));
    assert(anchor == a && focus == b);
}
int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    const char *html = "<style>html,body,p{margin:0;padding:0}</style>"
                       "<p>e<span>" ACUTE "</span> "
                       MAN "<span>" ZWJ WOMAN "</span>" ZWJ GIRL " " FLAG "</p>"
                       "<input id=field value='e" ACUTE "X'>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 300));
    const char *plain = sb_view_text(v);
    const char *family = strstr(plain, FAMILY), *flag = strstr(plain, FLAG);
    assert(!strncmp(plain, "e" ACUTE, 3) && family && flag);
    size_t f = (size_t)(family - plain), g = (size_t)(flag - plain);
    assert(v->layout.graphemes);
    assert(sb_view_select(v, 1, 3) == -1);
    assert(!sb_view_select(v, 0, 3));
    selected(v, "e" ACUTE);
    assert(sb_view_select(v, f, f + strlen(MAN)) == -1);
    assert(!sb_view_select(v, f, f + strlen(FAMILY)));
    selected(v, FAMILY);
    assert(sb_view_select(v, g, g + 4) == -1);
    assert(!sb_view_select(v, g, g + strlen(FLAG)));
    selected(v, FLAG);
    assert(sb_view_find(v, ACUTE, 0) == 0);
    assert(sb_view_find(v, FAMILY, 0) == 1);
    selected(v, FAMILY);
    const sb_command *mark = run_at(v, 1);
    size_t caret = sb_view_caret_at(v, mark->x + mark->w / 2, mark->y + 1);
    assert(caret == 0 || caret == 3);
    assert(!sb_view_layout(v, 120));
    assert(!sb_view_select(v, 0, 3) && sb_view_select(v, 1, 3) == -1);
    assert(sb_view_find(v, FLAG, 0) == 1);
    selected(v, FLAG);

    size_t field = node_id(v, "field");
    assert(!sb_view_focus(v, field));
    assert(sb_view_field_select(v, 1, 1) == -1);
    assert(!sb_view_field_edit(v, SB_FIELD_END, 0));
    assert(!sb_view_field_edit(v, SB_FIELD_LEFT, 0));
    field_selection(v, field, 3, 3);
    assert(!sb_view_field_edit(v, SB_FIELD_LEFT, 0));
    field_selection(v, field, 0, 0);
    assert(!sb_view_field_edit(v, SB_FIELD_RIGHT, 1));
    field_selection(v, field, 0, 3);
    assert(!sb_view_field_edit(v, SB_FIELD_DELETE, 0));
    assert(!strcmp(sb_view_field_value(v, field), "X"));
    assert(!sb_view_field_preedit(v, FAMILY));
    assert(!strcmp(sb_view_field_value(v, field), "X"));
    assert(!sb_view_field_insert(v, FAMILY));
    assert(!strcmp(sb_view_field_value(v, field), FAMILY "X"));
    assert(!sb_view_field_edit(v, SB_FIELD_BACKSPACE, 0));
    assert(!strcmp(sb_view_field_value(v, field), "X"));
    sb_view_destroy(v);

    v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, "<p>ascii</p>", strlen("<p>ascii</p>")) &&
           !sb_view_layout(v, 100));
    assert(!v->layout.graphemes); /* ASCII uses the existing fast path. */
    assert(!sb_view_select(v, 1, 4));
    selected(v, "sci");
    const char *crlf = "<pre>A&#13;&#10;B</pre>";
    assert(!sb_view_load_html(v, crlf, strlen(crlf)));
    assert(!strcmp(sb_view_text(v), "A\r\nB"));
    assert(sb_view_select(v, 1, 2) == -1 && !sb_view_select(v, 1, 3));
    selected(v, "\r\n");
    sb_view_destroy(v);
    puts("portable grapheme view checks passed");
    return 0;
}
