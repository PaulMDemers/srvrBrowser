#include "core/internal.h"

const char *sb_view_element_tag(const sb_view *v, size_t node) {
    return v && node < v->doc.count ? v->doc.nodes[node].tag : NULL;
}

const char *sb_view_element_id(const sb_view *v, size_t node) {
    return v && node < v->doc.count ? v->doc.nodes[node].id : NULL;
}

void sb_view_set_event_handler(sb_view *v, sb_event_fn handler, void *context) {
    if (!v || v->dispatching) return;
    v->event_fn = handler;
    v->event_context = context;
}

static bool visit(sb_view *v, sb_event *event, size_t node, sb_event_phase phase) {
    event->current_target = node;
    event->phase = phase;
    v->current_event = event;
    unsigned flags = v->event_fn(v->event_context, v, event);
    v->current_event = NULL;
    if (event->cancelable && (flags & SB_PREVENT_DEFAULT)) event->default_prevented = 1;
    return !(flags & SB_STOP_PROPAGATION);
}

/* A bounded path from the target's parent to the root. The host observes
 * each phase through a single callback. Propagation and cancellation are
 * independent, so stopping a click can still permit its default action. */
static bool send_event(sb_view *v, size_t target, sb_event_type type, size_t submitter) {
    if (!v->event_fn) return true;
    size_t path[130], count = 0;
    for (size_t node = target; node; ) {
        node = v->doc.nodes[node].parent;
        if (node >= v->doc.count || count >= sizeof path / sizeof path[0]) return false;
        path[count++] = node;
    }
    sb_event event = {.target = target, .type = type, .submitter = submitter,
                      .cancelable = type == SB_CLICK || type == SB_SUBMIT || type == SB_INVALID};
    for (size_t i = count; i; --i)
        if (!visit(v, &event, path[i - 1], SB_CAPTURE)) return !event.default_prevented;
    if (visit(v, &event, target, SB_AT_TARGET) && type != SB_INVALID)
        for (size_t i = 0; i < count; ++i)
            if (!visit(v, &event, path[i], SB_BUBBLE)) break;
    return !event.default_prevented;
}

static bool dispatch(sb_view *v, size_t target, sb_event_type type) {
    return send_event(v, target, type, 0);
}

void sb_field_input(sb_view *v) {
    v->dispatching = true;
    dispatch(v, v->focused, SB_INPUT);
    v->dispatching = false;
}

void sb_change_focus(sb_view *v, size_t target) {
    if (v->focused == target) return;
    v->composing = false;
    v->pressed_button = 0;
    if (v->focused) {
        sb_field *field = v->doc.nodes[v->focused].field;
        if (field && field->dirty) {
            bool active = v->dispatching;
            v->dispatching = true;
            field->dirty = false;
            dispatch(v, v->focused, SB_CHANGE);
            v->dispatching = active;
        }
    }
    v->focused = target;
    v->field_scroll = 0;
    sb_field_scroll(v);
}

const char *sb_view_button_label(const sb_view *v, size_t target) {
    return v && target && target < v->doc.count ? v->doc.nodes[target].button : NULL;
}

size_t sb_view_submitter(const sb_view *v, size_t target) {
    if (!v || !target || target >= v->doc.count) return 0;
    size_t control = v->doc.nodes[target].labeled_control;
    if (control) target = control;
    return sb_view_button_label(v, target) ? target : 0;
}

size_t sb_view_default_button(const sb_view *v, size_t field) {
    if (!sb_view_field_value(v, field) || sb_view_focus_y(v, field) < 0) return 0;
    size_t form = v->doc.nodes[field].form;
    if (!form || v->doc.nodes[field].form_override) return 0;
    /* A disabled first submitter blocks Enter. Never fall through to a
     * different action just because the first control is unavailable. */
    for (size_t i = form + 1; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        if (n->button && n->form == form)
            return sb_view_focus_y(v, i) >= 0 ? i : 0;
    }
    return 0;
}

