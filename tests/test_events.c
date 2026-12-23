#include "core/internal.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
    size_t target, stop, cancel, count;
    sb_event events[80];
    int checked[80];
} trace;

static unsigned observe(void *context, const sb_view *v, const sb_event *event) {
    trace *log = context;
    assert(log->count < 80);
    log->events[log->count] = *event;
    log->checked[log->count++] = sb_view_checked(v, event->target);
    assert(sb_view_element_tag(v, event->current_target));
    assert(event->cancelable == (event->type == SB_CLICK));
    if (event->type != SB_CLICK) return SB_PREVENT_DEFAULT; /* ignored */
    if (event->target == log->target && event->current_target == log->cancel)
        return SB_PREVENT_DEFAULT;
    if (log->stop && event->current_target == log->stop) return SB_STOP_PROPAGATION;
    return 0;
}

static void check_path(const sb_view *v, const trace *log, size_t offset, sb_event_type type, size_t target,
                       int state, int cancelled) {
    const char *tags[] = {"html", "body", "form", type == SB_CLICK && state < 0 ? "label" : "input",
                          "form", "body", "html"};
    for (size_t i = 0; i < 7; ++i) {
        const sb_event *e = &log->events[offset + i];
        assert(e->target == target && e->type == type);
        assert(e->phase == (i < 3 ? SB_CAPTURE : i == 3 ? SB_AT_TARGET : SB_BUBBLE));
        assert(e->default_prevented == (cancelled && i > 3));
        assert(log->checked[offset + i] == state);
        if (i == 3) assert(e->current_target == e->target);
        else assert(e->current_target == log->events[offset + 6 - i].current_target);
        assert(!strcmp(sb_view_element_tag(v, e->current_target), tags[i]));
    }
}

static sb_metrics measure(void *unused, int size, const char *text) {
    (void)unused;
    return (sb_metrics){(int)strlen(text) * 7, size, 4};
}

static size_t hit(sb_view *v, const char *word) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && !strcmp(c->text, word))
            return sb_view_target_at(v, c->x, c->y);
    }
    assert(0);
    return 0;
}

static unsigned nested(void *context, const sb_view *view, const sb_event *event) {
    sb_view *v = context;
    assert(v == view);
    assert(sb_view_activate(v, event->target) == -1);
    assert(sb_view_focus(v, 0) == -1);
    assert(sb_view_load_html(v, "new", 3) == -1);
    assert(sb_view_layout(v, 80) == -1);
    return 0;
}

int main(void) {
    const char *html =
        "<style>@media (max-width:300px) { #light {display:none} }</style>"
        "<form id=kit><label id=caption for=light><span>Lamp</span></label>"
        "<input id=light type=checkbox><label><input type=checkbox disabled> Locked</label>"
        "<label><input id=coat type=checkbox checked> Coat <a href='#kit'>Guide</a></label></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 640));
    size_t label = hit(v, "Lamp"), box = sb_view_focus_next(v, 0);
    size_t coat = sb_view_focus_next(v, 0), link = hit(v, "Guide");
    assert(label && box && coat && link);
    assert(!strcmp(sb_view_element_id(v, box), "light"));
    assert(!strcmp(sb_view_element_id(v, label), "caption"));
    assert(!strcmp(sb_view_element_id(v, coat), "coat"));
    assert(!strcmp(sb_view_element_tag(v, label), "label") && !hit(v, "Locked"));
    assert(sb_view_focus_next(v, 0) == link && sb_view_focus_next(v, 0) == box);
    assert(sb_view_focus_next(v, 1) == link && sb_view_focus_link(v, box) == -1);
    assert(!sb_view_element_tag(v, SIZE_MAX) && !sb_view_element_id(v, SIZE_MAX));
    assert(sb_view_activate(v, 0) == -1 && sb_view_activate(v, SIZE_MAX) == -1);

    trace log = {0};
    sb_view_set_event_handler(v, observe, &log);
    unsigned reflows = v->reflows;
    assert(!sb_view_activate(v, label) && sb_view_checked(v, box) == 1);
    assert(sb_view_focused(v) == box && !sb_view_focused_link(v));
    assert(log.count == 28 && v->reflows == reflows);
    check_path(v, &log, 0, SB_CLICK, label, -1, 0);
    check_path(v, &log, 7, SB_CLICK, box, 1, 0);
    check_path(v, &log, 14, SB_INPUT, box, 1, 0);
    check_path(v, &log, 21, SB_CHANGE, box, 1, 0);
    size_t form = log.events[2].current_target;
    assert(!strcmp(sb_view_element_id(v, form), "kit"));

    log = (trace){.target = box, .cancel = box};
    assert(!sb_view_activate(v, box) && sb_view_checked(v, box) == 1 && log.count == 7);
    check_path(v, &log, 0, SB_CLICK, box, 0, 1);
    log = (trace){.target = label, .cancel = label};
    assert(!sb_view_focus(v, coat));
    assert(!sb_view_activate(v, label) && log.count == 7 && sb_view_focused(v) == coat);
    check_path(v, &log, 0, SB_CLICK, label, -1, 1);

    /* Propagation can stop without cancelling default behavior. */
    log = (trace){.stop = form};
    assert(!sb_view_activate(v, box) && sb_view_checked(v, box) == 0);
    assert(log.count == 17 && log.events[2].phase == SB_CAPTURE);
    check_path(v, &log, 3, SB_INPUT, box, 0, 0);
    check_path(v, &log, 10, SB_CHANGE, box, 0, 0);

    log = (trace){.target = link, .cancel = form};
    assert(!sb_view_activate(v, link) && sb_view_checked(v, coat) == 1);
    assert(log.count == 9 && log.events[4].default_prevented);
    log = (trace){0};
    assert(sb_view_activate(v, link) == 1 && log.count == 9 && sb_view_checked(v, coat) == 1);
    sb_view_set_event_handler(v, nested, v);
    assert(!sb_view_activate(v, hit(v, "Coat")) && sb_view_checked(v, coat) == 0);
    sb_view_set_event_handler(v, NULL, NULL);

    assert(!sb_view_focus(v, label) && sb_view_focused(v) == box);
    assert(!sb_view_activate(v, box) && sb_view_checked(v, box) == 1);
    assert(!sb_view_set_zoom(v, 200) && sb_view_focused(v) == box);
    assert(!sb_view_layout(v, 580) && sb_view_focused(v) == 0);
    assert(!hit(v, "Lamp") && sb_view_activate(v, label) == -1 && sb_view_activate(v, box) == -1);
    assert(sb_view_focus_next(v, 0) == coat);
    assert(!sb_view_set_zoom(v, 100) && hit(v, "Lamp") == label);
    assert(sb_view_checked(v, box) == 1 && sb_view_checked(v, coat) == 0);
    assert(v->parses == 1 && !sb_view_load_html(v, html, strlen(html)));
    assert(!sb_view_focused(v) && sb_view_checked(v, box) == 0 && sb_view_checked(v, coat) == 1);
    sb_view_destroy(v);
    puts("Activation and propagation passed");
    return 0;
}
