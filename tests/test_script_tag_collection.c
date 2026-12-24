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
    assert(status == expected);
    if (truth && (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1))
        fprintf(stderr, "%s: kind=%d number=%g\n", name, result.kind, result.number);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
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
    enum { MAX_STRIDE = 403, MAX_ROWS = 160 };
    uint32_t pixels[MAX_STRIDE * MAX_ROWS];
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        int width = 100 * zoom, height = 40 * zoom, stride = width * density + 3;
        assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
        const sb_command *a = fill(view, "a"), *b = fill(view, "b");
        assert(a->w == (changed ? 30 : 10) * zoom && b->w == (changed ? 30 : 10) * zoom);
        int ax = a->x + 5 * zoom, ay = a->y + 2 * zoom;
        int bx = b->x + 5 * zoom, by = b->y + 2 * zoom;
        size_t count = (size_t)stride * height * density; assert(count <= sizeof pixels / sizeof pixels[0]);
        for (size_t i = 0; i < count; ++i) pixels[i] = 0xaaaaaaaa;
        struct desk_canvas canvas; assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
        assert(pixels[(size_t)ay * density * stride + ax * density] == (changed ? 0xcc0000 : 0x008800));
        assert(pixels[(size_t)by * density * stride + bx * density] == (changed ? 0xcc0000 : 0x008800));
    }
}
static void budget(void) {
    char html[20000]; size_t used = (size_t)snprintf(html, sizeof html, "<div id=p>");
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    assert(snprintf(html + used, sizeof html - used, "</div>") > 0); used += 6;
    const char script[] = "let p=document.getElementById('p');let l=p.getElementsByTagName('span');"
        "function count(){return l.length;}function last(){return l[599];}function intact(){return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "count", SB_SCRIPT_LIMIT, 0);
    call(realm, "last", SB_SCRIPT_LIMIT, 0); call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
static void xhtml(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head>"
        "<body><div id='root'><span id='lo'/><span id='up'/></div></body></html>";
    const char script[] = "let r=document.getElementById('root');let lo=document.getElementById('lo');"
        "let up=document.getElementById('up');function check(){return r.getElementsByTagName('span').length===2 && "
        "r.getElementsByTagName('SPAN').length===0 && r.getElementsByTagName('span')[0]===lo && "
        "r.getElementsByTagName('span')[1]===up && r.getElementsByTagName('*').length===2 && "
        "document.getElementsByTagName('SPAN').length===0 && document.getElementsByTagName('HTML').length===0;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_xhtml(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "check", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<!doctype html><style>body{margin:0;background:white}.box{display:block;width:10px;"
        "height:5px;background:#008800}.wide{width:30px;background:#cc0000}</style>"
        "<div id=root>text<span id=a class=box></span><!--c--><SPAN id=b class=box></SPAN>"
        "<i id=middle><span id=c class=box></span></i></div><span id=outside class=box></span>";
    const char script[] = "let r=document.getElementById('root');let a=document.getElementById('a');"
        "let b=document.getElementById('b');let c=document.getElementById('c');"
        "let outside=document.getElementById('outside');let l;let all;"
        "function initial(){l=r.getElementsByTagName('SPAN');all=r.getElementsByTagName('*');"
        "let d=document.getElementsByTagName('span');return l.length===3 && l[0]===a && l[1]===b && "
        "l.item(2)===c && l.item('2')===c && l.item(-1)===null && l.item(4294967296)===a && "
        "l[3]===undefined && l.item(3)===null && l.namedItem('b')===b && l.namedItem('')===null && "
        "all.length===4 && all[0]===a && all[1]===b && all[2]===document.getElementById('middle') && "
        "all[3]===c && d.length===4 && d[3]===outside && r.getElementsByTagName('DIV').length===0 && "
        "document.getElementsByTagName('HTML')[0]===document.documentElement && r.getElementsByTagName('').length===0 && "
        "r.getElementsByTagName(null).length===0 && r.getElementsByTagName(7).length===0;}"
        "function change(){let i=0;while(i<l.length){l[i].className='box wide';i=i+1;}"
        "return l.length===3 && l[0]===a && l[1]===b && l[2]===c && a.matches('.wide') && b.matches('.wide');}"
        "function persisted(){return l.length===3 && l[0]===a && l[2]===c && a.matches('.wide') && b.matches('.wide');}"
        "function detached(){let f=r.getElementsByTagName;try{f('span');}catch(e){return e.name==='TypeError';}return false;}"
        "function missing(){try{r.getElementsByTagName();}catch(e){return e.name==='TypeError';}return false;}"
        "function churn(){let i=0;while(i<80){let q=document.getElementsByTagName('none');i=i+1;}"
        "return l.length===3 && l[0]===a && l[2]===c;}function write(){l[0]=b;}";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1); paint(view, 0);
    call(realm, "change", SB_SCRIPT_OK, 1); paint(view, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "persisted", SB_SCRIPT_OK, 1); paint(view, 1);
    call(realm, "churn", SB_SCRIPT_OK, 1);
    call(realm, "write", SB_SCRIPT_TYPE, 0); call(realm, "persisted", SB_SCRIPT_OK, 1);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement))); call(realm, "persisted", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); xhtml(); budget();
    puts("live tag name collection passed"); return 0;
}
