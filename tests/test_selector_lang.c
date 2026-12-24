#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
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

static void html_case(void) {
    const char html[] = "<style>body{margin:0}p{margin:0;width:10px;height:10px;background:green}"
        "p:lang(en){background:red}p:lang(fr){background:blue}"
        "#a:not(:lang(fr)){border:1px solid red}#a:lang(\\65 n){width:11px}"
        "#a:lang(en-US){height:11px}#c:lang(en){width:99px}"
        "p:lang(en,fr){height:99px}</style>"
        "<div lang=EN-us><p id=a></p><div lang=fr-CA><p id=b></p></div>"
        "<div lang=''><p id=c></p></div></div><p id=d xml:lang=fr></p>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    const sb_style *a = &view->doc.nodes[index_of(view, "a")].style;
    const sb_style *b = &view->doc.nodes[index_of(view, "b")].style;
    const sb_style *c = &view->doc.nodes[index_of(view, "c")].style;
    const sb_style *d = &view->doc.nodes[index_of(view, "d")].style;
    assert(a->background == 0xff0000 && a->width == 11 && a->height == 11 && a->border == 1);
    assert(b->background == 0x0000ff && b->height == 10);
    assert(c->background == 0x008000 && c->width == 10 && c->height == 10);
    assert(d->background == 0x008000);
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        int scale = zoom / 100, width = 80 * scale;
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
        for (int density = 1; density <= 2; ++density) {
            int stride = width * density, unit = scale * density;
            uint32_t *pixels = calloc((size_t)stride * width * density, sizeof *pixels);
            assert(pixels);
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, width, width, stride, density));
            assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, width}, 0));
            assert(pixels[(size_t)2 * unit * stride + 2 * unit] == 0xff0000);
            assert(pixels[(size_t)14 * unit * stride + 2 * unit] == 0x0000ff);
            assert(pixels[(size_t)24 * unit * stride + 2 * unit] == 0x008000);
            free(pixels);
        }
    }
    const char script[] = "let a=document.getElementById('a'),b=document.getElementById('b'),"
        "c=document.getElementById('c'),d=document.getElementById('d');"
        "function matches(){return a.matches(':lang(en)') && a.matches(':LANG(EN-us)') && "
        "a.matches(':lang(\\\\65 n)') && !a.matches(':lang(fr)') && b.matches(':lang(fr)') && "
        "!a.matches(':lang(e)') && !a.matches(':lang(en-u)') && "
        "a.matches(':is(:lang(en),.absent)') && !b.matches(':lang(en)') && "
        "b.matches(':not(:lang(en))') && !c.matches(':lang(en)') && !d.matches(':lang(fr)') && "
        "document.querySelector('p:lang(fr)')===b && b.closest('div:lang(fr)')!==null && "
        "b.closest('div:has(> p:lang(fr))')!==null;}"
        "function badList(){return a.matches(':lang(en,fr)');}"
        "function badEmpty(){return a.matches(':lang()');}"
        "function badSpace(){return a.matches(':lang(en fr)');}";
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check_bool(realm, "matches", SB_SCRIPT_OK);
    check_bool(realm, "badList", SB_SCRIPT_SYNTAX);
    check_bool(realm, "badEmpty", SB_SCRIPT_SYNTAX);
    check_bool(realm, "badSpace", SB_SCRIPT_SYNTAX);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void xhtml_case(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml' lang='fr'>"
        "<head><style>p:lang(fr){color:red}p:lang(de){color:blue}p:lang(en){color:green}</style></head>"
        "<body><p id='a'/><div lang='de'><p id='b'/></div><div lang=''><p id='c'/></div></body></html>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 80));
    assert(view->doc.nodes[index_of(view, "a")].style.color == 0xff0000);
    assert(view->doc.nodes[index_of(view, "b")].style.color == 0x0000ff);
    assert(view->doc.nodes[index_of(view, "c")].style.color == 0);
    sb_view_destroy(view);
}

static size_t deep_page(char *html, size_t capacity, int at_leaf) {
    size_t used = (size_t)snprintf(html, capacity, "<style>span:lang(en){color:red}</style><div%s>",
                                   at_leaf ? "" : " lang=en");
    for (int i = 0; i < 80; ++i) used += (size_t)snprintf(html + used, capacity - used, "<div>");
    used += (size_t)snprintf(html + used, capacity - used, "<span%s></span>", at_leaf ? " lang=en" : "");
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
    html_case();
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
    puts("language selector passed");
}
