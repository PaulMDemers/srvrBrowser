#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { unsigned input, change, invalid, submit; } trace;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    trace *t = context;
    (void)view;
    if (event->phase != SB_AT_TARGET) return 0;
    if (event->type == SB_INPUT) ++t->input;
    else if (event->type == SB_CHANGE) ++t->change;
    else if (event->type == SB_INVALID) ++t->invalid;
    else if (event->type == SB_SUBMIT) ++t->submit;
    return 0;
}
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static size_t id(const sb_view *v, const char *name) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (v->doc.nodes[i].id && !strcmp(v->doc.nodes[i].id, name)) return i;
    assert(0);
    return 0;
}
static sb_ax_node ax(const sb_view *v, size_t target) {
    sb_ax_node node;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        assert(!sb_view_ax_at(v, i, &node));
        if (node.handle.node == target) return node;
    }
    assert(0);
    return (sb_ax_node){0};
}
int main(void) {
    const char *html = "<form method=post action='/save'>"
        "<input id=ro name=station value='North' readonly required>"
        "<input id=empty name=empty readonly required>"
        "<input id=check type=checkbox name=flag readonly required>"
        "<select id=choice name=choice readonly required><option value=''>Choose</option>"
        "<option value=ok>OK</option></select>"
        "<input id=normal name=edit value='Here'><button id=send>Send</button></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 640));
    size_t ro = id(v, "ro"), empty = id(v, "empty"), check = id(v, "check");
    size_t choice = id(v, "choice"), normal = id(v, "normal"), send = id(v, "send");
    assert(sb_view_field_readonly(v, ro) == 1 && sb_view_field_readonly(v, empty) == 1);
    assert(!sb_view_field_readonly(v, check) && !sb_view_field_readonly(v, normal) &&
           !sb_view_field_readonly(v, 0) && !sb_view_field_readonly(NULL, ro));
    assert(sb_view_required(v, empty) && !sb_view_value_missing(v, empty));
    assert(sb_view_required(v, check) && !sb_view_value_missing(v, check));
    assert(sb_view_required(v, choice) && sb_view_value_missing(v, choice));
    trace t = {0};
    sb_view_set_event_handler(v, observe, &t);
    assert(!sb_view_ax_prepare(v));
    sb_ax_node node = ax(v, ro);
    assert(node.role == SB_AX_FIELD && node.enabled && node.actions == SB_AX_FOCUS);
    assert(!sb_view_ax_focus(v, node.handle) && sb_view_focused(v) == ro);
    assert(sb_view_ax_set_text(v, node.handle, "changed") == -1);
    assert(!sb_view_field_select(v, 4, 1));
    size_t anchor, focus;
    assert(sb_view_field_insert(v, "x") == -1 && sb_view_field_preedit(v, "x") == -1);
    assert(sb_view_field_edit(v, SB_FIELD_BACKSPACE, 0) == -1);
    assert(sb_view_field_edit(v, SB_FIELD_DELETE, 0) == -1);
    assert(!sb_view_field_selection(v, ro, &anchor, &focus) && anchor == 4 && focus == 1);
    assert(!strcmp(sb_view_field_value(v, ro), "North") && !v->composing && !t.input && !t.change);
    assert(!sb_view_field_preedit(v, NULL));
    assert(!sb_view_field_edit(v, SB_FIELD_HOME, 0));
    assert(!sb_view_field_edit(v, SB_FIELD_RIGHT, 1));
    assert(!sb_view_field_selection(v, ro, &anchor, &focus) && anchor == 0 && focus == 1);
    int x, y, w, h;
    assert(!sb_view_control_box(v, ro, &x, &y, &w, &h));
    assert(!sb_view_field_point(v, ro, x + 6, 0));
    assert(!strcmp(sb_view_field_value(v, ro), "North"));
    assert(!sb_view_choose(v, choice, 1));
    assert(sb_view_activate(v, check) == SB_HANDLED && sb_view_checked(v, check) == 1);
    assert(!sb_view_value_missing(v, check) && !sb_view_value_missing(v, choice));
    sb_form_data data;
    char encoded[256];
    assert(!sb_view_encode_form(v, send, &data, encoded, sizeof encoded));
    assert(strstr(encoded, "station=North") && strstr(encoded, "empty=") && strstr(encoded, "flag=on"));
    assert(sb_view_activate(v, send) == SB_SUBMIT_FORM && !t.invalid && t.submit == 1);
    assert(!sb_view_focus(v, normal) && !sb_view_field_insert(v, "!"));
    assert(strcmp(sb_view_field_value(v, normal), "Here") && t.input > 0);
    sb_view_destroy(v);
    puts("readonly tests passed");
    return 0;
}
