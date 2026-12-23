#include <srvr_browser/script_dom.h>
#include <srvr_browser/accessibility.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}

static const char source[] =
    "let trace=''; let clicks=0; let snapshot='';"
    "let status=document.getElementById('status');"
    "let report=document.getElementById('report'); let staged='';"
    "function click(){clicks=clicks+1; trace=trace+'c';"
    "snapshot=status.id+'|'+status.className+'|'+status.textContent+'|'"
    "+(status===document.getElementById('status')); return clicks!==1;}"
    "function input(){trace=trace+'i';}"
    "function change(){trace=trace+'h'; report.className='accepted';"
    "report.textContent='Accepted observation';"
    "staged=report.className+'|'+report.textContent+'|'"
    "+(report===document.getElementById('report'));}"
    "function log(){return trace;}"
    "function readSnapshot(){return snapshot;}"
    "function readStaged(){return staged;}"
    "function readReport(){return report.className+'|'+report.textContent+'|'"
    "+(report===document.getElementById('report'));}";

typedef struct {
    sb_script_realm *realm;
    unsigned calls, blocked_flushes;
} host;

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    host *h = context;
    if (event->phase != SB_AT_TARGET) return 0;
    const char *id = sb_view_element_id(view, event->target);
    if (!id || strcmp(id, "moon")) return 0;
    const char *name = event->type == SB_CLICK ? "click" :
                       event->type == SB_INPUT ? "input" :
                       event->type == SB_CHANGE ? "change" : NULL;
    if (!name) return 0;
    ++h->calls;
    sb_script_result result = {0};
    assert(sb_script_realm_call(h->realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    unsigned flags = 0;
    if (event->type == SB_CLICK) {
        assert(event->cancelable && result.kind == SB_SCRIPT_BOOLEAN);
        if (!result.number) flags = SB_PREVENT_DEFAULT;
    }
    sb_script_result_dispose(&result);
    if (event->type == SB_CHANGE) {
        assert(strstr(sb_view_text(view), "Pending"));
        assert(!strstr(sb_view_text(view), "Accepted observation"));
        assert(sb_script_dom_flush(h->realm) == SB_SCRIPT_INVALID);
        ++h->blocked_flushes;
    }
    return flags;
}

static sb_script_realm *new_realm(sb_view *view) {
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, source, strlen(source), NULL, &realm, &result) == SB_SCRIPT_OK);
    assert(realm);
    sb_script_result_dispose(&result);
    return realm;
}

static void value_is(sb_script_realm *realm, const char *name, const char *expected) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_STRING && result.string_length == strlen(expected));
    for (size_t i = 0; i < result.string_length; ++i)
        assert(result.string[i] == (unsigned char)expected[i]);
    sb_script_result_dispose(&result);
}

static int ax_has_text(sb_view *view, const char *text) {
    assert(!sb_view_ax_prepare(view));
    for (size_t i = 0; i < sb_view_ax_count(view); ++i) {
        sb_ax_node node;
        assert(!sb_view_ax_at(view, i, &node));
        if (node.role == SB_AX_TEXT && !strcmp(node.name, text)) return 1;
    }
    return 0;
}

static size_t checkbox(sb_view *view) {
    size_t target = sb_view_focus_next(view, 0);
    assert(target && sb_view_element_id(view, target));
    assert(!strcmp(sb_view_element_id(view, target), "moon"));
    assert(sb_view_checked(view, target) >= 0);
    return target;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    char page[8192];
    size_t length = fread(page, 1, sizeof page, file);
    assert(!ferror(file) && feof(file) && !fclose(file));
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, page, length) && !sb_view_layout(view, 320));
    assert(!strstr(sb_view_text(view), "this must remain inert"));
    size_t target = checkbox(view);
    host h = {.realm = new_realm(view)};
    sb_view_set_event_handler(view, observe, &h);
    value_is(h.realm, "log", "");
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 0);
    value_is(h.realm, "log", "c");
    value_is(h.realm, "readSnapshot", "status|quiet night|Clear sky hidden|true");
    assert(!sb_view_layout(view, 180));
    int x, before_y, w, height;
    assert(!sb_view_control_box(view, target, &x, &before_y, &w, &height));
    assert(ax_has_text(view, "Pending"));
    assert(sb_view_find(view, "Pending", 0) == 1);
    size_t selection_length;
    assert(sb_view_selection(view, &selection_length) && selection_length == strlen("Pending"));
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 1);
    value_is(h.realm, "log", "ccih");
    value_is(h.realm, "readSnapshot", "status|quiet night|Clear sky hidden|true");
    assert(h.calls == 4 && h.blocked_flushes == 1);
    value_is(h.realm, "readStaged", "accepted|Accepted observation|true");
    assert(strstr(sb_view_text(view), "Pending") && !strstr(sb_view_text(view), "Accepted observation"));
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(!strstr(sb_view_text(view), "Pending") && strstr(sb_view_text(view), "Accepted observation"));
    int after_y;
    assert(!sb_view_control_box(view, target, &x, &after_y, &w, &height) && after_y > before_y);
    assert(sb_view_checked(view, target) == 1);
    assert(!sb_view_selection(view, &selection_length));
    assert(sb_view_find(view, "Accepted observation", 0) == 1);
    assert(ax_has_text(view, "Accepted observation") && !ax_has_text(view, "Pending"));
    assert(!sb_view_layout(view, 220));
    value_is(h.realm, "readReport", "accepted|Accepted observation|true");
    value_is(h.realm, "readSnapshot", "status|quiet night|Clear sky hidden|true");
    assert(ax_has_text(view, "Accepted observation") && sb_view_checked(view, target) == 1);

    sb_script_result error = {0};
    assert(sb_script_realm_call(h.realm, "missing", 7, &error) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&error);
    value_is(h.realm, "log", "ccih");
    sb_view_set_event_handler(view, NULL, NULL);
    assert(!sb_view_load_html(view, page, length) && !sb_view_layout(view, 320));
    assert(sb_script_realm_call(h.realm, "log", 3, &error) == SB_SCRIPT_INVALID);
    sb_script_result_dispose(&error);
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
    h.realm = NULL;
    size_t replacement = checkbox(view);
    assert(replacement == target);
    assert(sb_view_activate(view, replacement) == SB_HANDLED && sb_view_checked(view, replacement) == 1);
    assert(h.calls == 4);

    h.realm = new_realm(view);
    sb_view_set_event_handler(view, observe, &h);
    value_is(h.realm, "log", "");
    assert(sb_view_activate(view, replacement) == SB_HANDLED && sb_view_checked(view, replacement) == 1);
    value_is(h.realm, "log", "c");
    assert(sb_view_activate(view, replacement) == SB_HANDLED && sb_view_checked(view, replacement) == 0);
    value_is(h.realm, "log", "ccih");
    assert(h.calls == 8 && h.blocked_flushes == 2);
    value_is(h.realm, "readStaged", "accepted|Accepted observation|true");
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Accepted observation") && sb_view_checked(view, replacement) == 0);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script realm event embedding passed");
    return 0;
}
