#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static const sb_command *link_text(const sb_view *view, size_t link) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->link == link && c->text && !strcmp(c->text, "Go")) return c;
    }
    assert(!"missing link text");
    return NULL;
}

static void frame(sb_view *view, size_t link, int selected, int zoom, int density) {
    int scale = zoom / 100, width = 100 * scale, height = 100 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    const sb_command *text = link_text(view, link);
    int x = text->x, y = text->y;
    assert(x == (selected ? 30 : 0) * scale);
    assert(sb_view_target_at(view, x + scale, y + scale) == link);
    if (selected) assert(sb_view_target_at(view, scale, y + scale) != link);
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    assert(pixels[(size_t)(y + 2 * scale) * density * stride + (x + 35 * scale) * density] ==
           (selected ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

typedef struct {
    sb_script_realm *realm;
    size_t select, link;
    unsigned inputs, changes;
} observer;

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    observer *o = context;
    if (event->phase != SB_AT_TARGET || event->target != o->select) return 0;
    if (event->type != SB_INPUT && event->type != SB_CHANGE) return 0;
    assert(sb_view_selected_index(view, o->select) == 2);
    assert(view->doc.nodes[o->link].style.background == 0x0000ff);
    const sb_command *text = link_text(view, o->link);
    assert(text->x == 30 * sb_view_zoom(view) / 100);
    assert(sb_view_target_at(view, text->x + 1, text->y + 1) == o->link);
    truth(o->realm, "on");
    if (event->type == SB_INPUT) ++o->inputs;
    else ++o->changes;
    return 0;
}

static unsigned select_during_input(void *context, const sb_view *view, const sb_event *event) {
    unsigned *inputs = context;
    if (event->type != SB_INPUT || event->phase != SB_AT_TARGET) return 0;
    ++*inputs;
    size_t length = 0;
    assert(!sb_view_selection(view, &length) && !length);
    const char *text = sb_view_text(view);
    const char *tail = strstr(text, "TAIL");
    assert(tail && !strstr(text, "Original"));
    assert(!sb_view_select((sb_view *)view, (size_t)(tail - text), (size_t)(tail - text) + 4));
    return 0;
}

static void selection_case(void) {
    const char html[] = "<style>select:has(#last:checked) + div{display:none}</style>"
        "<select id=s><option>First</option><option id=last>Last</option></select>"
        "<div>Original</div><div>TAIL</div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t select = node_id(view, "s");
    const char *text = sb_view_text(view), *original = strstr(text, "Original");
    assert(original && !sb_view_select(view, (size_t)(original - text), (size_t)(original - text) + 8));
    unsigned inputs = 0;
    sb_view_set_event_handler(view, select_during_input, &inputs);
    assert(!sb_view_choose(view, select, 1) && inputs == 1);
    size_t length = 0;
    const char *selected = sb_view_selection(view, &length);
    assert(selected && length == 4 && !memcmp(selected, "TAIL", 4));
    sb_view_destroy(view);
}

static void budget_case(void) {
    char html[4096];
    size_t used = (size_t)snprintf(html, sizeof html, "<select>");
    for (int i = 0; i < 32; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used,
            "<option id=o%d%s>%d</option>", i, i == 31 ? " selected" : "", i);
    used += (size_t)snprintf(html + used, sizeof html - used, "</select>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used));
    size_t option = node_id(view, "o31");
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = option};
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    sb_arena scratch = {.view = view};
    char selector[] = ":checked";
    size_t found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == 1 && found == option);
    size_t cost = 10000000 - budget.remaining;
    assert(cost >= 32);
    sb_release(&scratch);
    budget = (sb_style_budget){.remaining = cost - 1, .until_poll = SB_STYLE_POLL};
    found = SIZE_MAX;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    sb_release(&scratch);
    view->style_budget = NULL;
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<style>body{margin:0}select{display:block}a{display:block;width:40px;"
        "height:20px;background:red}select:has(#last:checked) + a{margin-left:30px;background:blue}</style>"
        "<select id=s><option id=disabled disabled>D</option><option id=first>A</option>"
        "<option id=last>B</option></select><a id=panel href='#go'>Go</a>"
        "<select id=t><option id=explicit selected disabled>D</option><option>E</option></select>";
    const char script[] = "let s=document.getElementById('s'),disabled=document.getElementById('disabled'),"
        "first=document.getElementById('first'),last=document.getElementById('last'),"
        "explicit=document.getElementById('explicit');"
        "function off(){return s.selectedIndex===1 && !disabled.matches(':checked') && "
        "first.matches(':checked') && !last.matches(':checked') && explicit.matches(':checked') && "
        "document.querySelector('#first:checked')===first;}"
        "function on(){return s.selectedIndex===2 && !disabled.matches(':checked') && "
        "!first.matches(':checked') && last.matches(':checked') && explicit.matches(':checked') && "
        "document.querySelector('select:has(#last:checked)')===s;}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t select = node_id(view, "s"), link = node_id(view, "panel");
    assert(view->doc.has_checked && sb_view_selected_index(view, select) == 1);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(realm, "off");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, link, 0, zoom, density);
    observer state = {.realm = realm, .select = select, .link = link};
    sb_view_set_event_handler(view, observe, &state);
    assert(sb_view_choose(view, select, 0) == -1 && sb_view_selected_index(view, select) == 1);
    assert(!state.inputs && !state.changes);
    size_t old_limit = view->limits.memory_bytes;
    const sb_command *old_commands = view->layout.commands;
    view->limits.memory_bytes = view->used;
    assert(sb_view_choose(view, select, 2) == -1 && sb_view_selected_index(view, select) == 1);
    assert(view->layout.commands == old_commands && !state.inputs && !state.changes);
    view->limits.memory_bytes = old_limit;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_choose(view, select, 2) == -1 && sb_view_selected_index(view, select) == 1);
    assert(view->layout.commands == old_commands && !state.inputs && !state.changes);
    view->style_budget = NULL;
    truth(realm, "off");
    assert(!sb_view_choose(view, select, 2) && sb_view_selected_index(view, select) == 2);
    assert(state.inputs == 1 && state.changes == 1);
    truth(realm, "on");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, link, 1, zoom, density);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(!sb_view_choose(view, select, 1));
    truth(realm, "off");
    frame(view, link, 0, 100, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    budget_case();
    selection_case();
    puts("option checked selector passed");
}
