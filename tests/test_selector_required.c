#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    }
    assert(!"missing node");
    return 0;
}

static void check_bool(sb_script_realm *realm, const char *name, sb_script_status status) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == status);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void frame(sb_view *view, int active, int zoom, int density) {
    int scale = zoom / 100;
    int width = 80 * scale;
    int height = 40 * scale;
    int stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels && !sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, height}, 0));
    int unit = scale * density;
    assert(pixels[(size_t)5 * unit * stride + 30 * unit] == (active ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void style_and_query(void) {
    const char html[] = "<style>body{margin:0}input:required{color:red}input:optional{color:blue}"
        ".card{width:40px;height:20px;background:green}.card:has(> input:required){background:red}"
        ".card.active:has(> input:required){background:blue}</style>"
        "<div id=card class=card><input id=check type=checkbox required></div>"
        "<input id=field required><input id=optional><input id=disabled disabled required>"
        "<input id=readonly readonly required><input id=hidden type=HIDDEN required>"
        "<input id=submit type=submit required><input id=reset type=reset required>"
        "<input id=buttonInput type=button required><input id=imageInput type=image required><input id=range type=range required>"
        "<input id=color type=color required><input id=unknown type=bogus required>"
        "<input id=email type=email required><input id=radio type=radio required><input id=file type=file required>"
        "<input id=falseRequired required=false><select id=select required><option id=option>x</option></select>"
        "<select id=optionalSelect><option>y</option></select><textarea id=textarea required></textarea>"
        "<button id=button required>ok</button><fieldset id=fieldset disabled><input id=inField required></fieldset>"
        "<div id=plain required></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "field")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "optional")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "hidden")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "inField")].style.color == 0xff0000);
    const char script[] = "function by(id){return document.getElementById(id);}function checks(){return "
        "by('check').matches(':required') && !by('check').matches(':optional') && "
        "by('field').matches(':REQUIRED') && by('optional').matches(':optional') && "
        "by('disabled').matches(':required') && by('readonly').matches(':required') && "
        "by('hidden').matches(':optional') && !by('hidden').matches(':required') && "
        "by('submit').matches(':optional') && by('reset').matches(':optional') && "
        "by('buttonInput').matches(':optional') && by('imageInput').matches(':optional') && by('range').matches(':optional') && "
        "by('color').matches(':optional') && by('unknown').matches(':required') && "
        "by('email').matches(':required') && by('radio').matches(':required') && by('file').matches(':required') && "
        "by('falseRequired').matches(':required') && by('select').matches(':required') && "
        "by('optionalSelect').matches(':optional') && by('textarea').matches(':required') && "
        "by('button').matches(':optional') && !by('button').matches(':required') && "
        "!by('fieldset').matches(':required') && !by('fieldset').matches(':optional') && "
        "!by('option').matches(':required') && !by('option').matches(':optional') && "
        "by('inField').matches(':required') && !by('plain').matches(':required') && "
        "!by('plain').matches(':optional') && by('field').matches(':not(:optional)') && "
        "document.querySelector('.card:has(> input:required)')===by('card');}"
        "function bad(){return by('check').matches(':required()');}";
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check_bool(realm, "checks", SB_SCRIPT_OK);
    check_bool(realm, "bad", SB_SCRIPT_SYNTAX);
    size_t card = index_of(view, "card");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, card, state == 1 ? "card active" : "card", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) frame(view, state == 1, zoom, density);
        check_bool(realm, "checks", SB_SCRIPT_OK);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static size_t attribute_page(char *html, size_t capacity, int required_first) {
    size_t used = (size_t)snprintf(html, capacity, "<style>textarea:required{color:red}</style><textarea%s",
                                   required_first ? " required" : "");
    for (int i = 0; i < 120; ++i)
        used += (size_t)snprintf(html + used, capacity - used, " a%d=x", i);
    used += (size_t)snprintf(html + used, capacity - used, "%s></textarea>", required_first ? "" : " required");
    assert(used < capacity);
    return used;
}

static size_t attribute_cost(int required_first) {
    char html[4096];
    size_t used = attribute_page(html, sizeof html, required_first);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view);
    sb_style_budget budget = {.remaining = 10000000, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(!sb_view_load_html(view, html, used));
    size_t cost = 10000000 - budget.remaining;
    view->style_budget = NULL;
    sb_view_destroy(view);
    return cost;
}

int main(void) {
    style_and_query();
    size_t near = attribute_cost(1), far = attribute_cost(0);
    assert(far > near + 100);
    char html[4096];
    size_t used = attribute_page(html, sizeof html, 0);
    sb_view *view = sb_srvrui_create(NULL);
    const char original[] = "<p>Original</p>";
    assert(view && !sb_view_load_html(view, original, strlen(original)) && !sb_view_layout(view, 80));
    sb_style_budget budget = {.remaining = far - 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_load_html(view, html, used) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(strstr(sb_view_text(view), "Original"));
    view->style_budget = NULL;
    sb_view_destroy(view);
    puts("required selectors passed");
}
