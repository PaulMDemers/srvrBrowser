#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void call(sb_script_realm *r, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0}; sb_script_status s = sb_script_realm_call(r, name, strlen(name), &result);
    if (s != expected || (truth && (result.kind != SB_SCRIPT_BOOLEAN || !result.number)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(s), result.message);
    assert(s == expected); if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void paint(sb_view *view, int present) {
    uint32_t pixels[403 * 80];
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        int width = zoom * 100, height = zoom * 20, stride = width * density + 3;
        assert(!sb_view_set_zoom(view, 100 * zoom) && !sb_view_layout(view, width));
        struct desk_canvas canvas; assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
        assert(pixels[(size_t)2 * zoom * density * stride + 15 * zoom * density] == (present ? 0xcc0000 : 0xffffff));
        size_t hit = sb_view_link_at(view, 15 * zoom, 2 * zoom);
        if (present) assert(hit && !strcmp(sb_view_link_href(view, hit), "safe")); else assert(!hit);
    }
}
static void xml(void) {
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head><body><div id='a'/></body></html>";
    const char script[] = "let a=document.getElementById('a');function upper(){a.toggleAttribute('CLASS');}"
        "function lower(){return a.toggleAttribute('class') && a.matches('[class]');}"
        "function read(){return a.hasAttribute('class') && a.getAttribute('class')==='';}";
    sb_view *v = sb_srvrui_create(NULL); assert(v && !sb_view_load_xhtml(v, html, strlen(html)) && !sb_view_layout(v, 100));
    sb_script_realm *r = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &r, &result) == SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(r, "upper", SB_SCRIPT_TYPE, 0); call(r, "lower", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(r) == SB_SCRIPT_OK);
    call(r, "read", SB_SCRIPT_OK, 1); assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK); sb_view_destroy(v);
}
int main(void) {
    const char html[] = "<!doctype html><style>body{margin:0;background:white}a{display:block;width:10px;height:5px;background:#008800}a[class]{width:20px;background:#cc0000}</style>"
        "<div class=old data-x=first></div><a id=a href=safe></a><div id=e data-x=second></div><button id=btn></button>";
    const char script[] = "let a=document.getElementById('a');let e=document.getElementById('e');let list=document.querySelectorAll('[class]');"
        "function initial(){return !a.hasAttribute('class') && !a.matches('[class]') && !a.matches('[class=\"old\"]') && "
        "!e.matches('[class]') && !e.matches('[class=\"old\"]') && e.matches('[data-x=second]') && !e.matches('[data-x=first]') && !a.matches('[data-x]') && list.length===1;}"
        "function on(){return a.toggleAttribute('CLASS')===true && a.hasAttribute('class') && a.getAttribute('class')==='' && "
        "a.matches('[class]') && a.matches('[class=\"\"]') && !a.matches('[class=\"old\"]') && "
        "document.querySelectorAll('[class]').length===2 && a.classList.length===0;}"
        "function onRead(){return a.hasAttribute('class') && a.matches('[class]') && a.getAttribute('class')==='';}"
        "function off(){return a.toggleAttribute('class')===false && !a.hasAttribute('class') && !a.matches('[class]');}"
        "function force(){if(a.toggleAttribute('class',false)!==false || a.toggleAttribute('class',0)!==false)return false;"
        "if(a.toggleAttribute('class',undefined)!==true || a.toggleAttribute('class','x')!==true)return false;"
        "a.className='wide';if(a.toggleAttribute('class',true)!==true || a.className!=='wide')return false;"
        "if(a.toggleAttribute('class',null)!==false || a.hasAttribute('class'))return false;return a.toggleAttribute('class',{})===true;}"
        "function keep(){a.className='wide';return a.toggleAttribute('class',true) && a.className==='wide';}"
        "function noOp(){return a.toggleAttribute('class',true)===true && a.className==='wide';}"
        "function bad(){a.toggleAttribute('class',false);a.toggleAttribute('href');}"
        "function invalid(){document.getElementById('btn').toggleAttribute('class');}"
        "function detached(){let f=a.toggleAttribute;try{f('class');}catch(err){return err.name==='TypeError';}return false;}"
        "function missing(){try{a.toggleAttribute();}catch(err){return err.name==='TypeError';}return false;}";
    sb_view *view = sb_srvrui_create(NULL); assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1); call(realm, "detached", SB_SCRIPT_OK, 1);
    call(realm, "invalid", SB_SCRIPT_TYPE, 0); paint(view, 0);
    call(realm, "on", SB_SCRIPT_OK, 1); paint(view, 0); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "onRead", SB_SCRIPT_OK, 1); paint(view, 1);
    call(realm, "off", SB_SCRIPT_OK, 1); size_t limit = view->limits.commands; view->limits.commands = 1;
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT); view->limits.commands = limit; call(realm, "onRead", SB_SCRIPT_OK, 1); paint(view, 1);
    call(realm, "off", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "initial", SB_SCRIPT_OK, 1); paint(view, 0);
    call(realm, "force", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "keep", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); unsigned before = view->reflows; call(realm, "noOp", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && view->reflows == before); call(realm, "bad", SB_SCRIPT_TYPE, 0); call(realm, "noOp", SB_SCRIPT_OK, 1);
    const char budget_script[] = "let a=document.getElementById('a');function work(){let i=0;while(i<1000){a.toggleAttribute('class');i=i+1;}return true;}"
        "function intact(){return a.className==='wide';}";
    sb_script_options options = sb_script_defaults(); options.steps = 200;
    sb_script_realm *limited = NULL; sb_script_result limited_result = {0};
    assert(sb_script_dom_create(view, budget_script, strlen(budget_script), &options, &limited, &limited_result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&limited_result); call(limited, "work", SB_SCRIPT_LIMIT, 0); call(limited, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(limited) == SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, "<p>new</p>", 10)); call(realm, "initial", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); xml(); puts("class toggleAttribute passed"); return 0;
}
