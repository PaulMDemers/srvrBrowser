#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void check_bool(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void check_status(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    sb_script_result_dispose(&result);
}
static size_t index_of(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}
typedef struct {
    sb_view *view;
    size_t polls, target;
    int armed, fired, mode;
} poll_state;
static int interrupt_query(void *context) {
    poll_state *state = context;
    if (!state->armed || state->fired) return 0;
    ++state->polls;
    if (!state->target || state->polls != state->target) return 0;
    state->fired = 1;
    if (state->mode == 0) return 1;
    if (state->mode == 1) {
        const char replacement[] = "<p id=replacement>New document</p>";
        assert(!sb_view_load_html(state->view, replacement, strlen(replacement)));
    } else {
        sb_view_destroy(state->view);
        state->view = NULL;
    }
    return 0;
}
/* Poll at every reachable point of a staged class/text update followed by a
 * filtered nth and nested relational match. A fresh realm isolates each run. */
static void interruption_sweep(void) {
    const char html[] = "<div id=box><p class=item>A</p><p class=item>B</p>"
        "<p id=edit>Original</p><p class=item>C</p><p class=item>D</p></div>";
    const char script[] =
        "let edit=document.getElementById('edit');"
        "function run(){edit.className='hot';edit.textContent='';"
        "return document.querySelector('#box:has(> p:nth-child(2 of :is(.item,.hot)))')!==null && "
        "edit.matches(':empty[class=hot]');}"
        "function original(){return edit.className==='' && edit.textContent==='Original';}";
    size_t total = 0;
    for (int mode = -1; mode < 3; ++mode) {
        size_t trials = mode < 0 ? 1 : total;
        for (size_t trial = 1; trial <= trials; ++trial) {
            poll_state state = {.mode = mode, .target = mode < 0 ? 0 : trial};
            state.view = sb_view_create(measure, NULL, NULL);
            assert(state.view && !sb_view_load_html(state.view, html, strlen(html)) &&
                   !sb_view_layout(state.view, 200));
            sb_script_options options = sb_script_defaults();
            options.cancelled = interrupt_query;
            options.context = &state;
            sb_script_realm *realm = NULL;
            sb_script_result result = {0};
            assert(sb_script_dom_create(state.view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
            sb_script_result_dispose(&result);
            state.armed = 1;
            sb_script_status status = sb_script_realm_call(realm, "run", 3, &result);
            state.armed = 0;
            if (mode < 0) {
                assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
                total = state.polls;
                assert(total > 0 && total < 2000);
                printf("selector interruption sweep: %zu polls\n", total);
            } else {
                assert(state.fired && state.polls == trial);
                assert(status == (mode == 0 ? SB_SCRIPT_CANCELLED : SB_SCRIPT_INVALID));
            }
            sb_script_result_dispose(&result);
            if (mode == 0) {
                assert(strstr(sb_view_text(state.view), "Original"));
                check_bool(realm, "original");
                assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
                assert(strstr(sb_view_text(state.view), "Original"));
            } else if (mode > 0) {
                if (mode == 1) assert(strstr(sb_view_text(state.view), "New document"));
                check_status(realm, "original", SB_SCRIPT_INVALID);
                assert(sb_script_dom_flush(realm) == SB_SCRIPT_INVALID);
            }
            assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
            if (state.view) sb_view_destroy(state.view);
        }
    }
}
/* A staged mutation must not require a full copy of the document inside
 * the realm. The surrounding siblings make that cost visible at 128 KiB. */
static void bounded_staged_query(void) {
    char html[32768];
    size_t used = (size_t)snprintf(html, sizeof html, "<div id=box>");
    for (int i = 0; i < 1000; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<p></p>");
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    int n = snprintf(html + used, sizeof html - used, "<p id=edit>Original</p></div>");
    assert(n > 0 && (size_t)n < sizeof html - used);
    used += (size_t)n;
    const char *script =
        "let edit=document.getElementById('edit');let box=document.getElementById('box');"
        "function empty(){edit.className='hot';edit.textContent='';"
        "return document.querySelector('#box:has(> p.hot:empty)')===box && "
        "box.matches(':has(> p.hot:empty)') && edit.matches('[class=hot]:empty');}"
        "function restore(){edit.textContent='Restored';"
        "return !edit.matches(':empty') && edit.matches('[class=hot]') && "
        "document.querySelector('#box:has(> p.hot:empty)')===null && "
        "box.matches(':has(> p.hot:not(:empty))');}"
        "function done(){return edit.textContent==='Restored' && edit.className==='hot' && "
        "!edit.matches(':empty');}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 200));
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 128 * 1024;
    options.steps = 1000000;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check_bool(realm, "empty");
    assert(strstr(sb_view_text(view), "Original"));
    check_bool(realm, "restore");
    assert(strstr(sb_view_text(view), "Original") && !strstr(sb_view_text(view), "Restored"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(!strstr(sb_view_text(view), "Original") && strstr(sb_view_text(view), "Restored"));
    check_bool(realm, "done");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}
int main(void) {
    const char *html = "<html id=root><body><div id=box>"
        "<p id=one class=item>One</p><p id=two class=item>Two</p>"
        "<p id=edit>Original</p></div><p id=outside>Outside</p></body></html>";
    const char *script =
        "let box=document.getElementById('box');"
        "let one=document.getElementById('one');let two=document.getElementById('two');"
        "let edit=document.getElementById('edit');let root=document.getElementById('root');"
        "function order(){return document.querySelector('#one,#two')===two && "
        "box.querySelector('p#one,p#two')===two && box.querySelector(':scope > p')===two && "
        "box.querySelector(':scope > p:nth-child(2 of p)')===one;}"
        "function identity(){return document.querySelector('#one')===one && "
        "box.querySelector('#one')===one && box.querySelector('body #one')===one && "
        "one.closest('#one')===one && "
        "one.closest('#box')===box && one.closest('.missing')===null && "
        "document.querySelector('.missing')===null && box.querySelector('#box')===null;}"
        "function scope(){return document.querySelector(':scope')===root && "
        "box.matches(':scope') && box.closest(':scope')===box && "
        "one.closest(':scope:has(> #one)')===null && "
        "box.querySelector(':scope')===null && one.matches(':is(#one,.missing)') && "
        "box.matches(':has(> #one)') && !one.matches(':has(> #two)');}"
        "function initial(){return edit.matches(':not([class]):not(:empty)') && "
        "document.querySelector('[class=hot]')===null;}"
        "function stage(){edit.className='hot';edit.textContent='';"
        "return edit.matches('[class=hot]:empty') && "
        "document.querySelector('[class=hot]:empty')===edit && "
        "box.querySelector(':scope > p:empty')===edit && box.matches(':has(> p.hot:empty)');}"
        "function staged(){return edit.matches('[class=hot]:empty') && "
        "document.querySelector('[class=hot]')===edit && one.closest('#box')===box;}"
        "function docInvalid(){return document.querySelector('div[');}"
        "function elementInvalid(){return box.querySelector(':not(');}"
        "function matchesInvalid(){return box.matches('');}"
        "function closestInvalid(){return box.closest('> p');}"
        "function docNoarg(){return document.querySelector();}"
        "function elementNoarg(){return box.querySelector();}"
        "function matchesNoarg(){return box.matches();}"
        "function closestNoarg(){return box.closest();}"
        "function catchSyntax(){try{document.querySelector('p[');}"
        "catch(e){return e.name==='SyntaxError';}return false;}"
        "function invalidGroup(){return document.querySelector('p,:unsupported');}"
        "function detached(){let f=box.matches;return f('p');}"
        "function overLimit(){edit.className='bad';edit.textContent='broken';"
        "return document.querySelector('p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p,p');}"
        "function refill(){edit.textContent='Restored';return !edit.matches(':empty') && "
        "edit.matches('[class=hot]');}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));

    /* Keep parent-first storage, but reverse the first two linked siblings.
     * Selection must follow DOM links, not node indices or selector-list order. */
    size_t box = index_of(v, "box"), one = index_of(v, "one"), two = index_of(v, "two");
    size_t edit = index_of(v, "edit");
    assert(one < two && v->doc.nodes[box].first == one && v->doc.nodes[one].next == two &&
           v->doc.nodes[two].next == edit);
    v->doc.nodes[box].first = two;
    v->doc.nodes[two].next = one;
    v->doc.nodes[one].next = edit;

    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check_bool(realm, "order");
    check_bool(realm, "identity");
    check_bool(realm, "scope");
    check_bool(realm, "initial");
    check_status(realm, "docInvalid", SB_SCRIPT_SYNTAX);
    check_status(realm, "elementInvalid", SB_SCRIPT_SYNTAX);
    check_status(realm, "matchesInvalid", SB_SCRIPT_SYNTAX);
    check_status(realm, "closestInvalid", SB_SCRIPT_SYNTAX);
    check_status(realm, "docNoarg", SB_SCRIPT_TYPE);
    check_status(realm, "elementNoarg", SB_SCRIPT_TYPE);
    check_status(realm, "matchesNoarg", SB_SCRIPT_TYPE);
    check_status(realm, "closestNoarg", SB_SCRIPT_TYPE);
    check_bool(realm, "catchSyntax");
    check_status(realm, "invalidGroup", SB_SCRIPT_SYNTAX);
    check_status(realm, "detached", SB_SCRIPT_TYPE);
    check_bool(realm, "stage");
    assert(strstr(sb_view_text(v), "Original"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(!strstr(sb_view_text(v), "Original"));
    check_bool(realm, "staged"); /* Empty remains :empty after publication. */
    check_status(realm, "overLimit", SB_SCRIPT_LIMIT);
    check_bool(realm, "staged"); /* Failed call rolled back both writes. */
    check_bool(realm, "order");
    check_bool(realm, "refill"); /* Detached empty text is visible again in the overlay. */
    assert(!strstr(sb_view_text(v), "Restored"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(v), "Restored"));
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
    interruption_sweep();
    bounded_staged_query();
    puts("script DOM selector APIs passed");
    return 0;
}
