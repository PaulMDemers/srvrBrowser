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
    const char html[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head><body><div id='a' class='x'/></body></html>";
    const char script[] = "let a=document.getElementById('a');function upper(){a.removeAttribute('CLASS');}"
        "function lower(){a.removeAttribute('class');return !a.hasAttribute('class');}"
        "function absent(){return !a.hasAttribute('class') && a.getAttribute('class')===null;}";
    sb_view *v = sb_srvrui_create(NULL); assert(v && !sb_view_load_xhtml(v, html, strlen(html)) && !sb_view_layout(v, 100));
    sb_script_realm *r = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &r, &result) == SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(r, "upper", SB_SCRIPT_TYPE, 0); call(r, "lower", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(r) == SB_SCRIPT_OK);
    call(r, "absent", SB_SCRIPT_OK, 1); assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK); sb_view_destroy(v);
}
int main(void) {
    const char html[] = "<!doctype html><style>body{margin:0;background:white}a{display:block;width:10px;height:5px;background:#008800}a[class]{width:20px;background:#cc0000}</style>"
        "<a id=a href=safe class=wide></a><div id=e></div><div id=f class=''></div><button id=btn></button>";
    const char script[] = "let a=document.getElementById('a');let e=document.getElementById('e');let f=document.getElementById('f');let list=document.getElementsByClassName('wide');let cl=a.classList;"
        "function present(){return a.hasAttribute('class') && a.getAttribute('class')==='wide' && a.matches('[class]') && list.length===1 && cl.contains('wide');}"
        "function remove(){let x=a.removeAttribute('CLASS');return x===undefined && !a.hasAttribute('class') && a.getAttribute('class')===null && "
        "a.className==='' && cl.length===0 && !a.matches('[class]') && list.length===0 && a.getAttribute('href')==='safe';}"
        "function absent(){return !a.hasAttribute('class') && a.getAttribute('class')===null && !a.matches('[class]') && list.length===0;}"
        "function chain(){a.setAttribute('class','x');a.removeAttribute('class');a.className='';if(!a.hasAttribute('class') || !a.matches('[class=\"\"]'))return false;"
        "a.removeAttribute('class');cl.add('wide');return present();}"
        "function noOp(){e.removeAttribute('class');e.classList.remove('missing');return !e.hasAttribute('class');}"
        "function removeEmpty(){f.removeAttribute('class');return !f.hasAttribute('class') && !f.matches('[class]');}"
        "function absentEmpty(){return !f.hasAttribute('class') && f.getAttribute('class')===null;}"
        "function setThenRemove(){e.className='x';e.removeAttribute('class');return !e.hasAttribute('class');}"
        "function removeThenSet(){e.removeAttribute('class');e.setAttribute('class','');return e.hasAttribute('class') && e.getAttribute('class')==='';}"
        "function bad(){a.removeAttribute('class');a.removeAttribute('href');}"
        "function restore(){a.setAttribute('class','wide');return present();}"
        "function invalid(){document.getElementById('btn').removeAttribute('class');}"
        "function detached(){let f=a.removeAttribute;try{f('class');}catch(e){return e.name==='TypeError';}return false;}";
    sb_view *view = sb_srvrui_create(NULL); assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(realm, "present", SB_SCRIPT_OK, 1); call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "invalid", SB_SCRIPT_TYPE, 0);
    unsigned before = view->reflows; call(realm, "noOp", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); assert(view->reflows == before);
    call(realm, "removeEmpty", SB_SCRIPT_OK, 1); call(realm, "setThenRemove", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "absentEmpty", SB_SCRIPT_OK, 1);
    call(realm, "removeThenSet", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    paint(view, 1); call(realm, "remove", SB_SCRIPT_OK, 1); paint(view, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "absent", SB_SCRIPT_OK, 1); paint(view, 0);
    before = view->reflows; call(realm, "remove", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); assert(view->reflows == before);
    call(realm, "chain", SB_SCRIPT_OK, 1);
    size_t limit = view->limits.commands; view->limits.commands = 1; assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT); view->limits.commands = limit;
    call(realm, "absent", SB_SCRIPT_OK, 1); paint(view, 0); call(realm, "restore", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "bad", SB_SCRIPT_TYPE, 0); call(realm, "present", SB_SCRIPT_OK, 1); paint(view, 1);
    size_t baseline = view->used;
    for (int i = 0; i < 40; ++i) {
        call(realm, "remove", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        call(realm, "restore", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    }
    assert(view->used <= baseline + 4096);
    const char budget_script[] = "let a=document.getElementById('a');function work(){let i=0;while(i<1000){a.removeAttribute('class');i=i+1;}return true;}"
        "function intact(){return a.hasAttribute('class');}";
    sb_script_options options = sb_script_defaults(); options.steps = 200;
    sb_script_realm *limited = NULL; sb_script_result limited_result = {0};
    assert(sb_script_dom_create(view, budget_script, strlen(budget_script), &options, &limited, &limited_result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&limited_result); call(limited, "work", SB_SCRIPT_LIMIT, 0); call(limited, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(limited) == SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, "<p>new</p>", 10)); call(realm, "present", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); xml(); puts("class removal passed"); return 0;
}
