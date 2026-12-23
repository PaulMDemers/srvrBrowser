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
typedef struct {
    sb_script_realm *realm;
    unsigned clicks, submits, invalid;
    sb_script_status status;
} observer;
static unsigned forward(void *context, const sb_view *view, const sb_event *event) {
    observer *state = context;
    if (event->phase != SB_AT_TARGET ||
        (event->type != SB_CLICK && event->type != SB_SUBMIT && event->type != SB_INVALID))
        return 0;
    unsigned flags = 0;
    sb_script_result result;
    state->status = sb_script_dom_dispatch_with_flags(state->realm, view, event, &flags, &result);
    if (state->status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    if (event->type == SB_CLICK) ++state->clicks;
    else if (event->type == SB_INVALID) ++state->invalid;
    else ++state->submits;
    return flags;
}
static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void call(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
}

static void invalid_listener(void) {
    const char html[] = "<form><input id='field' required><button>Send</button></form>";
    const char script[] =
        "let field=document.getElementById('field'); let saved=null;"
        "function report(e){saved=e; e.preventDefault();}"
        "field.addEventListener('invalid',report);"
        "function reported(){return saved.type==='invalid' && saved.cancelable && "
        "saved.defaultPrevented && saved.target===field && saved.currentTarget===null;}"
        "function remove(){field.removeEventListener('invalid',report);}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 400));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    observer state = {.realm = realm};
    sb_view_set_event_handler(v, forward, &state);
    size_t field = sb_view_focus_next(v, 0), button = sb_view_default_button(v, field);
    assert(button && sb_view_activate(v, button) == SB_HANDLED);
    assert(state.status == SB_SCRIPT_OK && state.invalid == 1 && state.submits == 0);
    truth(realm, "reported");
    call(realm, "remove");
    assert(sb_view_activate(v, button) == SB_INVALID_FORM && sb_view_focused(v) == field);
    assert(state.invalid == 2 && state.submits == 0);
    assert(!sb_view_field_insert(v, "ok"));
    assert(sb_view_activate(v, button) == SB_SUBMIT_FORM && state.submits == 1);
    sb_view_set_event_handler(v, NULL, NULL);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

int main(void) {
    invalid_listener();
    const char html[] = "<form id='form' action='/save' method='post'>"
        "<input name='site' value='Moon'>"
        "<button id='one' name='intent' value='preview'>Preview</button>"
        "<button id='two' name='intent' value='send'>Send</button></form>";
    const char script[] =
        "let form=document.getElementById('form'); let one=document.getElementById('one');"
        "let two=document.getElementById('two'); let cancelClick=true; let valid=true;"
        "let saved=null; let accepted=null; let submits=0;"
        "function guard(e){if(cancelClick){cancelClick=false; e.preventDefault();}}"
        "function reject(e){saved=e; valid=valid && e.type==='submit' && e.cancelable && "
            "e.target===form && e.currentTarget===form && e.submitter===one && !e.defaultPrevented;"
            "e.preventDefault();}"
        "function record(e){submits=submits+1; valid=valid && e.target===form && "
            "e.currentTarget===form && e.type==='submit' && e.cancelable;"
            "if(submits===1) valid=valid && e===saved && e.defaultPrevented && e.submitter===one;"
            "else {accepted=e; valid=valid && e.submitter===two && !e.defaultPrevented && e!==saved;}"
            "return false;}"
        "one.addEventListener('click',guard); form.addEventListener('submit',reject);"
        "form.addEventListener('submit',record);"
        "function afterCancel(){return valid && submits===1 && saved.currentTarget===null && saved.defaultPrevented && saved.submitter===one;}"
        "function allow(){form.removeEventListener('submit',reject);}"
        "function afterAccept(){return valid && submits===2 && accepted.currentTarget===null && "
            "!accepted.defaultPrevented && accepted.submitter===two && saved!==accepted;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    observer state = {.realm = realm};
    sb_view_set_event_handler(view, forward, &state);
    size_t first = 0, second = 0;
    for (int i = 0; i < 3; ++i) {
        size_t target = sb_view_focus_next(view, 0);
        const char *id = sb_view_element_id(view, target);
        if (id && !strcmp(id, "one")) first = target;
        if (id && !strcmp(id, "two")) second = target;
    }
    assert(first && second && first != second);
    assert(sb_view_activate(view, first) == SB_HANDLED && state.status == SB_SCRIPT_OK &&
           state.clicks == 1 && state.submits == 0);
    assert(sb_view_activate(view, first) == SB_HANDLED && state.status == SB_SCRIPT_OK &&
           state.clicks == 2 && state.submits == 1);
    truth(realm, "afterCancel");
    call(realm, "allow");
    assert(sb_view_activate(view, second) == SB_SUBMIT_FORM && state.status == SB_SCRIPT_OK &&
           state.clicks == 3 && state.submits == 2);
    truth(realm, "afterAccept");
    sb_form_data data;
    char encoded[128];
    assert(!sb_view_encode_form(view, second, &data, encoded, sizeof encoded));
    assert(data.post && !strcmp(data.action, "/save") &&
           !strcmp(encoded, "site=Moon&intent=send") && data.length == strlen(encoded));
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("script submit event tests passed");
    return 0;
}
