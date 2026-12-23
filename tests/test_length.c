#include "core/internal.h"
#include <srvr_browser/accessibility.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 6, size, 4};
}
static size_t id(const sb_view *v, const char *name) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, name)) return i;
    assert(!"missing node");
    return 0;
}
typedef struct { unsigned invalid, submit; bool cancel; } trace;
static unsigned observe(void *context, const sb_view *v, const sb_event *event) {
    trace *t = context;
    if (event->type == SB_INVALID && event->phase == SB_AT_TARGET) {
        assert(event->cancelable && (sb_view_value_too_short(v, event->target) ||
                                     sb_view_value_too_long(v, event->target)));
        ++t->invalid;
        if (t->cancel) return SB_PREVENT_DEFAULT;
    } else if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET) ++t->submit;
    return 0;
}
static void replace(sb_view *v, size_t field, const char *value) {
    assert(!sb_view_focus(v, field));
    const char *previous = sb_view_field_value(v, field);
    assert(previous && !sb_view_field_select(v, 0, strlen(previous)));
    assert(!sb_view_field_insert(v, value));
}
static sb_ax_handle ax_field(sb_view *v, size_t field) {
    assert(!sb_view_ax_prepare(v));
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        sb_ax_node node;
        assert(!sb_view_ax_at(v, i, &node));
        if (node.handle.node == field) return node.handle;
    }
    assert(!"field missing from accessibility tree");
    return (sb_ax_handle){0};
}
int main(void) {
    const char *html = "<form action='/save' method=post>"
        "<input id=short name=short minlength=3 value=x>"
        "<input id=long name=long maxlength=2 value=abcdef>"
        "<input id=optional name=optional minlength=3>"
        "<input id=axzero maxlength=0>"
        "<button id=send>Send</button><button id=skip formnovalidate>Skip</button></form>"
        "<form novalidate><input id=noval minlength=3 value=x><button id=other>Go</button></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 600));
    size_t a = id(v, "short"), b = id(v, "long"), empty = id(v, "optional");
    size_t send = id(v, "send"), skip = id(v, "skip"), noval = id(v, "noval");
    size_t axzero = id(v, "axzero");
    assert(sb_view_field_min_length(v, a) == 3 && sb_view_field_max_length(v, a) == -1);
    assert(sb_view_field_min_length(v, b) == -1 && sb_view_field_max_length(v, b) == 2);
    assert(sb_view_field_max_length(v, axzero) == 0 &&
           sb_view_field_min_length(v, 0) == -1 && sb_view_field_max_length(v, send) == -1);
    assert(!sb_view_value_too_short(v, 0) && !sb_view_value_too_long(v, send));
    /* Author-supplied values are not length-invalid until changed by a user edit. */
    assert(!sb_view_value_too_short(v, a) && !sb_view_value_too_long(v, b));
    assert(!sb_view_value_too_short(v, empty));
    replace(v, a, "x"); /* A no-op does not make an author value user-edited. */
    assert(!sb_view_value_too_short(v, a));
    assert(sb_view_activate(v, send) == SB_SUBMIT_FORM);
    trace t = {0};
    sb_view_set_event_handler(v, observe, &t);
    assert(!sb_view_focus(v, axzero));
    sb_ax_handle zero_handle = ax_field(v, axzero);
    assert(!sb_view_ax_set_text(v, zero_handle, "x") && sb_view_value_too_long(v, axzero));
    assert(!sb_view_ax_set_text(v, zero_handle, "") && !sb_view_value_too_long(v, axzero));
    replace(v, a, "😀"); /* one scalar, two UTF-16 units */
    assert(sb_view_value_too_short(v, a));
    assert(!sb_view_field_preedit(v, "abcd") && v->composing && sb_view_value_too_short(v, a));
    assert(!sb_view_field_preedit(v, NULL));
    assert(sb_view_activate(v, send) == SB_INVALID_FORM && t.invalid == 1 && !t.submit);
    assert(sb_view_focused(v) == a);
    t = (trace){.cancel = true};
    assert(sb_view_activate(v, send) == SB_HANDLED && t.invalid == 1 && !t.submit);
    t = (trace){0};
    assert(sb_view_activate(v, skip) == SB_SUBMIT_FORM && !t.invalid && t.submit == 1);
    replace(v, a, "e\xcc\x81x"); /* combining mark counts separately: three units */
    assert(!sb_view_value_too_short(v, a));
    replace(v, b, "😀x"); /* three UTF-16 units, not three Unicode scalars */
    assert(sb_view_value_too_long(v, b) && !strcmp(sb_view_field_value(v, b), "😀x"));
    assert(!sb_view_focus(v, a)); /* blur does not erase user-edit provenance */
    assert(!sb_view_layout(v, 320) && sb_view_value_too_long(v, b));
    t = (trace){0};
    assert(sb_view_activate(v, send) == SB_INVALID_FORM && t.invalid == 1 && !t.submit &&
           sb_view_focused(v) == b);
    sb_ax_handle handle = ax_field(v, b);
    assert(!sb_view_ax_set_text(v, handle, "😀"));
    assert(!sb_view_value_too_long(v, b));
    replace(v, empty, "a\r\nb");
    assert(!strcmp(sb_view_field_value(v, empty), "ab") && sb_view_value_too_short(v, empty));
    replace(v, empty, "");
    assert(!sb_view_value_too_short(v, empty));
    replace(v, noval, "y");
    assert(sb_view_value_too_short(v, noval));
    t = (trace){0};
    assert(sb_view_activate(v, id(v, "other")) == SB_SUBMIT_FORM && !t.invalid && t.submit == 1);
    t = (trace){0};
    assert(sb_view_activate(v, send) == SB_SUBMIT_FORM && !t.invalid && t.submit == 1);
    sb_form_data data;
    char encoded[256];
    assert(!sb_view_encode_form(v, send, &data, encoded, sizeof encoded));
    assert(!strcmp(encoded, "short=e%CC%81x&long=%F0%9F%98%80&optional=") &&
           data.length == strlen(encoded));
    sb_view_destroy(v);
    puts("Form length validation tests passed");
    return 0;
}
