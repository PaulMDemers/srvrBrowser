#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Live validity support. Run modes separately so
 * unsupported syntax, initial matching, events and rollback remain visible. */
static int failures;
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    fprintf(stderr, "missing node %s\n", id);
    abort();
}

static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 120));
    return view;
}

static void matches(sb_view *view, size_t node, const char *selector, int expected) {
    char text[256];
    size_t length = strlen(selector);
    assert(length < sizeof text);
    memcpy(text, selector, length + 1);
    sb_arena scratch = {.view = view};
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = node};
    size_t found = SIZE_MAX;
    int status = sb_css_query(&view->doc, &scratch, text, &query, &found);
    if (status != 1 || (found == node) != expected) {
        fprintf(stderr, "%s on %s: status=%d match=%d expected=%d\n", selector,
                view->doc.nodes[node].id, status, found == node, expected);
        ++failures;
    }
    sb_release(&scratch);
}

static void color(sb_view *view, size_t card, uint32_t expected) {
    uint32_t actual = view->doc.nodes[card].style.background;
    if (actual != expected) {
        fprintf(stderr, "%s background=%06x expected=%06x\n", view->doc.nodes[card].id, actual, expected);
        ++failures;
    }
}

static const char card_css[] = "<style>body{margin:0}.card{width:40px;height:20px;background:gray}"
    ".card:has(> input:invalid),.card:has(> select:invalid){background:red}"
    ".card:has(> input:valid),.card:has(> select:valid){background:green}</style>";

static sb_view *card_page(const char *control) {
    char html[2048];
    int n = snprintf(html, sizeof html, "%s<form id=form novalidate><div id=card class=card>%s</div></form>",
                     card_css, control);
    assert(n > 0 && (size_t)n < sizeof html);
    return page(html);
}

static void render_card(sb_view *view, size_t card, uint32_t expected, int zoom, int density) {
    int scale = zoom / 100, width = 120 * scale, height = 80 * scale, stride = width * density;
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    const sb_command *fill = NULL;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->node == card) fill = c;
    }
    if (!fill) { fprintf(stderr, "missing card fill\n"); ++failures; return; }
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int x = fill->x + 30 * scale, y = fill->y + 5 * scale;
    assert(x >= 0 && x < width && y >= 0 && y < height);
    CHECK(pixels[(size_t)y * density * stride + x * density] == expected);
    free(pixels);
}

/* These checks pass before validity selectors exist and ensure the fixture's
 * user-edit and selection paths actually change the represented controls. */
static void controls(void) {
    sb_view *view = card_page("<input id=control type=checkbox required>");
    size_t input = node_id(view, "control");
    CHECK(sb_view_value_missing(view, input) == 1);
    CHECK(!sb_view_activate(view, input));
    CHECK(sb_view_checked(view, input) == 1 && !sb_view_value_missing(view, input));
    sb_view_destroy(view);

    view = card_page("<input id=control required>");
    input = node_id(view, "control");
    CHECK(sb_view_value_missing(view, input) == 1);
    CHECK(!sb_view_focus(view, input) && !sb_view_field_insert(view, "x"));
    CHECK(!strcmp(sb_view_field_value(view, input), "x") && !sb_view_value_missing(view, input));
    sb_view_destroy(view);

    view = card_page("<select id=control required><option value=''>Pick</option><option value=x>X</option></select>");
    input = node_id(view, "control");
    CHECK(sb_view_value_missing(view, input) == 1);
    CHECK(!sb_view_choose(view, input, 1));
    CHECK(sb_view_selected_index(view, input) == 1 && !sb_view_value_missing(view, input));
    sb_view_destroy(view);
}

static void initial(void) {
    const char html[] = "<style>.card{background:gray}.card:has(> input:invalid){background:red}"
        ".card:has(> input:valid){background:green}</style><form id=form novalidate>"
        "<div id=missingCard class=card><input id=missing type=checkbox required></div>"
        "<div id=checkedCard class=card><input id=checked type=checkbox required checked></div>"
        "<div id=disabledCard class=card><input id=disabled type=checkbox required disabled></div>"
        "<input id=read required readonly><input id=field required><input id=filled required value=x>"
        "<button id=button>Submit</button><button id=disabledButton disabled>Disabled</button>"
        "<input id=hidden type=hidden required><textarea id=area required></textarea></form><div id=plain></div>";
    sb_view *view = page(html);
    size_t form = node_id(view, "form"), missing = node_id(view, "missing");
    matches(view, missing, ":invalid", 1);
    matches(view, missing, ":valid", 0);
    matches(view, node_id(view, "checked"), ":valid", 1);
    matches(view, node_id(view, "checked"), ":invalid", 0);
    matches(view, node_id(view, "field"), ":invalid", 1);
    matches(view, node_id(view, "filled"), ":valid", 1);
    matches(view, node_id(view, "area"), ":invalid", 1);
    matches(view, node_id(view, "button"), ":valid", 1);
    const char *excluded[] = {"read", "disabled", "disabledButton", "hidden", "plain"};
    for (size_t i = 0; i < sizeof excluded / sizeof excluded[0]; ++i) {
        matches(view, node_id(view, excluded[i]), ":valid", 0);
        matches(view, node_id(view, excluded[i]), ":invalid", 0);
    }
    matches(view, form, ":invalid", 1); /* novalidate affects submission, not CSS. */
    matches(view, form, ":valid", 0);
    matches(view, node_id(view, "missingCard"), ":has(> input:invalid)", 1);
    color(view, node_id(view, "missingCard"), 0xff0000);
    color(view, node_id(view, "checkedCard"), 0x008000);
    color(view, node_id(view, "disabledCard"), 0x808080);
    sb_view_destroy(view);
}

