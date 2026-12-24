#include "core/internal.h"
#include <assert.h>
#include <stdio.h>

struct observed {
    int inputs, changes, calls;
};
static unsigned observer(void *context, const sb_view *view, const sb_event *event) {
    struct observed *o = context;
    ++o->calls;
    assert(view->dispatching);
    assert(sb_view_field_insert((sb_view *)view, "forbidden") == -1);
    assert(sb_view_field_select((sb_view *)view, 0, 0) == -1);
    assert(sb_view_field_preedit((sb_view *)view, NULL) == -1);
    if (event->phase == SB_AT_TARGET) {
        assert(event->target == 1 && !event->cancelable);
        if (event->type == SB_INPUT)
            ++o->inputs;
        if (event->type == SB_CHANGE)
            ++o->changes;
    }
    return 0;
}
/* A small test provider groups U+0301 with the preceding code point. */
static int boundaries(const char *text, size_t n, unsigned char *map) {
    memset(map, 0, n + 1);
    map[0] = 1;
    size_t i = 0;
    while (i < n) {
        size_t step = (unsigned char)text[i] < 0x80 ? 1 : 2;
        if (step > n - i)
            return -1;
        if (i && (unsigned char)text[i] == 0xcc && (unsigned char)text[i + 1] == 0x81)
            map[i] = 0;
        i += step;
        map[i] = 1;
    }
    return 0;
}
static int failing_boundaries(const char *text, size_t n, unsigned char *map) {
    (void)text;
    (void)n;
    (void)map;
    return -1;
}
static sb_metrics integration_measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
typedef struct {
    sb_event_type type;
    size_t target;
} recorded_event;
typedef struct {
    recorded_event events[16];
    size_t count;
} event_log;
static unsigned record_event(void *context, const sb_view *view, const sb_event *event) {
    event_log *log = context;
    (void)view;
    if (event->phase == SB_AT_TARGET) {
        assert(log->count < sizeof(log->events) / sizeof(log->events[0]));
        log->events[log->count++] = (recorded_event){event->type, event->target};
    }
    return 0;
}
static size_t id_node(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    return 0;
}
static void integration(void) {
    static const char html[] = "<style>@media (max-width:300px){#first{display:none}}</style>"
                               "<input id=first value=abc><input id=second value=other>"
                               "<label id=label for=second>Second</label>";
    sb_view *v = sb_view_create(integration_measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 400));
    size_t first = id_node(v, "first"), second = id_node(v, "second"), label = id_node(v, "label");
    assert(first && second && label && v->doc.nodes[label].labeled_control == second);
    event_log log = {0};
    sb_view_set_event_handler(v, record_event, &log);
    assert(!sb_view_focus(v, first));
    assert(!sb_view_field_select(v, 3, 3) && !sb_view_field_insert(v, "X"));
    assert(sb_view_activate(v, label) == 0 && sb_view_focused(v) == second);
    assert(log.count == 4 && log.events[0].type == SB_INPUT && log.events[0].target == first &&
           log.events[1].type == SB_CLICK && log.events[1].target == label &&
           log.events[2].type == SB_CHANGE && log.events[2].target == first &&
           log.events[3].type == SB_CLICK && log.events[3].target == second);
    assert(!sb_view_focus(v, first) && !sb_view_field_insert(v, "Y"));
    assert(!sb_view_field_select(v, 1, 3) && !sb_view_field_preedit(v, "Q") && v->composing);
    char value[SB_FIELD_CAPACITY], preview[SB_FIELD_CAPACITY];
    strcpy(value, sb_view_field_value(v, first));
    strcpy(preview, v->preview.data);
    size_t input_limit = v->limits.input_bytes, memory_limit = v->limits.memory_bytes;
    v->limits.input_bytes = 1;
    assert(sb_view_load_html(v, "<p>replacement</p>", strlen("<p>replacement</p>")) == -1);
    assert(sb_view_focused(v) == first && v->composing && !strcmp(v->preview.data, preview) &&
           !strcmp(sb_view_field_value(v, first), value));
    v->limits.input_bytes = input_limit;
    v->limits.memory_bytes = v->used;
    assert(sb_view_layout(v, 390) == -1);
    assert(sb_view_focused(v) == first && v->composing && !strcmp(v->preview.data, preview) &&
           !strcmp(sb_view_field_value(v, first), value));
    size_t anchor, focus;
    assert(!sb_view_field_selection(v, first, &anchor, &focus) && anchor == 1 && focus == 3);
    v->limits.memory_bytes = memory_limit;
    assert(!sb_view_layout(v, 250));
    assert(!sb_view_focused(v) && !v->composing && !strcmp(sb_view_field_value(v, first), value));
    assert(!sb_view_field_selection(v, first, &anchor, &focus) && anchor == 1 && focus == 3);
    assert(log.events[log.count - 1].type == SB_CHANGE &&
           log.events[log.count - 1].target == first);
    assert(!sb_view_layout(v, 400) && !sb_view_focus(v, first));
    assert(!sb_view_field_preedit(v, "new preview") && v->composing && sb_view_focused(v) == first);
    assert(
        !sb_view_load_html(v, "<input id=fresh value=new>", strlen("<input id=fresh value=new>")));
    size_t fresh = id_node(v, "fresh");
    assert(fresh && !strcmp(sb_view_field_value(v, fresh), "new") && !sb_view_focused(v) &&
           !v->composing);
    sb_view_destroy(v);
}
static void range_geometry(void) {
    const char *html = "<input id=f style='width:40px' value='abé0123456789'>"
                       "<input id=hidden style='display:none' value=x>"
                       "<input id=disabled disabled value=abc>";
    sb_view *v = sb_view_create(integration_measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    size_t f = id_node(v, "f"), hidden = id_node(v, "hidden"), disabled = id_node(v, "disabled");
    int x, y, w, h, caret_x, caret_y, caret_h;
    assert(f && hidden && disabled && !sb_view_focus(v, f));
    assert(!sb_view_field_range_rect(v, disabled, 0, 1, &x, &y, &w, &h) && w == 8 && h > 0);
    assert(!sb_view_field_select(v, 0, 0));
    assert(!sb_view_field_range_rect(v, f, 0, 1, &x, &y, &w, &h) && w == 8 && h > 0);
    int first_x = x;
    assert(!sb_view_field_range_rect(v, f, 0, 0, &x, &y, &w, &h) && x == first_x && w == 1);
    assert(!sb_view_field_cursor(v, &caret_x, &caret_y, &caret_h) && x == caret_x && y == caret_y && h == caret_h);
    assert(sb_view_field_range_rect(v, f, 1, 0, &x, &y, &w, &h) == -1);
    assert(sb_view_field_range_rect(v, f, 2, 3, &x, &y, &w, &h) == -1);
    assert(sb_view_field_range_rect(v, f, 0, 100, &x, &y, &w, &h) == -1);
    assert(sb_view_field_range_rect(v, hidden, 0, 0, &x, &y, &w, &h) == -1);
    assert(sb_view_field_range_rect(v, f, 0, 0, NULL, &y, &w, &h) == -1);
    size_t length = strlen(sb_view_field_value(v, f));
    assert(!sb_view_field_select(v, length, length));
    assert(!sb_view_field_range_rect(v, f, 0, 1, &x, &y, &w, &h) && !w && !h);
    assert(!sb_view_field_range_rect(v, f, length, length, &x, &y, &w, &h) && w == 1 && h > 0);
    assert(!sb_view_field_select(v, 2, 0));
    assert(!sb_view_field_range_rect(v, f, 0, 1, &x, &y, &w, &h));
    size_t anchor, focus;
    assert(!sb_view_field_selection(v, f, &anchor, &focus) && anchor == 2 && focus == 0);
    assert(!sb_view_set_zoom(v, 300));
    assert(!sb_view_field_range_rect(v, f, 0, 0, &x, &y, &w, &h) && w == 3);
    assert(!sb_view_field_preedit(v, "x"));
    assert(sb_view_field_range_rect(v, f, 0, 0, &x, &y, &w, &h) == -1);
    sb_view_destroy(v);
    /* Clip alone allows a child's top margin to collapse. A flow root
     * keeps the margin inside, putting the entire field below the clip. */
    html = "<div style='height:20px;overflow:clip'><input id=partial value=abc></div>"
           "<div style='height:1px;overflow:clip'><input id=clipped value=abc></div>"
           "<div style='height:1px;overflow:clip'><div style='margin-top:20px'><input id=collapsed value=x></div></div>"
           "<div style='height:1px;overflow:clip;display:flow-root'><div style='margin-top:20px'><input id=hidden_clip value=x></div></div>";
    v = sb_view_create(integration_measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    size_t partial = id_node(v, "partial"), clipped = id_node(v, "clipped");
    size_t hidden_clip = id_node(v, "hidden_clip");
    size_t collapsed = id_node(v, "collapsed");
    assert(partial && clipped && collapsed && hidden_clip);
    assert(!sb_view_field_range_rect(v, partial, 0, 1, &x, &y, &w, &h) && w == 8 && h > 0 && h < 20);
    assert(!sb_view_field_range_rect(v, clipped, 0, 1, &x, &y, &w, &h) && w == 0 && h == 0);
    assert(!sb_view_field_range_rect(v, collapsed, 0, 1, &x, &y, &w, &h) && !w && !h);
    assert(sb_view_field_range_rect(v, hidden_clip, 0, 1, &x, &y, &w, &h) == -1);
    sb_view_destroy(v);
}
int main(void) {
    sb_view v = {0};
    sb_node nodes[3] = {{0}};
    sb_field first = {0}, disabled = {0};
    struct observed o = {0};
    nodes[1].tag = "input";
    nodes[1].field = &first;
    nodes[2].tag = "input";
    nodes[2].field = &disabled;
    nodes[2].disabled = true;
    v.doc.nodes = nodes;
    v.doc.count = 3;
    v.focused = 1;
    sb_view_set_event_handler(&v, observer, &o);
    assert(sb_view_field_value(NULL, 1) == NULL && sb_view_field_value(&v, 0) == NULL);
    assert(!strcmp(sb_view_field_value(&v, 1), ""));
    assert(sb_view_field_selection(&v, 3, NULL, NULL) == -1);
    assert(sb_view_field_insert(&v, "a\r\nb") == 0);
    assert(!strcmp(first.data, "ab") && first.anchor == 2 && first.focus == 2 && first.dirty);
    assert(o.inputs == 1);
    assert(sb_view_field_insert(&v, "\r\n") == 0 && o.inputs == 1);
    assert(sb_view_field_select(&v, 2, 0) == 0);
    size_t anchor = 9, focus = 9;
    assert(!sb_view_field_selection(&v, 1, &anchor, &focus) && anchor == 2 && focus == 0);
    assert(!sb_view_field_insert(&v, "ab") && o.inputs == 1 && first.anchor == 2);
    assert(!sb_view_field_edit(&v, SB_FIELD_LEFT, 1));
    assert(first.anchor == 2 && first.focus == 1);
    assert(!sb_view_field_edit(&v, SB_FIELD_LEFT, 0));
    assert(first.anchor == 1 && first.focus == 1);
    assert(!sb_view_field_edit(&v, SB_FIELD_HOME, 0) && first.focus == 0);
    assert(!sb_view_field_edit(&v, SB_FIELD_BACKSPACE, 0) && o.inputs == 1);
    assert(!sb_view_field_edit(&v, SB_FIELD_END, 0) && first.focus == 2);
    assert(!sb_view_field_edit(&v, SB_FIELD_DELETE, 0) && o.inputs == 1);
    assert(!sb_view_field_edit(&v, SB_FIELD_BACKSPACE, 0));
    assert(!strcmp(first.data, "a") && o.inputs == 2);
    assert(!sb_view_field_edit(&v, SB_FIELD_HOME, 0));
    assert(!sb_view_field_edit(&v, SB_FIELD_DELETE, 0));
    assert(!*first.data && o.inputs == 3);
    assert(sb_view_field_edit(&v, (sb_field_action)999, 0) == -1);

    v.boundaries = boundaries;
    assert(!sb_view_field_insert(&v, "\xcc\x81z"));
    assert(!sb_view_field_select(&v, 0, 0));
    assert(!sb_view_field_insert(&v, "e"));
    assert(!strcmp(first.data, "e\xcc\x81z") && first.anchor == 3 && first.focus == 3);
    assert(sb_view_field_select(&v, 1, 1) == -1 && sb_view_field_select(&v, 2, 2) == -1);
    assert(!sb_view_field_edit(&v, SB_FIELD_LEFT, 0) && first.focus == 0);
    assert(!sb_view_field_edit(&v, SB_FIELD_RIGHT, 1) && first.anchor == 0 && first.focus == 3);
    assert(!sb_view_field_edit(&v, SB_FIELD_DELETE, 0) && !strcmp(first.data, "z"));
    assert(first.focus == 0 && first.anchor == 0);

    int before = o.inputs;
    v.boundaries = NULL;
    assert(!sb_view_field_preedit(&v, "\xe6\x97\xa5") && v.composing);
    assert(!strcmp(v.preview.data, "\xe6\x97\xa5z") && !strcmp(first.data, "z") &&
           o.inputs == before);
    assert(sb_view_field_preedit(&v, "\xc0\x80") == -1 && !v.composing && !strcmp(first.data, "z"));
    assert(!sb_view_field_preedit(&v, "x") && v.composing);
    assert(!sb_view_field_select(&v, 1, 1) && !v.composing);
    assert(!sb_view_field_preedit(&v, "x") && v.composing);
    assert(!sb_view_field_edit(&v, SB_FIELD_LEFT, 0) && !v.composing);
    assert(!sb_view_field_preedit(&v, "x") && v.composing);
    assert(!sb_view_field_preedit(&v, NULL) && !v.composing && o.inputs == before);
    assert(!sb_view_field_preedit(&v, "\r\n") && !v.composing);
    assert(!sb_view_field_insert(&v, "x") && o.inputs == before + 1);
    assert(!strcmp(first.data, "xz"));
    assert(sb_view_field_insert(&v, "\xed\xa0\x80") == -1 && !strcmp(first.data, "xz"));
    assert(sb_view_field_insert(&v, "\xe2\x82") == -1 && !strcmp(first.data, "xz"));
    v.boundaries = failing_boundaries;
    assert(sb_view_field_select(&v, 0, 0) == -1 && sb_view_field_insert(&v, "a") == -1);
    v.boundaries = NULL;
    char full[SB_FIELD_CAPACITY];
    memset(full, 'a', sizeof(full) - 1);
    full[sizeof(full) - 1] = 0;
    assert(!sb_view_field_select(&v, 0, 2));
    assert(!sb_view_field_insert(&v, full) && strlen(first.data) == SB_FIELD_CAPACITY - 1);
    before = o.inputs;
    assert(sb_view_field_insert(&v, "b") == -1 && strlen(first.data) == SB_FIELD_CAPACITY - 1 &&
           first.focus == SB_FIELD_CAPACITY - 1 && o.inputs == before);
    assert(sb_view_field_preedit(&v, "b") == -1 && !v.composing);
    assert(!sb_view_field_select(&v, 0, 1));
    assert(!sb_view_field_insert(&v, "\r\n") && strlen(first.data) == SB_FIELD_CAPACITY - 2 &&
           o.inputs == before + 1);
    sb_change_focus(&v, 2);
    assert(o.changes == 1 && !first.dirty);
    assert(sb_view_field_insert(&v, "x") == -1 && sb_view_field_select(&v, 0, 0) == -1 &&
           sb_view_field_edit(&v, SB_FIELD_HOME, 0) == -1);
    assert(!strcmp(sb_view_field_value(&v, 2), ""));
    sb_change_focus(&v, 0);
    assert(o.changes == 1 && o.calls > o.inputs);
    integration();
    range_geometry();
    puts("Field editor tests passed");
    return 0;
}
