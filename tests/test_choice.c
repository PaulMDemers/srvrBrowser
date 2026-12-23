#include "core/internal.h"
#include <assert.h>
#include <stdio.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
typedef struct {
    sb_event_type type;
    size_t target, current;
    sb_event_phase phase;
} record;
typedef struct {
    record events[64];
    size_t count, cancel;
} logbook;
static unsigned observe(void *context, const sb_view *v, const sb_event *e) {
    logbook *log = context;
    assert(log->count < sizeof(log->events) / sizeof(log->events[0]));
    log->events[log->count++] = (record){e->type, e->target, e->current_target, e->phase};
    assert(sb_view_choose((sb_view *)v, 3, 2) == -1);
    if (e->type == SB_CLICK && e->phase == SB_AT_TARGET && e->target == log->cancel)
        return SB_PREVENT_DEFAULT;
    return 0;
}
static void verify_events(logbook *log, sb_event_type type, size_t target, size_t start) {
    const size_t nodes[] = {0, 1, target, 1, 0};
    const sb_event_phase phases[] = {SB_CAPTURE, SB_CAPTURE, SB_AT_TARGET, SB_BUBBLE, SB_BUBBLE};
    assert(log->count >= start + 5);
    for (size_t i = 0; i < 5; ++i)
        assert(log->events[start + i].type == type && log->events[start + i].target == target &&
               log->events[start + i].current == nodes[i] &&
               log->events[start + i].phase == phases[i]);
}
static void synthetic(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    sb_node nodes[10] = {{0}};
    sb_choice choice = {
        .count = 3,
        .selected = 0,
        .options = {{"One", "1", false}, {"Reserved", "2", true}, {"Two", "two", false}}};
    sb_choice disabled = {.count = 1, .selected = 0, .options = {{"Only", "x", false}}};
    sb_choice empty = {.count = 0, .selected = SIZE_MAX};
    sb_choice hidden = {.count = 1, .selected = 0, .options = {{"Hidden", "h", false}}};
    sb_field field = {0};
    nodes[0].tag = "html";
    nodes[1].tag = "body";
    for (size_t i = 2; i < 10; ++i)
        nodes[i].parent = 1;
    nodes[2].tag = "a";
    nodes[2].href = "#end";
    nodes[3].tag = "select";
    nodes[3].choice = &choice;
    nodes[4].tag = "label";
    nodes[4].labeled_control = 3;
    nodes[5].tag = "select";
    nodes[5].choice = &disabled;
    nodes[5].disabled = true;
    nodes[6].tag = "select";
    nodes[6].choice = &empty;
    nodes[7].tag = "input";
    nodes[7].checkbox = true;
    nodes[8].tag = "input";
    nodes[8].field = &field;
    nodes[9].tag = "select";
    nodes[9].choice = &hidden;
    sb_command commands[] = {
        {.op = SB_PUSH_CLIP, .x = 0, .y = 0, .w = 300, .h = 200, .node = 0},
        {.op = SB_TEXT, .x = 5, .y = 5, .w = 20, .h = 12, .node = 2, .text = "link"},
        {.op = SB_CHOICE, .x = 5, .y = 25, .w = 100, .h = 20, .node = 3},
        {.op = SB_TEXT, .x = 110, .y = 25, .w = 40, .h = 20, .node = 4, .text = "label"},
        {.op = SB_CHOICE, .x = 5, .y = 50, .w = 100, .h = 20, .node = 5},
        {.op = SB_CHOICE, .x = 5, .y = 75, .w = 100, .h = 20, .node = 6},
        {.op = SB_CHECKBOX, .x = 5, .y = 100, .w = 16, .h = 16, .node = 7},
        {.op = SB_FIELD, .x = 5, .y = 125, .w = 100, .h = 20, .node = 8, .font_size = 16},
        {.op = SB_POP_CLIP, .node = 0}};
    v->doc.nodes = nodes;
    v->doc.count = 10;
    v->layout = (sb_layout){.arena.view = v,
                            .commands = commands,
                            .count = sizeof(commands) / sizeof(commands[0]),
                            .width = 300,
                            .height = 200,
                            .zoom = 100};
    assert(!sb_index_interactions(&v->layout, &v->doc));
    assert(sb_view_option_count(v, 2) == SIZE_MAX && sb_view_selected_index(v, 2) == SIZE_MAX);
    assert(sb_view_option_count(v, 3) == 3 && sb_view_selected_index(v, 3) == 0);
    assert(sb_view_option_count(v, 6) == 0 && sb_view_selected_index(v, 6) == SIZE_MAX);
    assert(!strcmp(sb_view_option_label(v, 3, 2), "Two") &&
           !strcmp(sb_view_option_value(v, 3, 2), "two"));
    assert(sb_view_option_disabled(v, 3, 1) == 1 && sb_view_option_disabled(v, 3, 2) == 0);
    assert(!sb_view_option_label(v, 3, 3) && !sb_view_option_value(v, 3, 3) &&
           sb_view_option_disabled(v, 3, 3) == -1);
    int x, y, w, h;
    assert(!sb_view_control_box(v, 3, &x, &y, &w, &h) && x == 5 && y == 25 && w == 100 && h == 20);
    assert(!sb_view_control_box(v, 5, &x, &y, &w, &h)); /* disabled but visible */
    assert(sb_view_control_box(v, 9, &x, &y, &w, &h) == -1 &&
           sb_view_control_box(v, 2, &x, &y, &w, &h) == -1);
    assert(sb_view_target_at(v, 10, 30) == 3 && sb_view_target_at(v, 115, 30) == 4);
    assert(sb_view_target_at(v, 10, 55) == 0 && sb_view_target_at(v, 10, 80) == 6);
    assert(sb_view_focus_next(v, 0) == 2 && sb_view_focus_next(v, 0) == 3);
    assert(sb_view_focus_next(v, 0) == 6 && sb_view_focus_next(v, 0) == 7 &&
           sb_view_focus_next(v, 0) == 8);
    assert(sb_view_focus_next(v, 1) == 7 && sb_view_focus_next(v, 1) == 6);
    logbook log = {0};
    sb_view_set_event_handler(v, observe, &log);
    assert(sb_view_activate(v, 3) == 2 && sb_view_focused(v) == 3);
    verify_events(&log, SB_CLICK, 3, 0);
    size_t start = log.count;
    assert(!sb_view_choose(v, 3, 0) && log.count == start);
    assert(sb_view_choose(v, 3, 1) == -1 && sb_view_choose(v, 3, 3) == -1 &&
           sb_view_choose(v, 5, 0) == -1 && sb_view_choose(v, 6, 0) == -1 &&
           sb_view_choose(v, 9, 0) == -1);
    assert(sb_view_choose(v, 3, 2) == 0 && choice.selected == 2);
    verify_events(&log, SB_INPUT, 3, start);
    verify_events(&log, SB_CHANGE, 3, start + 5);
    log.cancel = 4;
    start = log.count;
    assert(sb_view_activate(v, 4) == 0 && log.count == start + 5);
    assert(sb_view_focused(v) == 3 && choice.selected == 2);
    log.cancel = 3;
    start = log.count;
    assert(sb_view_activate(v, 3) == 0 && log.count == start + 5);
    log.cancel = 0;
    start = log.count;
    assert(sb_view_activate(v, 4) == 2 && log.count == start + 10);
    verify_events(&log, SB_CLICK, 4, start);
    verify_events(&log, SB_CLICK, 3, start + 5);
    assert(sb_view_activate(v, 6) == 2 && sb_view_focused(v) == 6); /* empty remains focusable */
    sb_view_destroy(v);
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    return 0;
}
static void actual_document(void) {
    const char html[] =
        "<style>@media (max-width:300px){#pick{display:none}}</style>"
        "<a id=before href='#end'>Before</a>"
        "<label id=label for=pick>Pick</label>"
        "<select id=pick><option value=a>Apple</option><option disabled value=b>Berry</option>"
        "<option value=c>Cherry</option></select>"
        "<select id=empty></select><select id=disabled disabled><option>Locked</option></select>"
        "<input id=field><a id=after href='#end'>After</a><p id=end>End</p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 400));
    size_t pick = by_id(v, "pick"), label = by_id(v, "label"), empty = by_id(v, "empty");
    size_t disabled = by_id(v, "disabled"), field = by_id(v, "field"), before = by_id(v, "before");
    size_t after = by_id(v, "after");
    assert(pick && label && empty && disabled && field && before && after);
    assert(sb_view_option_count(v, pick) == 3 && sb_view_selected_index(v, pick) == 0);
    assert(!strcmp(sb_view_option_label(v, pick, 2), "Cherry") &&
           !strcmp(sb_view_option_value(v, pick, 2), "c"));
    int x, y, w, h;
    assert(!sb_view_control_box(v, pick, &x, &y, &w, &h) && w > 0 && h > 0);
    assert(sb_view_target_at(v, x + w / 2, y + h / 2) == pick);
    assert(!sb_view_control_box(v, disabled, &x, &y, &w, &h));
    assert(sb_view_focus_next(v, 0) == before && sb_view_focus_next(v, 0) == pick &&
           sb_view_focus_next(v, 0) == empty && sb_view_focus_next(v, 0) == field &&
           sb_view_focus_next(v, 0) == after);
    assert(sb_view_activate(v, label) == 2 && sb_view_focused(v) == pick);
    assert(sb_view_choose(v, pick, 1) == -1 && !sb_view_choose(v, pick, 2));
    assert(!sb_view_layout(v, 250) && !sb_view_focused(v));
    assert(sb_view_selected_index(v, pick) == 2 && sb_view_choose(v, pick, 0) == -1 &&
           sb_view_control_box(v, pick, &x, &y, &w, &h) == -1);
    assert(!sb_view_layout(v, 400) && sb_view_selected_index(v, pick) == 2 &&
           !sb_view_control_box(v, pick, &x, &y, &w, &h));
    assert(sb_view_activate(v, pick) == 2 && sb_view_focused(v) == pick);
    sb_view_destroy(v);
}
int main(void) {
    synthetic();
    actual_document();
    puts("Choice tests passed");
    return 0;
}
