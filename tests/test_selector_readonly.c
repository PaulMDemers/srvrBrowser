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
    const char html[] = "<style>body{margin:0}input:read-write{color:red}input:read-only{color:blue}"
        ".card{width:40px;height:20px;background:green}.card input{width:10px}"
        ".card:has(> input:read-only){background:red}.card.active:has(> input:read-only){background:blue}"
        "#edit span:read-write{color:red}#edit span:read-only{color:blue}</style>"
        "<div id=card class=card><input id=readonly readonly></div>"
        "<input id=field><input id=disabled disabled><input id=check type=checkbox>"
        "<input id=hidden type=HIDDEN><input id=email type=email><input id=number type=number>"
        "<input id=unknown type=bogus><input id=radio type=radio><input id=file type=file>"
        "<input id=range type=range><input id=color type=color><input id=buttonInput type=button>"
        "<input id=date type=date><input id=password type=password><input id=falseReadonly readonly=false>"
        "<textarea id=area></textarea><textarea id=readArea readonly></textarea>"
        "<textarea id=disabledArea disabled></textarea><div id=plain></div>"
        "<fieldset disabled><legend><input id=legendInput></legend><input id=fieldDisabled></fieldset>"
        "<div id=edit contenteditable=true><span id=editable></span>"
        "<span id=invalid contenteditable=garbage></span><span id=stop contenteditable=false>"
        "<b id=stopped></b><i id=restart contenteditable=TRUE></i><input id=inside></span>"
        "<span id=plaintext contenteditable=plaintext-only></span><button id=editButton>Go</button>"
        "<input id=editCheck type=checkbox contenteditable=true></div>"
        "<div id=space contenteditable=' TRUE '><span id=spaceChild></span></div>"
        "<div id=empty contenteditable><span id=emptyChild></span></div>"
        "<div id=duplicate contenteditable=no contenteditable=true></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "readonly")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "field")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "fieldDisabled")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "editable")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "stop")].style.color == 0x0000ff);
    const char script[] = "function by(id){return document.getElementById(id);}function checks(){return "
        "by('field').matches(':read-write') && !by('field').matches(':read-only') && "
        "by('readonly').matches(':READ-ONLY') && by('disabled').matches(':read-only') && "
        "by('check').matches(':read-only') && by('hidden').matches(':read-only') && "
        "by('email').matches(':read-write') && by('number').matches(':read-write') && "
        "by('unknown').matches(':read-write') && by('radio').matches(':read-only') && "
        "by('file').matches(':read-only') && by('range').matches(':read-only') && "
        "by('color').matches(':read-only') && by('buttonInput').matches(':read-only') && "
        "by('date').matches(':read-write') && by('password').matches(':read-write') && "
        "by('falseReadonly').matches(':read-only') && by('area').matches(':read-write') && "
        "by('readArea').matches(':read-only') && by('disabledArea').matches(':read-only') && "
        "by('plain').matches(':read-only') && by('legendInput').matches(':read-write') && "
        "by('fieldDisabled').matches(':read-only') && by('edit').matches(':read-write') && "
        "by('editable').matches(':read-write') && by('invalid').matches(':read-write') && "
        "by('stop').matches(':read-only') && by('stopped').matches(':read-only') && "
        "by('restart').matches(':read-write') && by('inside').matches(':read-write') && "
        "by('plaintext').matches(':read-write') && by('editButton').matches(':read-write') && "
        "by('editCheck').matches(':read-only') && by('spaceChild').matches(':read-only') && "
        "by('emptyChild').matches(':read-write') && by('duplicate').matches(':read-only') && "
        "by('field').matches(':not(:read-only)') && "
        "document.querySelector('.card:has(> input:read-only)')===by('card');}"
        "function bad(){return by('field').matches(':read-only()');}";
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

static void xhtml_case(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head>"
        "<style>span:read-write{color:red}span:read-only{color:blue}</style></head>"
        "<body><div contenteditable='true'><span id='a'/><span id='b' contenteditable='false'/>"
        "<span id='c' CONTENTEDITABLE='false'/></div></body></html>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "a")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "b")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "c")].style.color == 0xff0000);
    sb_view_destroy(view);
}

static size_t deep_page(char *html, size_t capacity, int at_leaf) {
    size_t used = (size_t)snprintf(html, capacity, "<style>span:read-write{color:red}</style><div%s>",
                                   at_leaf ? "" : " contenteditable=true");
    for (int i = 0; i < 80; ++i) used += (size_t)snprintf(html + used, capacity - used, "<div>");
    used += (size_t)snprintf(html + used, capacity - used, "<span%s></span>",
                             at_leaf ? " contenteditable=true" : "");
    for (int i = 0; i < 81; ++i) used += (size_t)snprintf(html + used, capacity - used, "</div>");
    assert(used < capacity);
    return used;
}

static size_t deep_cost(int at_leaf) {
    char html[4096];
    size_t used = deep_page(html, sizeof html, at_leaf);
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
    xhtml_case();
    size_t near = deep_cost(1), far = deep_cost(0);
    assert(far > near + 80);
    char html[4096];
    size_t used = deep_page(html, sizeof html, 0);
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
    puts("read-only selectors passed");
}
