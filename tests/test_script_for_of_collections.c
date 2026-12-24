#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static void call(sb_script_realm *realm, const char *name, sb_script_status expected, int truth) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (truth && (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (truth)
        assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void budget(void) {
    char html[5000];
    size_t used = 0;
    for (int i = 0; i < 80; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<span class=x></span>");
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    const char script[] = "let list=document.getElementsByClassName('x');"
                          "function work(){for(const x of list){}return true;}function intact(){return true;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults();
    options.steps = 150;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "work", SB_SCRIPT_LIMIT, 0);
    call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);

    char tokens_html[3000];
    used = (size_t)snprintf(tokens_html, sizeof tokens_html, "<span id=token class='");
    for (int i = 0; i < 50; ++i) {
        int n = snprintf(tokens_html + used, sizeof tokens_html - used, "t%d ", i);
        assert(n > 0 && (size_t)n < sizeof tokens_html - used);
        used += (size_t)n;
    }
    int n = snprintf(tokens_html + used, sizeof tokens_html - used, "'></span>");
    assert(n > 0 && (size_t)n < sizeof tokens_html - used);
    used += (size_t)n;
    const char token_script[] = "let list=document.getElementById('token').classList;"
                                "function work(){for(const x of list){}return true;}function intact(){return true;}";
    view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, tokens_html, used) && !sb_view_layout(view, 320));
    realm = NULL;
    assert(sb_script_dom_create(view, token_script, strlen(token_script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "work", SB_SCRIPT_LIMIT, 0);
    call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

typedef struct {
    int armed;
    unsigned polls;
} cancellation;
static int cancelled(void *context) {
    cancellation *state = context;
    return state->armed && ++state->polls >= 250;
}

static void cancellation_test(void) {
    const char html[] = "<div><span id=a class='x'></span><span class=x></span><span class=x></span>"
                        "<span class=x></span><span class=x></span><span class=x></span><span class=x></span></div>";
    const char script[] = "let a=document.getElementById('a');let live=document.getElementsByClassName('x');let done=0;"
                          "function work(){for(const x of live){x.className='done';done++;let i=0;"
                          "while(i<10){let q=document.querySelectorAll('.x');i++;}}return true;}"
                          "function intact(){return done>0 && a.className==='x';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    cancellation state = {0};
    sb_script_options options = sb_script_defaults();
    options.cancelled = cancelled;
    options.context = &state;
    options.steps = 1000000;
    options.memory_bytes = 131072;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    state.armed = 1;
    call(realm, "work", SB_SCRIPT_CANCELLED, 0);
    state.armed = 0;
    call(realm, "intact", SB_SCRIPT_OK, 1);
    call(realm, "work", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

int main(void) {
    const char html[] =
        "<div id=root><span id=a class='x guard'></span><span id=b class=x></span>"
        "<span id=c class=x></span><span id=token class='a b c'></span><button class=guard></button></div>";
    const char script[] =
        "let root=document.getElementById('root');let a=document.getElementById('a');"
        "let b=document.getElementById('b');let c=document.getElementById('c');let "
        "token=document.getElementById('token');"
        "let live=document.getElementsByClassName('x');let guard=document.getElementsByClassName('guard');"
        "function tokens(){let seen='';for(const t of token.classList){seen+=t;if(t==='a')token.classList.remove('a');}"
        "return seen==='ac' && token.className==='b c';}"
        "function shift(){let seen='';for(const x of live){seen+=x.id;x.classList.remove('x');}"
        "return seen==='ac' && live.length===1 && live[0]===b && !a.classList.contains('x') && c.className==='';}"
        "function persisted(){return live.length===1 && live[0]===b && token.className==='b c' && "
        "a.className==='guard';}"
        "function children(){let seen='';for(const x of root.children){seen+=x.id;}return seen==='abctoken';}"
        "function tags(){let n=0;for(const x of root.getElementsByTagName('span')){n++;}return n===4;}"
        "function grow(){let seen='';for(const x of live){seen+=x.id;if(x===b)c.classList.add('x');}"
        "return seen==='bc' && live.length===2 && live[1]===c;}"
        "function appendTokens(){let seen='';for(const t of "
        "token.classList){seen+=t;if(t==='b')token.classList.add('d');}"
        "return seen==='bcd' && token.className==='b c d';}"
        "function invalid(){for(const x of a.dataset){}return true;}"
        "function bad(){for(const x of guard){x.className='guard bad';}return true;}"
        "function ephemeral(){let n=0;for(const x of document.getElementsByClassName('guard')){"
        "if(x===a){let i=0;while(i<80){let q=document.querySelectorAll('span');i++;}n++;}}return n===1;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_options options = sb_script_defaults();
    options.memory_bytes = 131072;
    options.steps = 1000000;
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "invalid", SB_SCRIPT_TYPE, 0);
    call(realm, "children", SB_SCRIPT_OK, 1);
    call(realm, "tags", SB_SCRIPT_OK, 1);
    call(realm, "tokens", SB_SCRIPT_OK, 1);
    call(realm, "shift", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "bad", SB_SCRIPT_TYPE, 0);
    call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "ephemeral", SB_SCRIPT_OK, 1);
    call(realm, "grow", SB_SCRIPT_OK, 1);
    call(realm, "appendTokens", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(!sb_view_load_html(view, "<p>new</p>", 10));
    call(realm, "persisted", SB_SCRIPT_INVALID, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    budget();
    cancellation_test();
    puts("live collection for-of passed");
    return 0;
}