typedef struct {
    size_t control, card;
    int clicks, inputs, changes;
    bool cancel;
} observer;

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    observer *o = context;
    if (event->target != o->control || event->phase != SB_AT_TARGET) return 0;
    if (event->type == SB_CLICK) ++o->clicks;
    else if (event->type == SB_INPUT) ++o->inputs;
    else if (event->type == SB_CHANGE) ++o->changes;
    else return 0;
    CHECK(!sb_view_value_missing(view, o->control));
    matches((sb_view *)view, o->control, ":valid", 1);
    matches((sb_view *)view, o->control, ":invalid", 0);
    color((sb_view *)view, o->card, 0x008000);
    if (event->type == SB_CLICK && o->cancel) return SB_PREVENT_DEFAULT;
    return 0;
}

static void checkbox(void) {
    sb_view *view = card_page("<input id=control type=checkbox required>");
    size_t input = node_id(view, "control"), card = node_id(view, "card");
    observer state = {.control = input, .card = card, .cancel = true};
    sb_view_set_event_handler(view, observe, &state);
    matches(view, input, ":invalid", 1);
    color(view, card, 0xff0000);
    CHECK(!sb_view_activate(view, input) && !sb_view_checked(view, input));
    CHECK(state.clicks == 1 && !state.inputs && !state.changes);
    matches(view, input, ":invalid", 1);
    color(view, card, 0xff0000);
    state.cancel = false;
    CHECK(!sb_view_activate(view, input) && sb_view_checked(view, input));
    CHECK(state.clicks == 2 && state.inputs == 1 && state.changes == 1);
    matches(view, input, ":valid", 1);
    for (int zoom = 100; zoom <= 200; zoom += 100)
        for (int density = 1; density <= 2; ++density) render_card(view, card, 0x008000, zoom, density);
    sb_view_destroy(view);
}

static void text_field(void) {
    sb_view *view = card_page("<input id=control required>");
    size_t input = node_id(view, "control"), card = node_id(view, "card");
    observer state = {.control = input, .card = card};
    sb_view_set_event_handler(view, observe, &state);
    matches(view, input, ":invalid", 1);
    color(view, card, 0xff0000);
    CHECK(!sb_view_focus(view, input) && !sb_view_field_insert(view, "x"));
    CHECK(state.inputs == 1 && !sb_view_value_missing(view, input));
    matches(view, input, ":valid", 1);
    color(view, card, 0x008000);
    sb_view_set_event_handler(view, NULL, NULL);
    CHECK(!sb_view_field_select(view, 0, 1) && !sb_view_field_insert(view, ""));
    matches(view, input, ":invalid", 1);
    color(view, card, 0xff0000);
    sb_view_destroy(view);

    /* Initial markup does not trigger minlength until a user edit. */
    view = card_page("<input id=control minlength=3 value=x>");
    input = node_id(view, "control");
    card = node_id(view, "card");
    matches(view, input, ":valid", 1);
    color(view, card, 0x008000);
    CHECK(!sb_view_focus(view, input) && !sb_view_field_insert(view, "y"));
    CHECK(sb_view_value_too_short(view, input));
    matches(view, input, ":invalid", 1);
    color(view, card, 0xff0000);
    CHECK(!sb_view_field_insert(view, "z"));
    matches(view, input, ":valid", 1);
    color(view, card, 0x008000);
    sb_view_destroy(view);
}

static void select_control(void) {
    sb_view *view = card_page("<select id=control required><option id=empty value=''>Pick</option>"
                              "<option id=option value=x>X</option></select>");
    size_t input = node_id(view, "control"), card = node_id(view, "card");
    observer state = {.control = input, .card = card};
    sb_view_set_event_handler(view, observe, &state);
    matches(view, input, ":invalid", 1);
    matches(view, node_id(view, "option"), ":valid", 0);
    color(view, card, 0xff0000);
    CHECK(!sb_view_choose(view, input, 1));
    CHECK(state.inputs == 1 && state.changes == 1 && !sb_view_value_missing(view, input));
    matches(view, input, ":valid", 1);
    color(view, card, 0x008000);
    sb_view_destroy(view);
}

