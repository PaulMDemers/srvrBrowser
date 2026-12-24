#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (view->doc.nodes[i].tag && !strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    return view;
}

static int matches(sb_view *view, size_t node, const char *selector) {
    char text[256];
    assert(strlen(selector) < sizeof text);
    strcpy(text, selector);
    sb_arena scratch = {.view = view};
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = node};
    size_t found = SIZE_MAX;
    int status = sb_css_query(&view->doc, &scratch, text, &query, &found);
    sb_release(&scratch);
    assert(status == 1);
    return found == node;
}

/* Execute the original seven WPT style assertions without testharness.js. */
static void wpt(const char *directory) {
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/placeholder-shown.html", directory);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t length = fread(html, 1, sizeof html - 1, file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    html[length] = 0;
    sb_view *view = page(html);
    for (int i = 1; i <= 7; ++i) {
        char id[8];
        snprintf(id, sizeof id, "t%d", i);
        uint32_t color = view->doc.nodes[node_id(view, id)].style.color;
        if (color != 0x008000) fprintf(stderr, "WPT %s expected green, got %06x\n", id, color);
        assert(color == 0x008000);
    }
    sb_view_destroy(view);
}

static void static_states(void) {
    const char html[] = "<input id=text placeholder=example><input id=empty placeholder=''>"
        "<input id=none><input id=filled placeholder=x value=x>"
        "<input id=disabled placeholder=x disabled><input id=readonly placeholder=x readonly>"
        "<input id=search type=search placeholder=x><input id=url type=url placeholder=x>"
        "<input id=tel type=tel placeholder=x><input id=email type=email placeholder=x>"
        "<input id=password type=password placeholder=x><input id=number type=number placeholder=x>"
        "<input id=date type=date placeholder=x><input id=check type=checkbox placeholder=x>"
        "<input id=button type=button placeholder=x><input id=unknown type=bogus placeholder=x>"
        "<textarea id=area placeholder=x></textarea><textarea id=areaFull placeholder=x>content</textarea>"
        "<textarea id=areaEmpty placeholder=''></textarea>";
    sb_view *view = page(html);
    const char *yes[] = {"text", "empty", "disabled", "readonly", "search", "url", "tel", "email",
                         "password", "number", "unknown", "area", "areaEmpty"};
    const char *no[] = {"none", "filled", "date", "check", "button", "areaFull"};
    for (size_t i = 0; i < sizeof yes / sizeof yes[0]; ++i)
        assert(matches(view, node_id(view, yes[i]), ":placeholder-shown"));
    for (size_t i = 0; i < sizeof no / sizeof no[0]; ++i)
        assert(!matches(view, node_id(view, no[i]), ":placeholder-shown"));
    assert(matches(view, node_id(view, "text"), ":is(:placeholder-shown,.absent)"));
    sb_view_destroy(view);
}

typedef struct { size_t field, link; int inputs; bool check_selection; } observer;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    observer *state = context;
    if (event->target == state->field && event->type == SB_INPUT && event->phase == SB_AT_TARGET) {
        ++state->inputs;
        int empty = !*sb_view_field_value(view, state->field);
        assert(matches((sb_view *)view, state->field, ":placeholder-shown") == empty);
        assert(view->doc.nodes[state->link].style.background == (empty ? 0xff0000 : 0x0000ff));
        if (!empty && state->check_selection) {
            size_t length = 0;
            assert(!sb_view_selection(view, &length) && !length);
        }
    }
    return 0;
}

static const sb_command *link_text(const sb_view *view, size_t link) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *command = &view->layout.commands[i];
        if (command->op == SB_TEXT && command->link == link && command->text && !strcmp(command->text, "Go"))
            return command;
    }
    assert(!"missing link text");
    return NULL;
}

static void frame(sb_view *view, size_t link, size_t hidden, int filled, int zoom, int density) {
    int scale = zoom / 100, width = 100 * scale, height = 100 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    const sb_command *text = link_text(view, link);
    assert(text->x == (filled ? 30 : 0) * scale);
    assert(sb_view_target_at(view, text->x + scale, text->y + scale) == link);
    assert((sb_view_link_y(view, hidden) < 0) == filled);
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    assert(pixels[(size_t)(text->y + 2 * scale) * density * stride +
                  (text->x + 35 * scale) * density] == (filled ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void live(void) {
    const char html[] = "<style>body{margin:0}input{display:block}a{display:block;width:40px;height:20px;"
        "background:red}input:not(:placeholder-shown) + a{margin-left:30px;background:blue}"
        "input:not(:placeholder-shown) ~ #hidden{display:none}"
        "body:has(> input:placeholder-shown) #link{color:green}</style><body id=body>"
        "<input id=field placeholder=x><a id=link href='#go'>Go</a><a id=hidden href='#hidden'>Hidden</a>"
        "<input id=check type=checkbox>";
    sb_view *view = page(html);
    size_t field = node_id(view, "field"), link = node_id(view, "link"), hidden = node_id(view, "hidden");
    assert(view->doc.has_placeholder && !view->doc.has_checked && !view->doc.has_validity);
    assert(matches(view, node_id(view, "body"), ":has(> input:placeholder-shown)"));
    assert(!sb_document_update(view, link, "active", NULL) && view->doc.has_placeholder);
    unsigned before = view->reflows;
    assert(!sb_view_activate(view, node_id(view, "check")) && view->reflows == before);
    assert(!sb_view_focus(view, field));
    observer state = {.field = field, .link = link};
    sb_view_set_event_handler(view, observe, &state);
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, link, hidden, 0, zoom, density);
    assert(!sb_view_field_preedit(view, "x") && view->composing);
    assert(matches(view, field, ":placeholder-shown") && !*sb_view_field_value(view, field));
    assert(!sb_view_field_preedit(view, NULL) && !view->composing);
    const char *plain = sb_view_text(view), *selected = strstr(plain, "Hidden");
    assert(selected && !sb_view_select(view, (size_t)(selected - plain), (size_t)(selected - plain) + 6));
    state.check_selection = true;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_field_insert(view, "x") == -1 && !*sb_view_field_value(view, field));
    assert(!state.inputs && view->doc.nodes[link].style.background == 0xff0000);
    size_t selection_length = 0;
    assert(sb_view_selection(view, &selection_length) && selection_length == 6);
    view->style_budget = NULL;
    size_t limit = view->limits.memory_bytes;
    view->limits.memory_bytes = view->used;
    assert(sb_view_field_insert(view, "x") == -1 && !*sb_view_field_value(view, field));
    assert(!state.inputs && view->doc.nodes[link].style.background == 0xff0000);
    assert(sb_view_selection(view, &selection_length) && selection_length == 6);
    view->limits.memory_bytes = limit;
    assert(!sb_view_field_insert(view, "x") && state.inputs == 1);
    assert(!matches(view, field, ":placeholder-shown"));
    assert(!matches(view, node_id(view, "body"), ":has(> input:placeholder-shown)"));
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) frame(view, link, hidden, 1, zoom, density);
    assert(!sb_view_field_select(view, 0, 1) && !sb_view_field_insert(view, "") && state.inputs == 2);
    assert(matches(view, field, ":placeholder-shown"));
    frame(view, link, hidden, 0, 100, 1);
    sb_view_destroy(view);
}

