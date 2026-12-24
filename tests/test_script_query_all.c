#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    if (truth) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void limits(int memory_limit) {
    char html[60000]; size_t used = 0;
    for (int i = 0; i < 2000; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span class=x></span>");
        assert(n > 0 && (size_t)n < sizeof html - used); used += (size_t)n;
    }
    const char script[] = "function query(){return document.querySelectorAll('.x').length;}"
                          "function intact(){return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults();
    if (memory_limit) options.memory_bytes = 16384;
    else options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "query", SB_SCRIPT_LIMIT, 0);
    call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    const char html[] = "<div id=a class=hit><span id=c class=hit></span></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');"
        "let c=document.getElementById('c');let saved;"
        "function initial(){saved=document.querySelectorAll('.hit,div.hit');"
        "let none=document.querySelectorAll('.none');return saved.length===2 && saved[0]===a && "
        "saved['1']===c && saved.item(0)===a && saved.item(1)===c && "
        "saved[2]===undefined && saved.item(2)===null && none.length===0 && none[0]===undefined && none.item(0)===null;}"
        "function staged(){a.className='';b.className='hit';let now=document.querySelectorAll('.hit');"
        "return saved.length===2 && saved[0]===a && saved[1]===c && now.length===2 && now[0]===c && now[1]===b;}"
        "function persisted(){let now=document.querySelectorAll('.hit');return saved.length===2 && "
        "saved[0]===a && saved[1]===c && now.length===2 && now[0]===c && now[1]===b;}"
        "function churn(){let i=0;while(i<80){let q=document.querySelectorAll('.hit');i=i+1;}"
        "return saved[0]===a && saved[1]===c;}"
        "function conversions(){return saved.item(-1)===null && saved.item('1')===c && saved.item(1.9)===c && "
        "saved.item(4294967296)===a && saved.item(undefined)===a;}"
        "function missing(){try{document.querySelectorAll();}catch(e){if(e.name!== 'TypeError')return false;}"
        "try{saved.item();}catch(e){return e.name==='TypeError';}return false;}"
        "function invalid(){return document.querySelectorAll('[');}"
        "function detached(){let f=saved.item;try{f(0);}catch(e){return e.name==='TypeError';}return false;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1); call(realm, "conversions", SB_SCRIPT_OK, 1);
    call(realm, "detached", SB_SCRIPT_OK, 1); call(realm, "missing", SB_SCRIPT_OK, 1);
    call(realm, "staged", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "invalid", SB_SCRIPT_SYNTAX, 0); call(realm, "churn", SB_SCRIPT_OK, 1);
    const char replacement[] = "<p>replacement</p>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    call(realm, "persisted", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    limits(0); limits(1);
    puts("querySelectorAll snapshot passed"); return 0;
}
