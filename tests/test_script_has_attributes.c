#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text)*5, size, 0};
}
static void call(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (status == SB_SCRIPT_OK &&
        (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

typedef struct { int armed; unsigned polls; } cancellation;
static int cancelled(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 120;
}
static void budget(void) {
    char html[6000];
    size_t used = (size_t)snprintf(html, sizeof html, "<div");
    for (int i = 0; i < 250; ++i) {
        int n = snprintf(html+used, sizeof html-used, " class=x");
        assert(n > 0 && (size_t)n < sizeof html-used);
        used += (size_t)n;
    }
    int n = snprintf(html+used, sizeof html-used, "></div>");
    assert(n > 0 && (size_t)n < sizeof html-used); used += (size_t)n;
    const char script[] = "let a=document.querySelector('div');function remove(){a.removeAttribute('class');return true;}"
                          "function work(){return a.hasAttributes();}function intact(){return a.className==='';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 100));
    sb_script_options options = sb_script_defaults(); options.steps = 150;
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "remove", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "work", SB_SCRIPT_LIMIT);
    call(realm, "intact", SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
int main(void) {
    static const char html[] = "<div class=only>x</div><span></span><p data-v=x></p>";
    static const char script[] =
        "let a=document.querySelector('.only');let empty=document.querySelector('span');let p=document.querySelector('p');let touched=0;"
        "function initial(){return a.hasAttributes(1) && !empty.hasAttributes() && p.hasAttributes();}"
        "function remove(){a.removeAttribute('class');return !a.hasAttributes() && p.hasAttributes();}"
        "function add(){a.className='wide';empty.className='';return a.hasAttributes() && empty.hasAttributes();}"
        "function clear(){a.removeAttribute('class');empty.removeAttribute('class');return !a.hasAttributes() && !empty.hasAttributes();}"
        "function bad(){a.className='wide';p.setAttribute('href','bad');}"
        "function detached(){let f=a.hasAttributes;try{f();}catch(e){return e.name==='TypeError';}return false;}"
        "function work(){a.className='wide';touched=1;let i=0;while(i<100){a.hasAttributes();i++;}return true;}"
        "function intact(){return touched===1 && !a.hasAttributes();}"
        "function textAbsent(){a.textContent='absent';return !a.hasAttributes();}"
        "function textPresent(){a.textContent='present';return a.hasAttributes();}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    cancellation cancel = {0};
    sb_script_options options = sb_script_defaults();
    options.cancelled = cancelled; options.context = &cancel;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK); call(realm, "detached", SB_SCRIPT_OK);
    call(realm, "remove", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "textAbsent", SB_SCRIPT_OK); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "bad", SB_SCRIPT_TYPE); call(realm, "clear", SB_SCRIPT_OK);
    cancel.armed = 1; call(realm, "work", SB_SCRIPT_CANCELLED); cancel.armed = 0;
    call(realm, "intact", SB_SCRIPT_OK); call(realm, "add", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "textPresent", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "clear", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, "<p>new</p>", 10)); call(realm, "initial", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view); budget();
    puts("hasAttributes staged state passed");
}