static void groups(void) {
    const char html[] = "<form id=form><fieldset id=normal><input id=req required></fieldset>"
        "<fieldset id=disabled disabled><input id=disabledChild required>"
        "<legend><input id=legend required></legend></fieldset>"
        "<input id=radio1 type=radio name=g required><input id=radio2 type=radio name=g>"
        "<input id=radioDisabled type=radio name=g disabled></form>"
        "<form id=owner><input value=ok required></form><input id=outside form=owner required>";
    sb_view *view = page(html);
    matches(view, node_id(view, "form"), ":invalid", 1);
    matches(view, node_id(view, "normal"), ":invalid", 1);
    matches(view, node_id(view, "disabled"), ":invalid", 1); /* First legend's input participates. */
    matches(view, node_id(view, "disabledChild"), ":disabled", 1);
    matches(view, node_id(view, "disabledChild"), ":invalid", 0);
    matches(view, node_id(view, "disabledChild"), ":valid", 0);
    matches(view, node_id(view, "legend"), ":invalid", 1);
    matches(view, node_id(view, "radio1"), ":invalid", 1);
    matches(view, node_id(view, "radio2"), ":invalid", 1);
    matches(view, node_id(view, "radioDisabled"), ":invalid", 0);
    matches(view, node_id(view, "outside"), ":invalid", 1);
    matches(view, node_id(view, "owner"), ":invalid", 1);
    sb_view_destroy(view);
}

/* Chrome references: build-worker/validity-edge-reference.html. In
 * particular a disabled required radio still makes its group required, even
 * though that radio itself is barred from constraint validation. */
static void edge_groups(void) {
    const char html[] = "<div id=duplicate></div><form id=duplicate></form>"
        "<form id=f><fieldset id=fs><legend><input id=a required></legend>"
        "<input id=b required disabled></fieldset>"
        "<input id=r1 type=radio name=g required disabled><input id=r2 type=radio name=g>"
        "<input id=rr type=radio required readonly><input id=cb type=checkbox required readonly>"
        "<textarea id=ta required>ok</textarea><textarea id=tr required readonly></textarea>"
        "<button id=rb type=reset>reset</button><input id=img type=image>"
        "<input id=submit type=submit required></form>"
        "<input id=outside form=duplicate required><textarea id=ta2 form=f required></textarea>"
        "<form id=owner></form><textarea id=owned form=owner required></textarea>"
        "<div id=card><input id=q required></div>";
    sb_view *view = page(html);
    const char *invalid[] = {"f", "fs", "a", "r2", "outside", "ta2", "owner", "owned", "q"};
    const char *excluded[] = {"b", "r1", "rr", "cb", "tr", "rb", "img", "card"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        size_t node = node_id(view, invalid[i]);
        matches(view, node, ":invalid", 1);
        matches(view, node, ":valid", 0);
    }
    for (size_t i = 0; i < sizeof excluded / sizeof excluded[0]; ++i) {
        size_t node = node_id(view, excluded[i]);
        matches(view, node, ":invalid", 0);
        matches(view, node, ":valid", 0);
    }
    matches(view, node_id(view, "ta"), ":valid", 1);
    matches(view, node_id(view, "submit"), ":valid", 1);
    matches(view, node_id(view, "card"), ":has(> :is(input:invalid))", 1);
    matches(view, node_id(view, "card"), ":has(> :not(:valid))", 1);
    sb_view_destroy(view);
}

static void rollback(void) {
    sb_view *view = card_page("<input id=control type=checkbox required>");
    size_t input = node_id(view, "control"), card = node_id(view, "card");
    observer state = {.control = input, .card = card};
    sb_view_set_event_handler(view, observe, &state);
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    int status = sb_view_activate(view, input);
    CHECK(status == -1);
    CHECK(!sb_view_checked(view, input) && state.clicks == 0 && state.inputs == 0 && state.changes == 0);
    view->style_budget = NULL;
    color(view, card, 0xff0000);
    sb_view_destroy(view);
}

static unsigned selection_observe(void *context, const sb_view *view, const sb_event *event) {
    unsigned *clicks = context;
    if (event->type != SB_CLICK || event->phase != SB_AT_TARGET) return 0;
    ++*clicks;
    size_t length = 0;
    CHECK(!sb_view_selection(view, &length) && !length);
    const char *text = sb_view_text(view), *tail = strstr(text, "TAIL");
    CHECK(!strstr(text, "Original"));
    if (tail) CHECK(!sb_view_select((sb_view *)view, (size_t)(tail - text), (size_t)(tail - text) + 4));
    else ++failures;
    return SB_PREVENT_DEFAULT;
}

