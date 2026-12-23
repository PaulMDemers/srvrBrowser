#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    size_t invalid[16], count;
    size_t cancel_target;
    bool cancel_all, cancel_click;
    unsigned captures, submits;
} trace;

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 7, size, 4};
}
static size_t id(const sb_view *v, const char *name) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (v->doc.nodes[i].id && !strcmp(v->doc.nodes[i].id, name)) return i;
    assert(0);
    return 0;
}
static unsigned observe(void *context, const sb_view *v, const sb_event *e) {
    trace *t = context;
    if (e->type == SB_INVALID) {
        assert(e->cancelable && e->submitter == 0 && sb_view_value_missing(v, e->target));
        assert(e->phase != SB_BUBBLE);
        if (e->phase == SB_CAPTURE) ++t->captures;
        else {
            assert(e->current_target == e->target && t->count < 16);
            t->invalid[t->count++] = e->target;
            if (t->cancel_all || t->cancel_target == e->target) return SB_PREVENT_DEFAULT;
        }
    } else if (e->type == SB_SUBMIT && e->phase == SB_AT_TARGET) {
        assert(e->cancelable && e->submitter);
        ++t->submits;
    } else if (e->type == SB_CLICK && e->phase == SB_AT_TARGET && t->cancel_click) {
        return SB_PREVENT_DEFAULT;
    }
    return 0;
}
static void edge_cases(void) {
    const char *html =
        "<form id=a><input id=spaces required value=' '><input id=flag type=checkbox required checked>"
        "<select id=none required></select>"
        "<select id=disabled_selected required><option value=x selected disabled>X</option>"
        "<option value=y>Y</option></select>"
        "<select id=disabled_placeholder required><option value='' selected disabled>Choose</option>"
        "<option value=y>Y</option></select>"
        "<input id=ignored type=password required><button id=send>Send</button>"
        "<input id=skip type=submit formnovalidate='false' FORMNOVALIDATE></form>"
        "<form id=b novalidate='false' NOVALIDATE><input id=empty required>"
        "<button id=other>Go</button></form><input id=outside required>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 640));
    size_t spaces = id(v, "spaces"), check = id(v, "flag"), none = id(v, "none");
    size_t selected = id(v, "disabled_selected"), placeholder = id(v, "disabled_placeholder");
    size_t send = id(v, "send"), skip = id(v, "skip"), other = id(v, "other");
    assert(!sb_view_value_missing(v, spaces) && !sb_view_value_missing(v, check));
    assert(sb_view_required(v, none) && sb_view_value_missing(v, none));
    assert(sb_view_selected_index(v, selected) == 0 && sb_view_option_disabled(v, selected, 0));
    assert(!sb_view_value_missing(v, selected));
    assert(sb_view_value_missing(v, placeholder));
    assert(!sb_view_required(v, id(v, "ignored")));
    assert(sb_view_value_missing(v, id(v, "outside")));
    assert(sb_form_invalid(v, send) && !sb_form_invalid(v, skip) && !sb_form_invalid(v, other));
    assert(sb_view_activate(v, skip) == SB_SUBMIT_FORM);
    assert(sb_view_activate(v, other) == SB_SUBMIT_FORM);
    sb_view_destroy(v);
}

int main(void) {
    const char *html =
        "<style>#hidden{display:none}</style>"
        "<form id=f action='/save' method=post>"
        "<input id=text required><input id=check type=checkbox required>"
        "<select id=select required><option value=''>Choose</option><option value=x>X</option>"
        "<option value=''>Other empty</option></select>"
        "<input id=disabled required disabled><input id=hidden required>"
        "<button id=send>Send</button><button id=skip formnovalidate>Skip</button></form>"
        "<form id=other novalidate><input id=othertext required><button id=otherbutton>Go</button></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 640));
    size_t text = id(v, "text"), check = id(v, "check"), select = id(v, "select");
    size_t disabled = id(v, "disabled"), hidden = id(v, "hidden"), send = id(v, "send");
    size_t skip = id(v, "skip"), other = id(v, "othertext"), otherbutton = id(v, "otherbutton");
    assert(!sb_view_required(v, 0) && !sb_view_required(v, send));
    assert(sb_view_required(v, text) && sb_view_required(v, disabled));
    assert(!sb_view_value_missing(v, disabled) && sb_view_value_missing(v, text) &&
           sb_view_value_missing(v, check) && sb_view_value_missing(v, select) &&
           sb_view_value_missing(v, hidden));
    assert(sb_form_invalid(v, send) && !sb_form_invalid(v, skip) && !sb_form_invalid(v, otherbutton));
    sb_form_data data;
    assert(!sb_view_encode_form(v, send, &data, NULL, 0)); /* serialization stays independent */

    trace t = {0};
    sb_view_set_event_handler(v, observe, &t);
    assert(sb_view_activate(v, send) == SB_INVALID_FORM);
    assert(t.count == 4 && t.invalid[0] == text && t.invalid[1] == check &&
           t.invalid[2] == select && t.invalid[3] == hidden && t.captures && !t.submits);
    assert(sb_view_focused(v) == text);

    t = (trace){.cancel_target = text};
    assert(sb_view_activate(v, send) == SB_INVALID_FORM);
    assert(t.count == 4 && sb_view_focused(v) == check && !t.submits);
    t = (trace){.cancel_all = true};
    assert(sb_view_activate(v, send) == SB_HANDLED && t.count == 4 && !t.submits);
    assert(sb_view_focused(v) == check);
    t = (trace){.cancel_click = true};
    assert(sb_view_activate(v, send) == SB_HANDLED && !t.count && !t.submits);

    t = (trace){0};
    assert(sb_view_focus(v, text) == 0 && !sb_view_field_insert(v, "A"));
    assert(!sb_view_value_missing(v, text));
    assert(sb_view_activate(v, check) == SB_HANDLED && !sb_view_value_missing(v, check));
    assert(!sb_view_choose(v, select, 1) && !sb_view_value_missing(v, select));
    assert(!sb_view_choose(v, select, 2) && !sb_view_value_missing(v, select));
    t = (trace){0};
    assert(sb_view_activate(v, send) == SB_INVALID_FORM && t.count == 1 && t.invalid[0] == hidden);
    assert(sb_view_focused(v) == 0); /* hidden unhandled control cannot receive focus */
    assert(sb_form_invalid(v, send));

    t = (trace){0};
    assert(sb_view_activate(v, skip) == SB_SUBMIT_FORM && t.count == 0 && t.submits == 1);
    t = (trace){0};
    assert(sb_view_value_missing(v, other));
    assert(sb_view_activate(v, otherbutton) == SB_SUBMIT_FORM && t.count == 0 && t.submits == 1);
    v->doc.nodes[hidden].required = false;
    assert(!sb_form_invalid(v, send));
    t = (trace){0};
    assert(sb_view_activate(v, send) == SB_SUBMIT_FORM && t.count == 0 && t.submits == 1);
    sb_view_destroy(v);
    edge_cases();
    puts("form validation tests passed");
    return 0;
}
