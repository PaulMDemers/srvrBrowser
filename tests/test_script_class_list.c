#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}

static void call(sb_script_realm *realm, const char *name, sb_script_status status, int boolean) {
    sb_script_result result;
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == status);
    if (boolean) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void long_token(void) {
    size_t n = 4096;
    char *token = malloc(n + 1), *html = malloc(n + 64), *script = malloc(n + 128);
    assert(token && html && script);
    memset(token, 'x', n);
    token[n] = 0;
    snprintf(html, n + 64, "<div id=a class='%s'>A</div>", token);
    snprintf(script, n + 128, "let a=document.getElementById('a');"
             "function check(){return a.classList.contains('%s');}", token);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "check", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    free(token); free(html); free(script);
}

static void toggle_cases(void) {
    const char html[] = "<div id=a class='  a a b  '></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;"
        "function noops(){return list.toggle('a',true) && a.className==='  a a b  ' && "
        "!list.toggle('missing',false) && a.className==='  a a b  ' && "
        "!b.classList.toggle('missing',false) && !b.hasAttribute('class');}"
        "function validation(){try{list.toggle('');}catch(e){if(e.name!=='SyntaxError')return false;}"
        "try{list.toggle('x y',false);}catch(e){return e.name==='InvalidCharacterError' && a.className==='  a a b  ';}return false;}"
        "function missing(){try{list.toggle();}catch(e){return e.name==='TypeError';}return false;}"
        "function detached(){let f=list.toggle;try{f('x');}catch(e){return e.name==='TypeError';}return false;}"
        "function remove(){return !list.toggle('a') && a.className==='b';}"
        "function add(){return list.toggle('a',1) && a.className==='b a';}"
        "function undefinedForce(){return !list.toggle('a',undefined) && a.className==='b';}"
        "function forceFalse(){return !list.toggle('b',0) && a.className==='';}"
        "function pendingNoop(){list.add('pending');return !b.classList.toggle('x',false) && !b.hasAttribute('class');}"
        "function pendingMutation(){try{b.classList.toggle('x');}catch(e){return e.name==='TypeError' && list.contains('pending');}return false;}"
        "function persisted(){return a.className==='pending' && !b.hasAttribute('class');}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    const char *names[] = {"noops", "validation", "missing", "detached", "remove", "add",
                           "undefinedForce", "forceFalse", "pendingNoop", "pendingMutation"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) call(realm, names[i], SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void replace_cases(void) {
    const char html[] = "<div id=a class='  a a b  '></div><div id=b class=x></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;"
        "function noop(){return !list.replace('missing','x') && a.className==='  a a b  ' && "
        "!b.classList.replace('missing','z') && b.className==='x';}"
        "function invalid(){try{list.replace(' ','');return false;}catch(e){if(e.name!=='SyntaxError')return false;}"
        "try{list.replace('a','bad token');}catch(e){return e.name==='InvalidCharacterError' && a.className==='  a a b  ';}return false;}"
        "function missing(){try{list.replace('a');}catch(e){return e.name==='TypeError';}return false;}"
        "function detached(){let f=list.replace;try{f('a','x');}catch(e){return e.name==='TypeError';}return false;}"
        "function same(){return list.replace('a','a') && a.className==='a b';}"
        "function newToken(){return list.replace('a','c') && a.className==='c b';}"
        "function later(){return list.replace('c','b') && a.className==='b';}"
        "function earlier(){a.className='a b c';return list.replace('c','a') && a.className==='a b';}"
        "function pending(){list.add('pending');try{list.replace('a','bad token');}catch(e){"
        "return e.name==='InvalidCharacterError' && list.contains('pending') && "
        "!b.classList.replace('missing','y') && b.className==='x';}return false;}"
        "function blocked(){try{b.classList.replace('x','y');}catch(e){"
        "return e.name==='TypeError' && list.contains('pending') && b.className==='x';}return false;}"
        "function persisted(){return a.className==='a b pending' && b.className==='x';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    const char *names[] = {"noop", "invalid", "missing", "detached", "same", "newToken", "later", "earlier", "pending"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) call(realm, names[i], SB_SCRIPT_OK, 1);
    call(realm, "blocked", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void length_cases(void) {
    const char html[] = "<div id=a class='  a a B  '></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;"
        "function initial(){return list===a.classList && list.length===2 && b.classList.length===0 && "
        "a.className==='  a a B  ' && !b.hasAttribute('class');}"
        "function staged(){list.add('c');return list.length===3 && b.classList.length===0 && "
        "!b.hasAttribute('class');}"
        "function persisted(){return list.length===3 && a.className==='a B c';}"
        "function named(){a.className='x x Y';return list.length===2 && a.className==='x x Y';}"
        "function noop(){return !list.replace('missing','other') && list.length===2 && a.className==='x x Y';}"
        "function namedPersisted(){return list.length===2 && a.className==='x x Y';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "staged", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "named", SB_SCRIPT_OK, 1);
    call(realm, "noop", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "namedPersisted", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void length_budget(void) {
    char html[1024];
    size_t pos = (size_t)snprintf(html, sizeof html, "<div id=a class='");
    for (int i = 0; i < 256; ++i) { html[pos++] = 'a'; html[pos++] = ' '; }
    memcpy(html + pos, "'></div>", 9);
    const char script[] = "let a=document.getElementById('a');let original=a.className;"
                          "function read(){return a.classList.length;}"
                          "function readItem(){return a.classList.item(0);}"
                          "function intact(){return a.className===original;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_options options = sb_script_defaults();
    options.steps = 100;
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), &options, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "read", SB_SCRIPT_LIMIT, 0);
    call(realm, "intact", SB_SCRIPT_OK, 1);
    call(realm, "readItem", SB_SCRIPT_LIMIT, 0);
    call(realm, "intact", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void item_cases(void) {
    const char html[] = "<div id=a class='a a 🌙 b'></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;let saved=list.item(1);"
        "function initial(){return list.item(0)==='a' && list.item(1)==='🌙' && list.item(2)==='b' && "
        "list.item(3)===null && b.classList.item(0)===null && !b.hasAttribute('class');}"
        "function convert(){return list.item(-1)===null && list.item(-0.5)==='a' && "
        "list.item(1.9)==='🌙' && list.item(4294967296)==='a' && list.item(4294967297)==='🌙' && "
        "list.item(undefined)==='a' && list.item(null)==='a' && list.item(true)==='🌙' && "
        "list.item('2')==='b' && list.item(0/0)==='a' && list.item(1/0)==='a';}"
        "function invalid(){try{list.item();return false;}catch(e){if(e.name!=='TypeError')return false;}"
        "let f=list.item;try{f(0);}catch(e){return e.name==='TypeError';}return false;}"
        "function staged(){list.remove('a');return saved==='🌙' && list.item(0)==='🌙' && list.item(1)==='b' && "
        "b.classList.item(0)===null && !b.hasAttribute('class');}"
        "function persisted(){return saved==='🌙' && list.item(0)==='🌙' && list.item(2)===null;}"
        "function named(){a.className='z z a';return saved==='🌙' && list.item(0)==='z' && list.item(1)==='a';}"
        "function namedPersisted(){return saved==='🌙' && list.item(0)==='z' && list.item(1)==='a';}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    const char *names[] = {"initial", "convert", "invalid", "staged"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) call(realm, names[i], SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "named", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "namedPersisted", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

static void value_cases(void) {
    const char html[] = "<div id=a class='  a a 🌙  '></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;let saved=list.value;"
        "function initial(){return list===a.classList && saved==='  a a 🌙  ' && b.classList.value==='' && !b.hasAttribute('class');}"
        "function write(){list.value=' foo foo bar ';return list.value===' foo foo bar ' && a.className===' foo foo bar ' && "
        "a.getAttribute('class')===' foo foo bar ' && list.length===2 && list.item(1)==='bar' && a.matches('.foo') && "
        "b.classList.value==='' && !b.hasAttribute('class');}"
        "function persisted(){return list.value===' foo foo bar ' && saved==='  a a 🌙  ' && a.matches('.foo');}"
        "function tokens(){list.add('next');return list.value==='foo bar next' && list.length===3;}"
        "function empty(){list.value='';return list.value==='' && a.hasAttribute('class') && list.length===0;}"
        "function name(){a.className=' x x y ';return list.value===' x x y ' && list.length===2;}"
        "function invalid(){list.value='temporary';list.value='bad\\0token';}"
        "function pending(){list.value='different';return list.value==='different';}"
        "function other(){b.classList.value='other';}"
        "function after(){return list.value===' x x y ' && !b.hasAttribute('class');}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL; sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1); call(realm, "write", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call(realm, "persisted", SB_SCRIPT_OK, 1);
    call(realm, "tokens", SB_SCRIPT_OK, 1); call(realm, "empty", SB_SCRIPT_OK, 1);
    call(realm, "name", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "invalid", SB_SCRIPT_TYPE, 0); call(realm, "after", SB_SCRIPT_OK, 1);
    call(realm, "pending", SB_SCRIPT_OK, 1); call(realm, "other", SB_SCRIPT_TYPE, 0);
    call(realm, "after", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}

static void forwarded_class_cases(void) {
    const char html[] = "<div id=a class='  a a 🌙  '></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;let saved=list.toString();"
        "function initial(){return saved==='  a a 🌙  ' && b.classList.toString()==='' && !b.hasAttribute('class');}"
        "function detached(){let f=list.toString;try{f();}catch(e){return e.name==='TypeError';}return false;}"
        "function change(){a.classList=' foo foo bar ';return list===a.classList && list.toString()===' foo foo bar ' && "
        "a.className===' foo foo bar ' && list.length===2 && a.matches('.foo');}"
        "function persisted(){return list.toString()===' foo foo bar ' && saved==='  a a 🌙  ' && a.matches('.foo');}"
        "function tokens(){list.add('next');return list.toString()==='foo bar next';}"
        "function empty(){a.classList='';return list.toString()==='' && a.hasAttribute('class');}"
        "function pending(){a.classList='pending';return list.toString()==='pending';}"
        "function bad(){b.classList='other';}"
        "function rollback(){return list.toString()===' foo foo bar ' && !b.hasAttribute('class');}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL; sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1); call(realm, "detached", SB_SCRIPT_OK, 1);
    call(realm, "change", SB_SCRIPT_OK, 1); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "persisted", SB_SCRIPT_OK, 1); call(realm, "tokens", SB_SCRIPT_OK, 1);
    call(realm, "empty", SB_SCRIPT_OK, 1); call(realm, "pending", SB_SCRIPT_OK, 1);
    call(realm, "bad", SB_SCRIPT_TYPE, 0); call(realm, "rollback", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}

int main(void) {
    const char html[] = "<div id=a class='  Alpha Alpha beta&#9;'>A</div><div id=b>B</div>";
    const char script[] =
        "let a=document.getElementById('a'); let b=document.getElementById('b');"
        "let list=a.classList;"
        "function initial(){return list===a.classList && list!==b.classList && "
        "list.contains('Alpha') && !list.contains('alpha') && !list.contains('') && !list.contains('a b');}"
        "function add(){list.add('beta','new','new'); return a.className==='Alpha beta new' && "
        "a.getAttribute('class')==='Alpha beta new' && list.contains('new');}"
        "function added(){return list.contains('new') && a.className==='Alpha beta new';}"
        "function atomic(){try{list.add('fresh','');}catch(e){if(e.name!=='SyntaxError')return false;}"
        "try{list.add('fresh','bad token');}catch(e){return e.name==='InvalidCharacterError' && "
        "!list.contains('fresh') && a.className==='Alpha beta new';}return false;}"
        "function badEmpty(){list.add('');}"
        "function badSpace(){list.remove('x\\ty');}"
        "function remove(){list.remove('Alpha','new','new');return a.className==='beta';}"
        "function missing(){b.classList.add();b.classList.remove();b.classList.remove('x');"
        "return !b.hasAttribute('class');}"
        "function named(){a.className='fromName';return list.contains('fromName') && !list.contains('beta');}"
        "function listAfterName(){return list.contains('fromName') && a.className==='fromName';}"
        "function listWrite(){list.add('fromList');return a.className==='fromName fromList';}"
        "function classAfterList(){return a.className==='fromName fromList' && list.contains('fromList');}"
        "function twoTargets(){list.add('pending');try{b.classList.add('forbidden');}"
        "catch(e){return e.name==='TypeError' && list.contains('pending') && !b.hasAttribute('class');}return false;}"
        "function pendingDone(){return list.contains('pending') && !b.hasAttribute('class');}"
        "function empty(){b.classList.add('x');b.classList.remove('x');return b.hasAttribute('class') && b.className==='';}"
        "function emptyDone(){return b.hasAttribute('class') && b.className==='';}"
        "function detached(){let f=list.add;try{f('x');}catch(e){return e.name==='TypeError';}return false;}"
        "function missingArg(){try{list.contains();}catch(e){return e.name==='TypeError';}return false;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial", SB_SCRIPT_OK, 1);
    call(realm, "detached", SB_SCRIPT_OK, 1);
    call(realm, "missingArg", SB_SCRIPT_OK, 1);
    call(realm, "add", SB_SCRIPT_OK, 1);
    call(realm, "atomic", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "added", SB_SCRIPT_OK, 1);
    call(realm, "badEmpty", SB_SCRIPT_SYNTAX, 0);
    call(realm, "badSpace", SB_SCRIPT_INVALID_CHARACTER, 0);
    call(realm, "remove", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "missing", SB_SCRIPT_OK, 1);
    call(realm, "named", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "listAfterName", SB_SCRIPT_OK, 1);
    call(realm, "listWrite", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "classAfterList", SB_SCRIPT_OK, 1);
    call(realm, "twoTargets", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "pendingDone", SB_SCRIPT_OK, 1);
    call(realm, "empty", SB_SCRIPT_OK, 1);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "emptyDone", SB_SCRIPT_OK, 1);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    long_token();
    toggle_cases();
    replace_cases();
    length_cases();
    length_budget();
    item_cases();
    value_cases();
    forwarded_class_cases();
    return 0;
}
