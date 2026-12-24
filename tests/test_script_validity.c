#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t named(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing element");
    return 0;
}

static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != SB_SCRIPT_OK || result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)
        fprintf(stderr, "%s failed: %s\n", name, sb_script_status_name(status));
    assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

typedef struct {
    sb_script_realm *realm;
    size_t control, link;
    int zoom, density;
    unsigned clicks, inputs, changes;
    bool valid;
} observer;

/* The first row is a link. Check the published hit area as well as its
 * color, including during the click which the observer will cancel. */
static void frame(const sb_view *v, const observer *o) {
    int w = 220 * o->zoom, h = 16 * o->zoom, stride = w * o->density;
    int edge = (o->valid ? 96 : 48) * o->zoom;
    uint32_t *pixels = calloc((size_t)stride * h * o->density, sizeof(*pixels));
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, w, h, stride, o->density));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, w, h}, 0));
    for (int x = 0; x < w; ++x) {
        assert((sb_view_link_at(v, x, h/2) == o->link) == (x < edge));
        uint32_t expected = x >= edge ? 0xffffff : o->valid ? 0x008000 : 0xff0000;
        for (int i = 0; i < o->density; ++i)
            assert(pixels[(size_t)stride * (h/2) * o->density + x * o->density + i] == expected);
    }
    free(pixels);
}

static void check(const sb_view *v, const observer *o) {
    truth(o->realm, o->valid ? "valid" : "invalid");
    frame(v, o);
}

static unsigned observe(void *context, const sb_view *v, const sb_event *event) {
    observer *o = context;
    if (event->phase != SB_AT_TARGET || event->target != o->control) return 0;
    if (event->type == SB_CLICK) ++o->clicks;
    else if (event->type == SB_INPUT) ++o->inputs;
    else if (event->type == SB_CHANGE) ++o->changes;
    else return 0;
    check(v, o);
    return event->type == SB_CLICK && o->clicks == 1 ? SB_PREVENT_DEFAULT : 0;
}

static void exercise(const char *control, int zoom, int density) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0;background:white}"
        "a{display:block;width:48px;height:16px;background:red}"
        "@media (min-width:180px){form:has(> :valid) a{width:96px;background:green}}"
        "</style><form id=f novalidate><a href='#go' id=link></a>%s</form>", control);
    assert(n > 0 && (size_t)n < sizeof html);
    const char script[] =
        "let f=document.getElementById('f');let c=document.getElementById('c');"
        "function valid(){return c.matches(':valid') && !c.matches(':invalid') && "
        "f.matches(':valid') && document.querySelector('form:has(> :valid)')===f;}"
        "function invalid(){return c.matches(':invalid') && !c.matches(':valid') && "
        "f.matches(':invalid') && document.querySelector('form:has(> :valid)')===null;}"
        "function stage(){document.getElementById('link').className='saved';return true;}";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_set_zoom(v, zoom * 100));
    assert(!sb_view_layout(v, 120 * zoom) && !v->doc.has_validity);
    assert(!sb_view_layout(v, 220 * zoom) && v->doc.has_validity && !v->doc.has_checked);
    observer o = {.control = named(v, "c"), .link = named(v, "link"), .zoom = zoom, .density = density};
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &o.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(o.realm, "stage");
    assert(!sb_script_dom_flush(o.realm) && v->doc.has_validity);
    check(v, &o);
    sb_view_set_event_handler(v, observe, &o);
    if (v->doc.nodes[o.control].checkbox) {
        o.valid = true;
        assert(!sb_view_activate(v, o.control) && !sb_view_checked(v, o.control));
        assert(o.clicks == 1 && !o.inputs && !o.changes);
        o.valid = false;
        check(v, &o);
        o.valid = true;
        assert(!sb_view_activate(v, o.control) && sb_view_checked(v, o.control));
        assert(o.clicks == 2 && o.inputs == 1 && o.changes == 1);
    } else if (v->doc.nodes[o.control].choice) {
        o.valid = true;
        assert(!sb_view_choose(v, o.control, 1) && o.inputs == 1 && o.changes == 1);
    } else {
        assert(!sb_view_focus(v, o.control));
        assert(!sb_view_field_preedit(v, "ab") && v->composing);
        check(v, &o);
        size_t used = v->used;
        size_t limit = v->limits.memory_bytes;
        v->limits.memory_bytes = used;
        assert(sb_view_field_insert(v, "ab") == -1);
        v->limits.memory_bytes = limit;
        assert(v->composing && !v->dispatching && !o.inputs && v->used == used);
        assert(!strcmp(sb_view_field_value(v, o.control), ""));
        check(v, &o);
        assert(!sb_view_field_insert(v, "a") && !v->composing && o.inputs == 1);
        o.valid = true;
        assert(!sb_view_field_insert(v, "b") && o.inputs == 2);
        check(v, &o);
        o.valid = false;
        assert(!sb_view_field_edit(v, SB_FIELD_BACKSPACE, 0) && o.inputs == 3);
        assert(sb_view_value_too_short(v, o.control));
    }
    check(v, &o);
    assert(!sb_view_layout(v, 120 * zoom) && !v->doc.has_validity);
    assert(!sb_script_realm_destroy(o.realm));
    sb_view_destroy(v);
}

static unsigned hidden_event(void *context, const sb_view *v, const sb_event *e) {
    if (e->phase != SB_AT_TARGET) return 0;
    unsigned *count = context;
    assert(e->target == named(v, "c"));
    assert(!strcmp(sb_view_field_value(v, e->target), "ok"));
    assert(sb_view_focus_y(v, e->target) < 0);
    assert(e->type == (*count ? SB_CHANGE : SB_INPUT));
    assert(sb_view_field_insert((sb_view *)v, "again") == -1);
    ++*count;
    return 0;
}

/* If a rule hides the newly valid field, deliver input to that field
 * before clearing its focus. A failed style pass must keep its selection. */
static void hidden_after_input(void) {
    const char page[] = "<style>input:valid{display:none}</style><input id=c required>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 200));
    size_t field = named(v, "c");
    assert(!sb_view_focus(v, field));
    unsigned count = 0;
    sb_view_set_event_handler(v, hidden_event, &count);
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    v->style_budget = &budget;
    assert(sb_view_field_insert(v, "ok") == -1);
    assert(!count && sb_view_focused(v) == field && sb_view_value_missing(v, field));
    size_t anchor, focus;
    assert(!sb_view_field_selection(v, field, &anchor, &focus) && !anchor && !focus);
    v->style_budget = NULL;
    assert(!sb_view_field_insert(v, "ok") && count == 2);
    assert(!sb_view_focused(v) && !v->dispatching);
    sb_view_destroy(v);
}

int main(void) {
    hidden_after_input();
    for (int z = 1; z <= 2; ++z)
        for (int d = 1; d <= 2; ++d) {
            exercise("<input id=c type=checkbox required>", z, d);
            exercise("<input id=c required minlength=2>", z, d);
            exercise("<select id=c required><option value=''>Pick</option><option>OK</option></select>", z, d);
        }
    puts("validity events, transactional updates, pixels and link hits passed");
    return 0;
}
