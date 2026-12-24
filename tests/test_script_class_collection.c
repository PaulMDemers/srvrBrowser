#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0}; sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected) fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected); if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static const sb_command *fill(sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void paint(sb_view *view, int changed) {
    enum { MAX_STRIDE = 403, MAX_ROWS = 80 };
    uint32_t pixels[MAX_STRIDE * MAX_ROWS];
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        int width = 100 * zoom, height = 20 * zoom, stride = width * density + 3;
        assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
        const sb_command *a = fill(view, "a"), *b = fill(view, "b");
        assert(a->w == (changed ? 20 : 10) * zoom && b->w == (changed ? 10 : 20) * zoom);
        int ay = a->y + 2 * zoom, by = b->y + 2 * zoom;
        size_t count = (size_t)stride * height * density;
        assert(count <= sizeof pixels / sizeof pixels[0]);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
        assert(pixels[(size_t)ay * density * stride + 15 * zoom * density] == (changed ? 0xcc0000 : 0xffffff));
        assert(pixels[(size_t)by * density * stride + 15 * zoom * density] == (changed ? 0xffffff : 0xcc0000));
        size_t first = sb_view_link_at(view, 15 * zoom, ay), second = sb_view_link_at(view, 15 * zoom, by);
        if (changed) { assert(first && !strcmp(sb_view_link_href(view, first), "first") && !second); }
        else { assert(!first && second && !strcmp(sb_view_link_href(view, second), "second")); }
        for (int y = 0; y < height * density; ++y)
            for (int x = width * density; x < stride; ++x) assert(pixels[(size_t)y * stride + x] == 0xaaaaaaaa);
    }
}
static void budget(void) {
    char html[20000]; size_t used = (size_t)snprintf(html, sizeof html, "<div id=p>");
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span class=x></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(snprintf(html + used, sizeof html - used, "</div>") > 0); used += 6;
    const char script[] = "let p=document.getElementById('p');let list=p.getElementsByClassName('x');"
        "function count(){return list.length;}function last(){return list[599];}function intact(){return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "count", SB_SCRIPT_LIMIT, 0);
    call(realm, "last", SB_SCRIPT_LIMIT, 0); call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<!doctype html><html class=common><head><style>body{margin:0;background:white}"
        ".box{display:block;width:20px;height:5px;background:#cc0000}.box.red{width:10px;background:#008800}"
        ".box a{display:block;width:100%;height:5px;background:inherit}.marker{display:none}</style></head>"
        "<body><div id=root class=common><div id=a class='box red common'><span id=child class='marker red common'></span>"
        "<a href=first></a></div><div id=b class='box common'><a href=second></a></div>"
        "<span id=unicode class='marker café'></span></div></body></html>";
    const char script[] = "let r=document.getElementById('root');let a=document.getElementById('a');"
        "let b=document.getElementById('b');let c=document.getElementById('child');let list;let within;"
        "function initial(){list=document.getElementsByClassName(' red \\t common red ');"
        "within=r.getElementsByClassName('common');return list.length===2 && list[0]===a && list.item(1)===c && "
        "within.length===3 && within[0]===a && within[1]===c && within[2]===b && "
        "document.getElementsByClassName('common')[0]===document.documentElement && "
        "r.getElementsByClassName('   ').length===0 && document.getElementsByClassName('Red').length===0 && "
        "document.getElementsByClassName(null).length===0 && document.getElementsByClassName(2).length===0 && "
        "r.getElementsByClassName('café')[0]===document.getElementById('unicode') && "
        "r.getElementsByClassName('CAFÉ').length===0 && "
        "list[2]===undefined && list.item(2)===null && list.namedItem('b')===null;}"
        "function change(){a.className='box common';b.className='box red common';"
        "return list.length===2 && list[0]===c && list[1]===b && list.namedItem('b')===b && within.length===3;}"
        "function persisted(){return list.length===2 && list[0]===c && list[1]===b && list.namedItem('b')===b && within.length===3;}"
        "function restore(){a.className='box red common';b.className='box common';"
        "return list.length===2 && list[0]===a && list[1]===c && list.namedItem('b')===null;}"
        "function detached(){let f=r.getElementsByClassName;try{f('x');}catch(e){return e.name==='TypeError';}return false;}"
        "function missing(){try{r.getElementsByClassName();}catch(e){return e.name==='TypeError';}return false;}"
        "function detachedItem(){let f=list.item;try{f(0);}catch(e){return e.name==='TypeError';}return false;}"
        "function detachedNamed(){let f=list.namedItem;try{f('a');}catch(e){return e.name==='TypeError';}return false;}"
        "function write(){list[0]=b;}"
        "function churn(){let i=0;while(i<80){let q=document.getElementsByClassName('none');i=i+1;}return list[1]===b;}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1);
    call(realm, "detachedItem", SB_SCRIPT_OK, 1); call(realm, "detachedNamed", SB_SCRIPT_OK, 1);
    paint(view, 0);
    call(realm, "change", SB_SCRIPT_OK, 1); paint(view, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "persisted", SB_SCRIPT_OK, 1);
    paint(view, 1); call(realm, "churn", SB_SCRIPT_OK, 1); call(realm, "write", SB_SCRIPT_TYPE, 0);
    call(realm, "persisted", SB_SCRIPT_OK, 1); call(realm, "restore", SB_SCRIPT_OK, 1); paint(view, 1);
    size_t limit = view->limits.commands; view->limits.commands = 1;
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT); view->limits.commands = limit;
    call(realm, "persisted", SB_SCRIPT_OK, 1); paint(view, 1);
    call(realm, "restore", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "initial", SB_SCRIPT_OK, 1); paint(view, 0);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "persisted", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("live class collection passed"); return 0;
}
