#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void call(sb_script_realm *r, const char *name, sb_script_status expected, int truth) {
    sb_script_result out = {0};
    sb_script_status s = sb_script_realm_call(r, name, strlen(name), &out);
    if (s != expected || (truth && (out.kind != SB_SCRIPT_BOOLEAN || out.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(s), out.message);
    assert(s == expected);
    if (truth)
        assert(out.kind == SB_SCRIPT_BOOLEAN && out.number == 1);
    sb_script_result_dispose(&out);
}
static unsigned forward_event(void *context, const sb_view *view, const sb_event *event) {
    if (event->phase != SB_AT_TARGET || event->type != SB_CLICK)
        return 0;
    sb_script_result out = {0};
    assert(sb_script_dom_dispatch(context, view, event, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    return 0;
}
typedef struct {
    int armed;
    unsigned polls;
} cancellation;
static int cancelled(void *context) {
    cancellation *c = context;
    return c->armed && ++c->polls >= 250;
}
static void cancellation_test(void) {
    const char html[] =
        "<div><span id=a class=hit></span><span class=hit></span><span class=hit></span><span class=hit></span><span "
        "class=hit></span><span class=hit></span><span class=hit></span><span class=hit></span><span "
        "class=hit></span><span class=hit></span><span class=hit></span><span class=hit></span></div>";
    const char script[] =
        "let a=document.getElementById('a');let list=document.querySelectorAll('.hit');let done=0;"
        "function work(){for(const x of list){x.className='changed';done++;let i=0;while(i<10){let "
        "q=document.querySelectorAll('.hit');i++;}}return true;}"
        "function intact(){return done>0 && a.className==='hit';}function changed(){return a.className==='changed';}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 320));
    cancellation c = {0};
    sb_script_options o = sb_script_defaults();
    o.cancelled = cancelled;
    o.context = &c;
    o.steps = 1000000;
    o.memory_bytes = 131072;
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_dom_create(v, script, strlen(script), &o, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    c.armed = 1;
    call(r, "work", SB_SCRIPT_CANCELLED, 0);
    c.armed = 0;
    call(r, "intact", SB_SCRIPT_OK, 1);
    call(r, "work", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(r) == SB_SCRIPT_OK);
    call(r, "changed", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}
static void budget(void) {
    char html[5000];
    size_t used = 0;
    for (int i = 0; i < 80; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span name=shared></span>");
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    const char script[] = "let list=document.getElementsByName('shared');function work(){for(const x of list){}return "
                          "true;}function intact(){return true;}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, used) && !sb_view_layout(v, 320));
    sb_script_options o = sb_script_defaults();
    o.steps = 150;
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_dom_create(v, script, strlen(script), &o, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    call(r, "work", SB_SCRIPT_LIMIT, 0);
    call(r, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}
int main(void) {
    const char html[] =
        "<div id=root><span id=a class='hit guard' name=shared></span><span id=b class=hit "
        "name=shared></span><span id=c></span><button id=btn class=guard></button><input id=box type=checkbox></div>";
    const char script[] =
        "let root=document.getElementById('root');let a=document.getElementById('a');let "
        "b=document.getElementById('b');let c=document.getElementById('c');"
        "let saved=document.querySelectorAll('.hit');let badList=document.querySelectorAll('.guard');let "
        "live=document.getElementsByName('shared');let event;let box=document.getElementById('box');"
        "function record(e){event=e;}box.addEventListener('click',record);"
        "function change(){let count=0;for(const x of saved){x.className='done';count++;}return count===2 && "
        "saved.length===2 && "
        "document.querySelectorAll('.hit').length===0 && a.matches('.done') && b.matches('.done');}"
        "function persisted(){return saved.length===2 && saved[0]===a && saved[1]===b && a.matches('.done') && "
        "b.matches('.done') && !c.matches('.done');}"
        "function liveChange(){let n=0;for(let x of live){x.classList.add('new');n++;}return n===2 && live.length===2 "
        "&& a.matches('.new') && b.matches('.new');}"
        "function liveDone(){return live.length===2 && a.matches('.new') && b.matches('.new');}"
        "function bad(){for(const x of badList){x.className='bad';}return true;}"
        "function invalid(){for(const x of root.children){}return true;}"
        "function invalidLive(){for(const x of document.getElementsByClassName('hit')){}return true;}"
        "function invalidTokens(){for(const x of a.classList){}return true;}"
        "function invalidEvent(){for(const x of event){}return true;}"
        "function empty(){let n=0;for(const x of document.querySelectorAll('.none')){n++;}return n===0;}"
        "function ephemeral(){let n=0;for(const x of document.querySelectorAll('.done')){let i=0;"
        "while(i<80){let q=document.querySelectorAll('.done');i++;}if(x.matches('.done'))n++;}return n===2;}"
        "function churn(){for(const x of saved){let i=0;while(i<150){let "
        "q=document.querySelectorAll('.done');i++;}if(!x.matches('.done'))return false;}return true;}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 320));
    sb_script_options o = sb_script_defaults();
    o.memory_bytes = 131072;
    o.steps = 1000000;
    sb_script_realm *r = NULL;
    sb_script_result out = {0};
    assert(sb_script_dom_create(v, script, strlen(script), &o, &r, &out) == SB_SCRIPT_OK);
    sb_script_result_dispose(&out);
    call(r, "invalid", SB_SCRIPT_TYPE, 0);
    call(r, "invalidLive", SB_SCRIPT_TYPE, 0);
    call(r, "invalidTokens", SB_SCRIPT_TYPE, 0);
    call(r, "empty", SB_SCRIPT_OK, 1);
    call(r, "change", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(r) == SB_SCRIPT_OK);
    call(r, "persisted", SB_SCRIPT_OK, 1);
    call(r, "bad", SB_SCRIPT_TYPE, 0);
    call(r, "persisted", SB_SCRIPT_OK, 1);
    call(r, "liveChange", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(r) == SB_SCRIPT_OK);
    call(r, "liveDone", SB_SCRIPT_OK, 1);
    call(r, "churn", SB_SCRIPT_OK, 1);
    call(r, "ephemeral", SB_SCRIPT_OK, 1);
    sb_view_set_event_handler(v, forward_event, r);
    size_t target = sb_view_focus_next(v, 0);
    if (target && strcmp(sb_view_element_id(v, target), "box"))
        target = sb_view_focus_next(v, 0);
    assert(target && !strcmp(sb_view_element_id(v, target), "box") && sb_view_activate(v, target) == SB_HANDLED);
    sb_view_set_event_handler(v, NULL, NULL);
    call(r, "invalidEvent", SB_SCRIPT_TYPE, 0);
    call(r, "liveDone", SB_SCRIPT_OK, 1);
    assert(!sb_view_load_html(v, "<p>new</p>", 10));
    call(r, "liveDone", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(r) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    budget();
    cancellation_test();
    puts("NodeList for-of passed");
    return 0;
}
