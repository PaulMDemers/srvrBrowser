#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80) width += 8;
    return (sb_metrics){width, size, 4};
}
static void check_bool(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check_status(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    sb_script_result_dispose(&result);
}

typedef struct {
    sb_view *view;
    sb_script_result *result;
    int armed, replaced;
} replacement_poll;
static int replace_during_run(void *context) {
    replacement_poll *state = context;
    if (state->armed && !state->replaced && state->result->steps >= 20) {
        const char replacement[] = "<body><p id='same'>New</p></body>";
        assert(!sb_view_load_html(state->view, replacement, strlen(replacement)));
        state->replaced = 1;
    }
    return 0;
}

typedef struct { sb_script_result *result; int armed; } cancel_state;
static int cancel_churn(void *context) {
    cancel_state *state = context;
    return state->armed && state->result->steps >= 200;
}

static void computed_host_boundary(void) {
    const char html[] = "<p id=report class=old>Original</p>";
    const char script[] =
        "let node=document.getElementById('report'); let n=0;"
        "function bracketRead(){return node['textContent'];}"
        "function bracketWrite(){node['textContent']=(n=1,'Changed');}"
        "function documentRead(){return document['getElementById'];}"
        "function unchanged(){return node.textContent==='Original' && node.className==='old' && n===1;}"
        "function dotWrite(){node.textContent='Changed'; node.className='done';}"
        "function changed(){return node.textContent==='Changed' && node.className==='done';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check_status(realm, "bracketRead", SB_SCRIPT_TYPE);
    check_status(realm, "bracketWrite", SB_SCRIPT_TYPE);
    check_status(realm, "documentRead", SB_SCRIPT_TYPE);
    check_bool(realm, "unchanged");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Original") && !strstr(sb_view_text(view), "Changed"));
    check_status(realm, "dotWrite", SB_SCRIPT_OK);
    check_bool(realm, "changed");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Changed") && !strstr(sb_view_text(view), "Original"));
    check_bool(realm, "changed");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void extra_cases(void) {
    sb_script_result result;
    sb_script_realm *none = NULL;
    sb_view *empty = sb_view_create(measure, NULL, NULL);
    assert(empty);
    assert(sb_script_dom_create(empty, "1;", 2, NULL, &none, &result) == SB_SCRIPT_INVALID && !none);
    sb_script_result_dispose(&result);
    sb_view_destroy(empty);
    const char html[] = "<html id='root'><head><title id='dupe'>Head</title></head>"
                       "<body id='dupe'><div>Body</div><p id='🌙'>Moon 🌙</p>"
                       "<i id='empty'></i><p id='%E6%9D%B1'>Literal</p>"
                       "<p id='東'>Decoded</p></body></html>";
    const char script[] =
        "let node=document.getElementById('🌙');"
        "function root(){return document.getElementById('root').id==='root';}"
        "function order(){return document.getElementById('dupe').textContent==='Head';}"
        "function unicode(){return node.textContent==='Moon 🌙' && node===document.getElementById('🌙');}"
        "function empty(){let e=document.getElementById('empty'); return e.className==='' && e.textContent==='';}"
        "function percent(){return document.getElementById('%E6%9D%B1').textContent==='Literal' && "
            "document.getElementById('東').textContent==='Decoded' && document.getElementById('東\\0')===null;}"
        "function detached(){let f=document.getElementById; try {f('root');} catch(e){return e.name==='TypeError';} return false;}"
        "function noarg(){try {document.getElementById();} catch(e){return e.name==='TypeError';} return false;}"
        "function churn(){let i=0; while(i<200){{let x={v:'waste'+i}; x.self=x; i=i+1;}} return node===document.getElementById('🌙');}"
        "function visit(){return document.getElementById('root').textContent;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_realm *first = NULL, *middle = NULL, *last = NULL;
    cancel_state cancel = {.result = &result};
    sb_script_options opts = sb_script_defaults(); opts.memory_bytes = 24576;
    opts.steps = 20000; opts.cancelled = cancel_churn; opts.context = &cancel;
    assert(sb_script_dom_create(view, script, strlen(script), &opts, &first, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &middle, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &last, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(middle) == SB_SCRIPT_OK);
    check_bool(first, "root"); check_bool(first, "order"); check_bool(first, "unicode");
    check_bool(first, "empty"); check_bool(first, "percent");
    check_bool(first, "detached"); check_bool(first, "noarg"); check_bool(last, "unicode");
    cancel.armed = 1;
    assert(sb_script_realm_call(first, "churn", 5, &result) == SB_SCRIPT_CANCELLED && result.steps >= 200);
    sb_script_result_dispose(&result);
    cancel.armed = 0;
    for (int i = 0; i < 3; ++i) check_bool(first, "churn");
    check_bool(first, "unicode");
    assert(sb_script_realm_destroy(first) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(last) == SB_SCRIPT_OK);
    replacement_poll replace = {.view = view, .result = &result};
    opts = sb_script_defaults(); opts.cancelled = replace_during_run; opts.context = &replace;
    sb_script_realm *invalidated = NULL;
    assert(sb_script_dom_create(view, script, strlen(script), &opts, &invalidated, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    replace.armed = 1;
    assert(sb_script_realm_call(invalidated, "visit", 5, &result) == SB_SCRIPT_INVALID && replace.replaced);
    sb_script_result_dispose(&result);
    check_status(invalidated, "unicode", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(invalidated) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<body><div id='same' class='first selected'>A &amp; <span id='child'>東京</span>"
                        "<span style='display:none'> hidden </span> Z</div>"
                        "<div id='same' class='second'>Other</div>"
                        "<script>document.getElementById('same').id='changed';</script></body>";
    const char html_other[] = "<body><div id='same' class='other'>Other</div></body>";
    const char script[] =
        "let first=document.getElementById('same');"
        "let child=document.getElementById('child');"
        "function firstId(){return first.id==='same';}"
        "function firstClass(){return first.className==='first selected';}"
        "function badClass(){return first.className==='bad';}"
        "function otherClass(){return first.className==='other';}"
        "function contents(){return first.textContent==='A & 東京 hidden  Z';}"
        "function identity(){return first===document.getElementById('same') && "
            "child===document.getElementById('child');}"
        "function missing(){return document.getElementById('absent')===null && "
            "document.getElementById('')===null;}"
        "function setId(){first.id='bad';}"
        "function setClass(){first.className='bad';}"
        "function setText(){first.textContent='bad';}";
    sb_limits limits = sb_default_limits(); limits.input_bytes = 1024;
    sb_view *view = sb_view_create(measure, NULL, &limits);
    sb_view *other = sb_view_create(measure, NULL, NULL);
    assert(view && other);
    assert(!sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    assert(!sb_view_load_html(other, html_other, strlen(html_other)) && !sb_view_layout(other, 400));
    sb_script_realm *realm = NULL, *realm_other = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_create(other, script, strlen(script), NULL, &realm_other, &result) == SB_SCRIPT_OK && realm_other);
    sb_script_result_dispose(&result);
    check_bool(realm, "firstId");
    check_bool(realm, "firstClass");
    check_bool(realm, "contents");
    check_bool(realm, "identity");
    check_bool(realm, "missing");
    check_bool(realm_other, "otherClass");
    check_status(realm, "setId", SB_SCRIPT_TYPE);
    check_status(realm, "setClass", SB_SCRIPT_OK);
    check_bool(realm, "badClass");
    check_status(realm, "setText", SB_SCRIPT_TYPE);
    check_bool(realm, "firstClass");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    check_status(realm, "setClass", SB_SCRIPT_OK);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    check_bool(realm, "badClass");
    check_bool(realm, "firstId");
    assert(!sb_view_layout(view, 240) && !sb_view_set_zoom(view, 110));
    check_bool(realm, "identity");
    check_bool(realm, "contents");
    char too_large[1025]; memset(too_large, 'x', sizeof too_large);
    assert(sb_view_load_html(view, too_large, sizeof too_large) == -1);
    check_bool(realm, "identity");
    const char replacement[] = "<body><div id='same'>Replacement</div></body>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    check_status(realm, "firstId", SB_SCRIPT_INVALID);
    check_bool(realm_other, "otherClass");
    sb_view_destroy(other);
    check_status(realm_other, "otherClass", SB_SCRIPT_INVALID);
    assert(sb_script_realm_destroy(realm_other) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    assert(sb_script_run("document;", 9, NULL, &result) == SB_SCRIPT_REFERENCE);
    sb_script_result_dispose(&result);
    computed_host_boundary();
    extra_cases();
    puts("script DOM tests passed");
    return 0;
}