static void media_changes(void) {
    const char html[] = "<style>@media (min-width:120px){input:placeholder-shown + a{background:red}}"
        "a{display:block;width:20px;height:10px;background:blue}</style>"
        "<input id=field placeholder=x><a id=link href='#go'>Go</a>";
    sb_view *view = page(html);
    size_t field = node_id(view, "field"), link = node_id(view, "link");
    assert(view->doc.has_media && !view->doc.has_placeholder);
    assert(!sb_view_focus(view, field));
    unsigned before = view->reflows;
    assert(!sb_view_field_insert(view, "x") && view->reflows == before);
    assert(!sb_view_layout(view, 150) && view->doc.has_placeholder);
    assert(!sb_view_field_select(view, 0, 1) && !sb_view_field_insert(view, ""));
    assert(view->doc.nodes[link].style.background == 0xff0000);
    assert(!sb_view_layout(view, 100) && !view->doc.has_placeholder);
    before = view->reflows;
    assert(!sb_view_field_insert(view, "x") && view->reflows == before);
    sb_view_destroy(view);
}

static unsigned cancel_click(void *context, const sb_view *view, const sb_event *event) {
    (void)context;
    (void)view;
    return event->type == SB_CLICK && event->phase == SB_AT_TARGET ? SB_PREVENT_DEFAULT : 0;
}

static void checkbox_rollback(void) {
    const char html[] = "<style>input:checked + span{color:red}"
        "#field:placeholder-shown + a{background:red}</style>"
        "<input id=check type=checkbox><span>Check</span>"
        "<input id=field placeholder=x><a id=link href='#go'>Go</a>";
    sb_view *view = page(html);
    size_t check = node_id(view, "check"), field = node_id(view, "field");
    assert(view->doc.has_checked && view->doc.has_placeholder);
    sb_view_set_event_handler(view, cancel_click, NULL);
    assert(!sb_view_activate(view, check) && !sb_view_checked(view, check));
    assert(view->doc.has_checked && view->doc.has_placeholder);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(!sb_view_focus(view, field) && !sb_view_field_insert(view, "x"));
    assert(!matches(view, field, ":placeholder-shown") && view->doc.has_placeholder);
    sb_view_destroy(view);
}

static void syntax_and_budget(void) {
    char html[4096];
    size_t length = (size_t)snprintf(html, sizeof html, "<input id=field ");
    for (int i = 0; i < 60; ++i)
        length += (size_t)snprintf(html + length, sizeof html - length, "data-a%d=x ", i);
    length += (size_t)snprintf(html + length, sizeof html - length, "placeholder=x>");
    assert(length < sizeof html);
    sb_view *view = page(html);
    size_t field = node_id(view, "field"), found = SIZE_MAX;
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = field};
    sb_arena scratch = {.view = view};
    char invalid[] = ":placeholder-shown()";
    assert(sb_css_query(&view->doc, &scratch, invalid, &query, &found) == 0);
    sb_release(&scratch);
    char selector[] = ":placeholder-shown";
    sb_style_budget budget = {.remaining = 20, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1);
    assert(view->error && !strcmp(view->error, "CSS work limit exceeded"));
    sb_release(&scratch);
    view->style_budget = NULL;
    sb_view_destroy(view);
}

static void nested_dependencies(void) {
    const char html[] = "<style>@media (min-width:120px){"
        ".scope:has(> input:is(:checked,:invalid,:placeholder-shown)){background:red}}</style>"
        "<div class=scope><input placeholder=x><input type=checkbox></div>";
    sb_view *view = page(html);
    assert(!view->doc.has_checked && !view->doc.has_validity && !view->doc.has_placeholder);
    assert(!sb_view_layout(view, 150));
    assert(view->doc.has_checked && view->doc.has_validity && view->doc.has_placeholder);
    assert(!sb_view_layout(view, 100));
    assert(!view->doc.has_checked && !view->doc.has_validity && !view->doc.has_placeholder);
    sb_view_destroy(view);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    wpt(argv[1]);
    static_states();
    live();
    media_changes();
    checkbox_rollback();
    syntax_and_budget();
    nested_dependencies();
    puts("placeholder selector passed");
}