int sb_view_press_button(sb_view *v, size_t target) {
    if (!v || v->dispatching ||
        (target && (!sb_view_button_label(v, target) || sb_view_focus_y(v, target) < 0)))
        return -1;
    v->pressed_button = target;
    return 0;
}

int sb_view_required(const sb_view *v, size_t target) {
    if (!v || !target || target >= v->doc.count) return 0;
    const sb_node *n = &v->doc.nodes[target];
    return (n->field || n->checkbox || n->choice) && n->required;
}

static int document_value_missing(const sb_document *doc, size_t target) {
    if (!doc || !target || target >= doc->count) return 0;
    const sb_node *n = &doc->nodes[target];
    if (!(n->field || n->checkbox || n->choice) || !n->required) return 0;
    if (n->disabled || n->readonly) return 0;
    if (n->field) return !n->field->data[0];
    if (n->checkbox) return !n->checked;
    const sb_choice *choice = n->choice;
    if (choice->selected >= choice->count) return 1;
    return choice->selected == 0 && choice->options[0].value &&
           !choice->options[0].value[0];
}
int sb_view_value_missing(const sb_view *v, size_t target) {
    return v ? document_value_missing(&v->doc, target) : 0;
}

/* Field values are valid UTF-8. Count supplementary scalars as two UTF-16
 * code units; continuation bytes contribute no units. */
static int utf16_length(const char *text) {
    int units = 0;
    for (const unsigned char *s = (const unsigned char *)text; *s; ++s) {
        if ((*s & 0xc0) != 0x80) units += *s >= 0xf0 ? 2 : 1;
    }
    return units;
}
static const sb_field *length_field(const sb_document *doc, size_t target) {
    if (!doc || !target || target >= doc->count) return NULL;
    const sb_node *n = &doc->nodes[target];
    return n->field && !n->disabled && !n->readonly && n->field->user_edited ? n->field : NULL;
}
static int document_value_too_short(const sb_document *doc, size_t target) {
    const sb_field *f = length_field(doc, target);
    return f && f->data[0] && f->min_length >= 0 && utf16_length(f->data) < f->min_length;
}
static int document_value_too_long(const sb_document *doc, size_t target) {
    const sb_field *f = length_field(doc, target);
    return f && f->max_length >= 0 && utf16_length(f->data) > f->max_length;
}
int sb_view_value_too_short(const sb_view *v, size_t target) {
    return v ? document_value_too_short(&v->doc, target) : 0;
}
int sb_view_value_too_long(const sb_view *v, size_t target) {
    return v ? document_value_too_long(&v->doc, target) : 0;
}
static bool value_invalid(const sb_view *v, size_t target) {
    return sb_document_value_invalid(&v->doc, target);
}

/* Read represented live controls from a document, including query snapshots
 * whose node array may differ from the view's published document. Eligibility
 * and group aggregation are handled by the caller. */
bool sb_document_value_invalid(const sb_document *doc, size_t target) {
    return document_value_missing(doc, target) || document_value_too_short(doc, target) ||
           document_value_too_long(doc, target);
}

/* Used by hosts which submit directly, without synthesizing view events. */
int sb_form_invalid(const sb_view *v, size_t submitter) {
    if (!v || !submitter || submitter >= v->doc.count) return 0;
    const sb_node *button = &v->doc.nodes[submitter];
    size_t form = button->form;
    if (!button->button || !form || form >= v->doc.count || button->novalidate ||
        v->doc.nodes[form].novalidate) return 0;
    for (size_t i = 1; i < v->doc.count; ++i)
        if (v->doc.nodes[i].form == form && value_invalid(v, i)) return 1;
    return 0;
}

static int validate_form(sb_view *v, size_t submitter) {
    const sb_node *button = &v->doc.nodes[submitter];
    size_t form = button->form, first_visible = 0;
    bool invalid = false, unhandled = false;
    if (button->novalidate || v->doc.nodes[form].novalidate) return SB_SUBMIT_FORM;
    for (size_t i = 1; i < v->doc.count; ++i) {
        if (v->doc.nodes[i].form != form || !value_invalid(v, i)) continue;
        invalid = true;
        if (send_event(v, i, SB_INVALID, 0)) {
            unhandled = true;
            if (!first_visible && sb_view_focus_y(v, i) >= 0) first_visible = i;
        }
    }
    if (!invalid) return SB_SUBMIT_FORM;
    if (!unhandled) return SB_HANDLED;
    sb_change_focus(v, first_visible);
    return SB_INVALID_FORM;
}

