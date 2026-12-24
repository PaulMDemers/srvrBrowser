#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The 13 original checkLength invocations from pinned WPT
 * dom/nodes/Element-classlist.html. The helper and flush checks are adapted;
 * the WPT harness and its other element types are not executed. */
static const char *cases[] = {
    "checkLength(null, 0);",
    "checkLength(\"\", 0);",
    "checkLength(\"   \\t  \\f\", 0);",
    "checkLength(\"a\", 1);",
    "checkLength(\"a A\", 2);",
    "checkLength(\"\\r\\na\\t\\f\", 1);",
    "checkLength(\"a a\", 1);",
    "checkLength(\"a a a a a a\", 1);",
    "checkLength(\"a a b b\", 2);",
    "checkLength(\"a A B b\", 4);",
    "checkLength(\"a b c c b a a b c c\", 3);",
    "checkLength(\"   a  a b\", 2);",
    "checkLength(\"a\\tb\\nc\\fd\\re f\", 6);"
};
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static void call_true(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char path[2048], fixture[65536];
    int n = snprintf(path, sizeof path, "%s/dom/nodes/Element-classlist.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(fixture, 1, sizeof fixture - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    fixture[length] = 0;
    const char html[] = "<div id=target></div>";
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const char *original = strstr(fixture, cases[i]);
        assert(original && !strstr(original + strlen(cases[i]), cases[i]));
        char script[2048];
        n = snprintf(script, sizeof script,
            "let e=document.getElementById('target');let last=null;let expected=0;"
            "function checkLength(value,len){last=value;expected=len;"
            "if(value!==null)e.className=value;return e.classList.length===len;}"
            "function run(){return %s}"
            "function persisted(){if(last===null)return !e.hasAttribute('class') && e.classList.length===expected;"
            "return e.className===last && e.classList.length===expected;}", cases[i]);
        assert(n > 0 && (size_t)n < sizeof script);
        sb_view *view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
        sb_script_realm *realm = NULL;
        sb_script_result result = {0};
        assert(sb_script_dom_create(view, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
        sb_script_result_dispose(&result);
        call_true(realm, "run");
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        call_true(realm, "persisted");
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
        sb_view_destroy(view);
    }
    puts("WPT classList length subset: 13 cases");
    return 0;
}
