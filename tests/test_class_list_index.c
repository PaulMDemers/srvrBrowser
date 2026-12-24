#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static void check(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
int main(void) {
    const char html[] = "<div id=a class='card card'></div><div id=b></div>";
    const char script[] =
        "let a=document.getElementById('a');let b=document.getElementById('b');let list=a.classList;"
        "function initial(){return list[0]==='card' && list['0']==='card' && list[1]===undefined && list.item(1)===null && b.classList[0]===undefined;}"
        "function widen(){a.classList='card card:wide';return list[1]==='card:wide' && list['1']==='card:wide';}"
        "function wide(){return list[1]==='card:wide' && list[2]===undefined && list.item(2)===null;}"
        "function restore(){a.classList='card';return list[1]===undefined && list[0]==='card';}"
        "function restored(){return list[1]===undefined && list.item(1)===null && list[0]==='card' && list[4294967294]===undefined;}"
        "function noncanonical(){return list['01'];}"
        "function maxIndex(){return list['4294967295'];}"
        "function otherHost(){return a[0];}"
        "function write(){list[0]='bad';}"
        "function duplicates(){a.className='  aa AA aa  ';return list[0]==='aa' && list[1]==='AA' && list[2]===undefined;}"
        "function whitespaceRead(){return list[0]==='a' && list[1]==='b' && list[2]===undefined;}"
        "function whitespace(){a.className='\\t\\n\\f\\r a\\t\\n\\f\\r b\\t\\n\\f\\r ';return list[0]==='a' && list[1]==='b' && list[2]===undefined;}";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "initial"); check(realm, "widen");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); check(realm, "wide");
    check(realm, "restore"); assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); check(realm, "restored");
    const char *unsupported[] = {"noncanonical", "maxIndex", "otherHost", "write"};
    for (size_t i = 0; i < sizeof unsupported / sizeof unsupported[0]; ++i) {
        assert(sb_script_realm_call(realm, unsupported[i], strlen(unsupported[i]), &result) == SB_SCRIPT_TYPE);
        sb_script_result_dispose(&result);
    }
    check(realm, "restored"); check(realm, "duplicates"); check(realm, "whitespace");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); check(realm, "whitespaceRead");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    return 0;
}