static void selection_rollback(void) {
    const char html[] = "<style>input:valid + p{display:none}</style>"
        "<input id=control type=checkbox required><p>Original</p><p>TAIL</p>";
    sb_view *view = page(html);
    size_t input = node_id(view, "control");
    const char *text = sb_view_text(view), *original = strstr(text, "Original");
    assert(original && !sb_view_select(view, (size_t)(original - text), (size_t)(original - text) + 8));
    unsigned clicks = 0;
    sb_view_set_event_handler(view, selection_observe, &clicks);
    CHECK(!sb_view_activate(view, input) && !sb_view_checked(view, input) && clicks == 1);
    size_t length = 0;
    const char *selected = sb_view_selection(view, &length);
    CHECK(selected && length == 8 && !memcmp(selected, "Original", 8));
    sb_view_destroy(view);
}

static void syntax_controls(void) {
    sb_view *view = page("<input id=control required>");
    size_t input = node_id(view, "control");
    const char *selectors[] = {":valid()", ":invalid()", ":valid(foo)", ":invalid(foo)"};
    for (size_t i = 0; i < sizeof selectors / sizeof selectors[0]; ++i) {
        char text[64];
        strcpy(text, selectors[i]);
        sb_arena scratch = {.view = view};
        sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = input};
        size_t found = SIZE_MAX;
        CHECK(sb_css_query(&view->doc, &scratch, text, &query, &found) == 0);
        sb_release(&scratch);
    }
    sb_view_destroy(view);
}

static void field_rollback(void) {
    sb_view *view = card_page("<input id=control required>");
    size_t input = node_id(view, "control"), card = node_id(view, "card");
    observer state = {.control = input, .card = card};
    sb_view_set_event_handler(view, observe, &state);
    CHECK(!sb_view_focus(view, input));
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    int status = sb_view_field_insert(view, "x");
    CHECK(status == -1);
    CHECK(!strcmp(sb_view_field_value(view, input), "") && state.inputs == 0);
    view->style_budget = NULL;
    color(view, card, 0xff0000);
    sb_view_destroy(view);
}

static bool cancelled(void *context) {
    ++*(unsigned *)context;
    return true;
}

static void budget_case(void) {
    char html[8192];
    size_t used = (size_t)snprintf(html, sizeof html, "<form id=form>");
    for (int i = 0; i < 80; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "<input value=x required>");
    used += (size_t)snprintf(html + used, sizeof html - used, "<input required></form>");
    assert(used < sizeof html);
    sb_view *view = page(html);
    size_t form = node_id(view, "form"), found = SIZE_MAX;
    sb_selector_query query = {.mode = SB_QUERY_MATCHES, .scope = form};
    sb_arena scratch = {.view = view};
    char selector[] = ":invalid";
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    CHECK(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1);
    const char *error = sb_view_error(view);
    CHECK(error && !strcmp(error, "CSS work limit exceeded"));
    sb_release(&scratch);
    view->error = NULL;
    unsigned polls = 0;
    budget = (sb_style_budget){.remaining = 10000000, .until_poll = 1, .cancelled = cancelled, .context = &polls};
    found = SIZE_MAX;
    CHECK(sb_css_query(&view->doc, &scratch, selector, &query, &found) == -1 && polls == 1);
    error = sb_view_error(view);
    CHECK(error && !strcmp(error, "CSS matching cancelled"));
    sb_release(&scratch);
    view->style_budget = NULL;
    sb_view_destroy(view);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "all";
    if (!strcmp(mode, "all") || !strcmp(mode, "controls")) controls();
    if (!strcmp(mode, "all") || !strcmp(mode, "initial")) initial();
    if (!strcmp(mode, "all") || !strcmp(mode, "checkbox")) checkbox();
    if (!strcmp(mode, "all") || !strcmp(mode, "text")) text_field();
    if (!strcmp(mode, "all") || !strcmp(mode, "select")) select_control();
    if (!strcmp(mode, "all") || !strcmp(mode, "groups")) {
        groups();
        edge_groups();
    }
    if (!strcmp(mode, "all") || !strcmp(mode, "rollback")) rollback();
    if (!strcmp(mode, "all") || !strcmp(mode, "field_rollback")) field_rollback();
    if (!strcmp(mode, "all") || !strcmp(mode, "selection")) selection_rollback();
    if (!strcmp(mode, "all") || !strcmp(mode, "syntax")) syntax_controls();
    if (!strcmp(mode, "all") || !strcmp(mode, "budget")) budget_case();
    if (failures) fprintf(stderr, "%s: %d validity checks failed\n", mode, failures);
    else printf("%s validity checks passed\n", mode);
    return failures ? 1 : 0;
}