int sb_view_activate(sb_view *v, size_t target) {
    if (!v || v->dispatching || sb_view_focus_y(v, target) < 0) return -1;
    v->dispatching = true;
    int action = SB_HANDLED;
    size_t control = v->doc.nodes[target].labeled_control;
    if (control) {
        if (!dispatch(v, target, SB_CLICK)) goto done;
        sb_change_focus(v, control);
        target = control;
    }
    sb_node *n = &v->doc.nodes[target];
    if (n->checkbox) {
        /* HTML pre-activation exposes the proposed state to click listeners. */
        sb_control_transaction transaction;
        if (sb_checkbox_begin(v, target, &transaction)) {
            action = -1;
            goto done;
        }
        bool accepted = dispatch(v, target, SB_CLICK);
        sb_control_end(v, &transaction, accepted);
        if (accepted) {
            dispatch(v, target, SB_INPUT);
            dispatch(v, target, SB_CHANGE);
        }
    } else if (n->choice) {
        if (dispatch(v, target, SB_CLICK)) {
            sb_change_focus(v, target);
            action = SB_OPEN_PICKER;
        }
    } else if (n->button) {
        v->pressed_button = 0;
        if (dispatch(v, target, SB_CLICK) && n->form && n->form < v->doc.count) {
            action = validate_form(v, target);
            if (action == SB_SUBMIT_FORM && !send_event(v, n->form, SB_SUBMIT, target))
                action = SB_HANDLED;
        }
    } else if (n->field) {
        dispatch(v, target, SB_CLICK);
    } else if (sb_view_link_href(v, target)) {
        if (dispatch(v, target, SB_CLICK)) action = SB_FOLLOW_LINK;
    }
done:
    v->dispatching = false;
    return action;
}

static const sb_choice *choice_at(const sb_view *v, size_t target) {
    return v && target && target < v->doc.count ? v->doc.nodes[target].choice : NULL;
}
size_t sb_view_option_count(const sb_view *v, size_t target) {
    const sb_choice *c = choice_at(v, target);
    return c ? c->count : SIZE_MAX;
}
size_t sb_view_selected_index(const sb_view *v, size_t target) {
    const sb_choice *c = choice_at(v, target);
    return c ? c->selected : SIZE_MAX;
}
const char *sb_view_option_label(const sb_view *v, size_t target, size_t index) {
    const sb_choice *c = choice_at(v, target);
    return c && index < c->count ? c->options[index].label : NULL;
}
const char *sb_view_option_value(const sb_view *v, size_t target, size_t index) {
    const sb_choice *c = choice_at(v, target);
    return c && index < c->count ? c->options[index].value : NULL;
}
int sb_view_option_disabled(const sb_view *v, size_t target, size_t index) {
    const sb_choice *c = choice_at(v, target);
    return c && index < c->count ? c->options[index].disabled : -1;
}
int sb_view_choose(sb_view *v, size_t target, size_t index) {
    if (!v || v->dispatching || !target || target >= v->doc.count ||
        !v->doc.nodes[target].choice || sb_view_focus_y(v, target) < 0) return -1;
    sb_choice *c = v->doc.nodes[target].choice;
    if (index >= c->count || c->options[index].disabled) return -1;
    if (c->selected == index) return 0;
    sb_control_transaction transaction;
    v->dispatching = true;
    if (sb_choice_begin(v, target, index, &transaction)) {
        v->dispatching = false;
        return -1;
    }
    sb_control_end(v, &transaction, true);
    dispatch(v, target, SB_INPUT);
    dispatch(v, target, SB_CHANGE);
    v->dispatching = false;
    return 0;
}
