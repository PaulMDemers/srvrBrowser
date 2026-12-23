#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sb_view *view;
    sb_event events[128];
    size_t count, cancel_target, stop_target;
    sb_event_type cancel_type, stop_type;
    int checked_reentry;
} logbook;
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    logbook *log = context;
    assert(view == log->view && log->count < sizeof(log->events) / sizeof(log->events[0]));
    log->events[log->count++] = *event;
    if (!log->checked_reentry) {
        log->checked_reentry = 1;
        assert(sb_view_activate(log->view, event->target) == -1);
        assert(sb_view_press_button(log->view, 0) == -1);
        assert(sb_view_focus(log->view, 0) == -1);
        assert(sb_view_layout(log->view, 201) == -1);
        assert(sb_view_load_html(log->view, "", 0) == -1);
    }
    if (event->type == log->cancel_type && event->current_target == log->cancel_target)
        return SB_PREVENT_DEFAULT;
    if (event->type == log->stop_type && event->current_target == log->stop_target)
        return SB_STOP_PROPAGATION;
    return 0;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing id");
    return 0;
}
static int seen(const logbook *log, sb_event_type type, sb_event_phase phase, size_t current,
                size_t target, size_t submitter) {
    for (size_t i = 0; i < log->count; ++i) {
        const sb_event *e = &log->events[i];
        if (e->type == type && e->phase == phase && e->current_target == current &&
            e->target == target && e->submitter == submitter && e->cancelable)
            return 1;
    }
    return 0;
}
static size_t assert_event_sequence(const logbook *log, size_t offset, sb_event_type type,
                                    size_t target, size_t submitter) {
    size_t path[130], count = 0, node = target;
    while (node) {
        node = log->view->doc.nodes[node].parent;
        path[count++] = node;
    }
    for (size_t i = count; i > 0; --i) {
        const sb_event *e = &log->events[offset++];
        assert(e->type == type && e->target == target && e->current_target == path[i - 1]);
        assert(e->phase == SB_CAPTURE && e->submitter == submitter && e->cancelable);
    }
    {
        const sb_event *e = &log->events[offset++];
        assert(e->type == type && e->target == target && e->current_target == target);
        assert(e->phase == SB_AT_TARGET && e->submitter == submitter && e->cancelable);
    }
    for (size_t i = 0; i < count; ++i) {
        const sb_event *e = &log->events[offset++];
        assert(e->type == type && e->target == target && e->current_target == path[i]);
        assert(e->phase == SB_BUBBLE && e->submitter == submitter && e->cancelable);
    }
    return offset;
}
static void reset(logbook *log) {
    log->count = 0;
    log->cancel_target = log->stop_target = SIZE_MAX;
}
int main(void) {
    const char *html =
        "<form id=f><div id=parent><input id=field name=q>"
        "<label id=label for=send>Send label</label><button id=send name=go value=yes>Send</button>"
        "<button id=disabled disabled>Disabled</button><button id=next>Next</button>"
        "</div></form><button id=outside>Outside</button>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    logbook log = {.view = v};
    size_t form, parent, field, label, send, disabled, next, outside;
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    form = by_id(v, "f");
    parent = by_id(v, "parent");
    field = by_id(v, "field");
    label = by_id(v, "label");
    send = by_id(v, "send");
    disabled = by_id(v, "disabled");
    next = by_id(v, "next");
    outside = by_id(v, "outside");
    assert(sb_view_default_button(v, field) == send);
    assert(sb_view_submitter(v, label) == send && sb_view_submitter(v, send) == send);
    assert(sb_view_focus_next(v, 0) == field && sb_view_focus_next(v, 0) == send);
    assert(sb_view_focus_next(v, 0) == next && sb_view_focus_next(v, 0) == outside);
    assert(sb_view_focus(v, disabled) == -1 && sb_view_activate(v, disabled) == -1 &&
           sb_view_press_button(v, disabled) == -1);
    sb_view_set_event_handler(v, observe, &log);
    reset(&log);
    assert(sb_view_activate(v, send) == SB_SUBMIT_FORM);
    assert(log.checked_reentry);
    size_t offset = assert_event_sequence(&log, 0, SB_CLICK, send, 0);
    offset = assert_event_sequence(&log, offset, SB_SUBMIT, form, send);
    assert(offset == log.count);
    assert(seen(&log, SB_CLICK, SB_CAPTURE, form, send, 0));
    assert(seen(&log, SB_CLICK, SB_CAPTURE, parent, send, 0));
    assert(seen(&log, SB_CLICK, SB_AT_TARGET, send, send, 0));
    assert(seen(&log, SB_CLICK, SB_BUBBLE, parent, send, 0));
    assert(seen(&log, SB_CLICK, SB_BUBBLE, form, send, 0));
    assert(seen(&log, SB_SUBMIT, SB_CAPTURE, 0, form, send));
    assert(seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, send));
    assert(seen(&log, SB_SUBMIT, SB_BUBBLE, 0, form, send));
    reset(&log);
    log.cancel_type = SB_CLICK;
    log.cancel_target = form;
    assert(sb_view_activate(v, send) == SB_HANDLED);
    assert(seen(&log, SB_CLICK, SB_AT_TARGET, send, send, 0));
    assert(!seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, send));
    reset(&log);
    log.cancel_type = SB_SUBMIT;
    log.cancel_target = form;
    assert(sb_view_activate(v, send) == SB_HANDLED);
    assert(seen(&log, SB_CLICK, SB_AT_TARGET, send, send, 0));
    assert(seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, send));
    reset(&log);
    log.stop_type = SB_CLICK;
    log.stop_target = send;
    assert(sb_view_activate(v, send) == SB_SUBMIT_FORM);
    assert(!seen(&log, SB_CLICK, SB_BUBBLE, parent, send, 0));
    assert(seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, send));
    reset(&log);
    assert(sb_view_activate(v, label) == SB_SUBMIT_FORM);
    assert(seen(&log, SB_CLICK, SB_AT_TARGET, label, label, 0));
    assert(seen(&log, SB_CLICK, SB_AT_TARGET, send, send, 0));
    assert(seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, send));
    reset(&log);
    log.cancel_type = SB_CLICK;
    log.cancel_target = label;
    assert(sb_view_activate(v, label) == SB_HANDLED);
    assert(!seen(&log, SB_CLICK, SB_AT_TARGET, send, send, 0));
    assert(!seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, send));
    reset(&log);
    assert(sb_view_activate(v, outside) == SB_HANDLED);
    assert(seen(&log, SB_CLICK, SB_AT_TARGET, outside, outside, 0));
    assert(!seen(&log, SB_SUBMIT, SB_AT_TARGET, form, form, outside));
    assert(!sb_view_focus(v, send) && !sb_view_press_button(v, send) && v->pressed_button == send);
    assert(!sb_view_layout(v, 201) && !v->pressed_button);
    assert(!sb_view_press_button(v, send) && !sb_view_focus(v, field) && !v->pressed_button);
    assert(!sb_view_press_button(v, send));
    const char *disabled_first =
        "<form><input id=field><button disabled>First</button><button id=next>Next</button></form>";
    assert(!sb_view_load_html(v, disabled_first, strlen(disabled_first)) && !v->pressed_button);
    field = by_id(v, "field");
    next = by_id(v, "next");
    assert(!sb_view_default_button(v, field));
    assert(sb_view_focus_y(v, next) >= 0);
    const char *hidden_first =
        "<form><input id=field><button style='display:none'>First</button><button "
        "id=next>Next</button></form>";
    assert(!sb_view_load_html(v, hidden_first, strlen(hidden_first)));
    field = by_id(v, "field");
    next = by_id(v, "next");
    assert(!sb_view_default_button(v, field) && sb_view_focus_y(v, next) >= 0);
    sb_view_destroy(v);
    puts("submit events passed");
    return 0;
}
