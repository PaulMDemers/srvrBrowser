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

static void check_frame(sb_view *view, size_t link, int checked, int zoom, int density) {
    int scale = zoom / 100;
    int width = 100 * scale, height = 80 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    const sb_command *text = link_text(view, link);
    int x = text->x, y = text->y;
    assert(x == (checked ? 30 : 0) * scale);
    assert(sb_view_target_at(view, x + scale, y + scale) == link);
    if (checked) assert(sb_view_target_at(view, scale, y + scale) != link);
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    assert(pixels[(size_t)(y + 2 * scale) * density * stride + (x + 35 * scale) * density] ==
           (checked ? 0x0000ff : 0xff0000));
    free(pixels);
}

typedef struct {
    sb_script_realm *realm;
    size_t check, link;
    unsigned clicks, inputs, changes;
} observer;

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    observer *o = context;
    if (event->phase != SB_AT_TARGET || event->target != o->check) return 0;
    if (event->type == SB_INPUT) { ++o->inputs; return 0; }
    if (event->type == SB_CHANGE) { ++o->changes; return 0; }
    if (event->type != SB_CLICK) return 0;
    ++o->clicks;
    assert(sb_view_checked(view, o->check) == 1);
    assert(view->doc.nodes[o->link].style.background == 0x0000ff);
    const sb_command *text = link_text(view, o->link);
    assert(text->x == 30 * sb_view_zoom(view) / 100);
    assert(sb_view_target_at(view, text->x + 1, text->y + 1) == o->link);
    sb_script_result result = {0};
    assert(sb_script_realm_call(o->realm, "click", 5, &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_flush(o->realm) == SB_SCRIPT_INVALID);
    return o->clicks == 1 ? SB_PREVENT_DEFAULT : 0;
}

static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

typedef struct {
    unsigned clicks;
    bool cancel;
} selection_observer;

static unsigned select_during_click(void *context, const sb_view *view, const sb_event *event) {
    selection_observer *observer = context;
    if (event->type != SB_CLICK || event->phase != SB_AT_TARGET) return 0;
    ++observer->clicks;
    size_t length = 0;
    assert(!sb_view_selection(view, &length) && !length);
    const char *text = sb_view_text(view);
    const char *tail = strstr(text, "TAIL");
    assert(tail && !strstr(text, "Original"));
    assert(!sb_view_select((sb_view *)view, (size_t)(tail - text), (size_t)(tail - text) + 4));
    return observer->cancel ? SB_PREVENT_DEFAULT : 0;
}

static void selection_case(void) {
    const char html[] = "<style>input:checked + div{display:none}</style>"
        "<input id=box type=checkbox><div>Original</div><div>TAIL</div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t box = node_id(view, "box");
    const char *text = sb_view_text(view);
    const char *original = strstr(text, "Original");
    assert(original && !sb_view_select(view, (size_t)(original - text), (size_t)(original - text) + 8));
    selection_observer observer = {.cancel = true};
    sb_view_set_event_handler(view, select_during_click, &observer);
    assert(!sb_view_activate(view, box) && !sb_view_checked(view, box));
    size_t length = 0;
    const char *selected = sb_view_selection(view, &length);
    assert(selected && length == 8 && !memcmp(selected, "Original", 8));
    observer.cancel = false;
    assert(!sb_view_activate(view, box) && sb_view_checked(view, box));
    selected = sb_view_selection(view, &length);
    assert(selected && length == 4 && !memcmp(selected, "TAIL", 4));
    assert(observer.clicks == 2);
    sb_view_destroy(view);
}

static void media_case(void) {
    const char html[] = "<style>a{background:red}@media (min-width:120px){"
        "input:checked + a{background:blue}}</style>"
        "<input id=box type=checkbox><a id=link href='#go'>Go</a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t box = node_id(view, "box"), link = node_id(view, "link");
    assert(!view->doc.has_checked && view->doc.has_media);
    unsigned reflows = view->reflows;
    assert(!sb_view_activate(view, box) && sb_view_checked(view, box));
    assert(view->reflows == reflows && view->doc.nodes[link].style.background == 0xff0000);
    assert(!sb_view_layout(view, 150) && view->doc.has_checked);
    assert(view->doc.nodes[link].style.background == 0x0000ff);
    assert(!sb_view_activate(view, box) && !sb_view_checked(view, box));
    assert(view->doc.nodes[link].style.background == 0xff0000);
    assert(!sb_view_layout(view, 100) && !view->doc.has_checked);
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<style>body{margin:0}#check{display:block}a{display:block;width:40px;"
        "height:20px;background:red}#check:checked + a{margin-left:30px;background:blue}"
        "body:has(#check:checked) a{color:green}</style>"
        "<input id=check type=checkbox><a id=panel href='#go'>Go</a>"
        "<input id=initial type=checkbox checked disabled><input id=text type=text checked>";
    const char script[] = "let check=document.getElementById('check'),panel=document.getElementById('panel');"
        "function click(){panel.className='extra';return check.matches(':checked') && "
        "document.querySelector('input:checked')===check && document.querySelector('body:has(#check:checked)')!==null;}"
        "function off(){return !check.matches(':checked') && "
        "document.querySelector('#check:checked')===null && "
        "document.getElementById('initial').matches(':checked') && "
        "!document.getElementById('text').matches(':checked');}"
        "function on(){return check.matches(':checked') && panel.className==='extra';}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t check = node_id(view, "check"), link = node_id(view, "panel");
    assert(view->doc.has_checked);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    truth(realm, "off");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) check_frame(view, link, 0, zoom, density);
    observer state = {.realm = realm, .check = check, .link = link};
    sb_view_set_event_handler(view, observe, &state);
    assert(!sb_view_activate(view, check) && !sb_view_checked(view, check));
    assert(state.clicks == 1 && !state.inputs && !state.changes);
    truth(realm, "off");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(!strcmp(view->doc.nodes[link].classes, "extra"));
    check_frame(view, link, 0, 100, 1);
    assert(!sb_view_activate(view, check) && sb_view_checked(view, check));
    assert(state.clicks == 2 && state.inputs == 1 && state.changes == 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    truth(realm, "on");
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) check_frame(view, link, 1, zoom, density);
    size_t old_limit = view->limits.memory_bytes;
    const sb_command *old_commands = view->layout.commands;
    view->limits.memory_bytes = view->used;
    assert(sb_view_activate(view, check) == -1 && sb_view_checked(view, check));
    assert(view->layout.commands == old_commands && state.clicks == 2);
    view->limits.memory_bytes = old_limit;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_activate(view, check) == -1 && sb_view_checked(view, check));
    assert(view->doc.nodes[link].style.background == 0x0000ff && state.clicks == 2);
    view->style_budget = NULL;
    sb_view_set_event_handler(view, NULL, NULL);
    check_frame(view, link, 1, 100, 1);
    assert(!sb_view_activate(view, check) && !sb_view_checked(view, check));
    truth(realm, "off");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    media_case();
    selection_case();
    puts("checked selector passed");
}
