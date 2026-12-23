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
typedef struct { sb_script_realm *realm; unsigned inputs, changes; } observer;
static unsigned forward(void *context, const sb_view *view, const sb_event *event) {
    observer *state = context;
    if (event->phase != SB_AT_TARGET || (event->type != SB_INPUT && event->type != SB_CHANGE)) return 0;
    sb_script_result result;
    unsigned flags = 0;
    assert(sb_script_dom_dispatch_with_flags(state->realm, view, event, &flags, &result) == SB_SCRIPT_OK && !flags);
    sb_script_result_dispose(&result);
    if (event->type == SB_INPUT) ++state->inputs; else ++state->changes;
    return 0;
}
static void truth(sb_script_realm *realm, const char *name) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void status(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    sb_script_result_dispose(&result);
}
static size_t focus_id(sb_view *view, const char *id) {
    for (int i = 0; i < 32; ++i) {
        size_t target = sb_view_focus_next(view, 0);
        const char *found = sb_view_element_id(view, target);
        if (found && !strcmp(found, id)) return target;
    }
    assert(0);
    return 0;
}

typedef struct {
    sb_script_result *result;
    sb_view *view;
    size_t threshold;
    int mode, triggered;
} conversion_poll_state;
static int conversion_poll(void *context) {
    conversion_poll_state *state = context;
    if (!state->mode || state->triggered || state->result->steps < state->threshold) return 0;
    state->triggered = 1;
    if (state->mode == 1) return 1;
    assert(!sb_view_field_select(state->view, 0, 512));
    assert(!sb_view_field_insert(state->view, "changed"));
    return 0;
}
static size_t get_steps(sb_script_realm *realm, const char *name, sb_script_result *result) {
    assert(sb_script_realm_call(realm, name, strlen(name), result) == SB_SCRIPT_OK);
    assert(result->kind == SB_SCRIPT_STRING);
    return result->steps;
}
static void conversion_interruptions(void) {
    char long_value[513]; memset(long_value, 'x', 512); long_value[512] = 0;
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<input id='f' value='x'><select id='s'><option value='x'>Short</option>"
        "<option value='%s'>Long</option></select>", long_value);
    assert(n > 0 && (size_t)n < sizeof html);
    const char script[] = "let f=document.getElementById('f'); let s=document.getElementById('s');"
                          "function readField(){return f.value;} function readOption(){return s.value;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 500));
    sb_script_result result;
    conversion_poll_state state = {.result = &result, .view = view};
    sb_script_options options = sb_script_defaults(); options.cancelled = conversion_poll; options.context = &state;
    sb_script_realm *realm = NULL;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    size_t short_option = get_steps(realm, "readOption", &result);
    sb_script_result_dispose(&result);
    size_t field = focus_id(view, "f");
    size_t select = focus_id(view, "s");
    assert(field && select && !sb_view_choose(view, select, 1));
    size_t long_option = get_steps(realm, "readOption", &result);
    assert(result.string_length == 512 && long_option > short_option + 2);
    sb_script_result_dispose(&result);
    state.threshold = short_option + (long_option - short_option) / 2;
    state.mode = 1; state.triggered = 0;
    assert(sb_script_realm_call(realm, "readOption", 10, &result) == SB_SCRIPT_CANCELLED &&
           state.triggered && !result.string && result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    state.mode = 0;
    (void)get_steps(realm, "readOption", &result);
    assert(result.string_length == 512 && result.string[0] == 'x' && result.string[511] == 'x');
    sb_script_result_dispose(&result);
    assert(!sb_view_focus(view, field));
    size_t short_field = get_steps(realm, "readField", &result);
    sb_script_result_dispose(&result);
    assert(!sb_view_field_select(view, 0, 1) && !sb_view_field_insert(view, long_value));
    size_t long_field = get_steps(realm, "readField", &result);
    assert(result.string_length == 512 && long_field > short_field + 2);
    sb_script_result_dispose(&result);
    state.threshold = short_field + (long_field - short_field) / 2;
    state.mode = 2; state.triggered = 0;
    assert(sb_script_realm_call(realm, "readField", 9, &result) == SB_SCRIPT_OK && state.triggered &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 512);
    for (size_t i = 0; i < 512; ++i) assert(result.string[i] == 'x');
    sb_script_result_dispose(&result);
    assert(!strcmp(sb_view_field_value(view, field), "changed"));
    state.mode = 0;
    (void)get_steps(realm, "readField", &result);
    assert(result.string_length == 7 && result.string[0] == 'c');
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

int main(void) {
    const char html[] =
        "<form id='form' novalidate><input id='field' required value='初 &amp; 雪'>"
        "<input id='on' type='checkbox' required><input id='emptycheck' type='checkbox' value=''>"
        "<input id='submit' type='submit' formnovalidate value='Send &amp; go'>"
        "<button id='button' value='payload'>Visible caption</button>"
        "<button id='default'>Other caption</button>"
        "<select id='select'><option>Alpha &amp; 雪🌙</option><option value='key&amp;二🌙'>Second</option>"
        "<option disabled value='blocked'>Blocked</option></select>"
        "<select id='empty'></select><select id='disabled' disabled required='false'><option value='locked'>Locked</option></select>"
        "<select id='selecteddisabled'><option value='yes'>Yes</option><option selected disabled value='🌙'>Blocked</option></select>"
        "<input id='station' readonly value='Ridge-07'>"
        "<input id='lengths' minlength=2 maxlength=9 value='A🌙'>"
        "<input id='invalidlength' minlength=-1 maxlength=garbage>"
        "<div id='plain'>Text</div></form>";
    const char script[] =
        "let field=document.getElementById('field'); let on=document.getElementById('on');"
        "let emptycheck=document.getElementById('emptycheck'); let submit=document.getElementById('submit');"
        "let button=document.getElementById('button'); let def=document.getElementById('default');"
        "let select=document.getElementById('select'); let empty=document.getElementById('empty');"
        "let disabled=document.getElementById('disabled'); let plain=document.getElementById('plain');"
        "let sd=document.getElementById('selecteddisabled');"
        "function flags(){return field.required && on.required && !emptycheck.required && "
            "disabled.required && !select.required && document.getElementById('form').noValidate && "
            "submit.formNoValidate && !button.formNoValidate && !field.readOnly && "
            "document.getElementById('station').readOnly;}"
        "function wrongFlag(){return button.required;} function flagWrite(){field.required=false;}"
        "function lengths(){let x=document.getElementById('lengths'); "
            "let bad=document.getElementById('invalidlength'); "
            "return x.minLength===2 && x.maxLength===9 && x.value.length===3 && "
            "field.minLength===-1 && field.maxLength===-1 && "
            "bad.minLength===-1 && bad.maxLength===-1;}"
        "function lengthWrite(){document.getElementById('lengths').maxLength=5;}"
        "function wrongLength(){return on.minLength;}"
        "let fieldInput=false; let fieldChange=false; let selectInput=false; let selectChange=false;"
        "function fi(e){fieldInput=e.target===field && e.target.value==='東京 & 光';}"
        "function fc(e){fieldChange=e.target===field && e.target.value==='東京 & 光';}"
        "function si(e){selectInput=e.target===select && e.target.value==='key&二🌙' && e.target.selectedIndex===1;}"
        "function sc(e){selectChange=e.target===select && e.target.value==='key&二🌙' && e.target.selectedIndex===1;}"
        "field.addEventListener('input',fi); field.addEventListener('change',fc);"
        "select.addEventListener('input',si); select.addEventListener('change',sc);"
        "function initial(){return field.value==='初 & 雪' && on.value==='on' && emptycheck.value==='' && "
            "submit.value==='Send & go' && button.value==='payload' && def.value==='' && "
            "select.value==='Alpha & 雪🌙' && select.selectedIndex===0 && "
            "empty.value==='' && empty.selectedIndex===-1 && disabled.value==='locked' && disabled.selectedIndex===0 && sd.value==='🌙' && sd.selectedIndex===1;}"
        "function fieldOld(){return field.value==='初 & 雪';}"
        "function fieldNew(){return field.value==='東京 & 光' && fieldInput && fieldChange;}"
        "function selection(){return select.value==='key&二🌙' && select.selectedIndex===1 && selectInput && selectChange;}"
        "function badRead(){return plain.value;} function badIndex(){return field.selectedIndex;}"
        "function badWrite(){field.value='bad';} function badChoice(){select.selectedIndex=0;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 500));
    sb_script_result result;
    sb_script_realm *realm = NULL;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK && realm);
    sb_script_result_dispose(&result);
    observer state = {.realm = realm};
    sb_view_set_event_handler(view, forward, &state);
    truth(realm, "initial");
    truth(realm, "flags");
    truth(realm, "lengths");
    status(realm, "lengthWrite", SB_SCRIPT_TYPE);
    status(realm, "wrongLength", SB_SCRIPT_TYPE);
    truth(realm, "lengths");
    status(realm, "wrongFlag", SB_SCRIPT_TYPE);
    status(realm, "flagWrite", SB_SCRIPT_TYPE);
    truth(realm, "flags");
    size_t field = focus_id(view, "field");
    assert(field && !sb_view_field_select(view, 0, strlen("初 & 雪")));
    assert(!sb_view_field_preedit(view, "東京"));
    truth(realm, "fieldOld");
    assert(!sb_view_field_insert(view, "東京 & 光"));
    size_t select = focus_id(view, "select");
    assert(select && state.inputs == 1 && state.changes == 1);
    truth(realm, "fieldNew");
    assert(sb_view_choose(view, select, 2) == -1);
    assert(!sb_view_choose(view, select, 1));
    assert(state.inputs == 2 && state.changes == 2);
    truth(realm, "selection");
    assert(!sb_view_layout(view, 320) && !sb_view_set_zoom(view, 110));
    truth(realm, "fieldNew"); truth(realm, "selection");
    status(realm, "badRead", SB_SCRIPT_TYPE);
    status(realm, "badIndex", SB_SCRIPT_TYPE);
    status(realm, "badWrite", SB_SCRIPT_TYPE);
    status(realm, "badChoice", SB_SCRIPT_TYPE);
    truth(realm, "selection");
    const char replacement[] = "<input id='field' value='new'>";
    assert(!sb_view_load_html(view, replacement, strlen(replacement)));
    status(realm, "fieldNew", SB_SCRIPT_INVALID);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    conversion_interruptions();
    puts("script control value tests passed");
    return 0;
}
