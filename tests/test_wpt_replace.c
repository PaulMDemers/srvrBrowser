#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Selected original string-token checkReplace invocations from WPT
 * Element-classlist.html. The original harness, mutation observers, null and
 * undefined coercion, and SVG/XHTML cases are outside this adapter. The
 * helper and flush checks below are adapter-authored. */
static const char *cases[] = {
    "checkReplace(\"a\", \"a\", \"a\", true, \"a\");",
    "checkReplace(\"a\", \"a\", \"b\", true, \"b\");",
    "checkReplace(\"a\", \"A\", \"b\", false, \"a\");",
    "checkReplace(\"a a a  b\", \"a\", \"a\", true, \"a b\");",
    "checkReplace(\"a a a  b\", \"c\", \"d\", false, \"a a a  b\");",
    "checkReplace(\" \", \"a\", \"b\", false, \" \");",
    "checkReplace(\"a b c\", \"b\", \"d\", true, \"a d c\");",
    "checkReplace(\"a b c\", \"c\", \"a\", true, \"a b\");",
    "checkReplace(\"c b a\", \"c\", \"a\", true, \"a b\");",
    "checkReplace(\"a b a\", \"b\", \"c\", true, \"a c\");"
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
        char script[4096];
        n = snprintf(script, sizeof script,
            "let e=document.getElementById('target');let last='';"
            "function checkReplace(before,oldToken,newToken,res,after){e.className=before;last=after;"
            "return e.classList.replace(oldToken,newToken)===res && e.className===after;}"
            "function run(){return %s}function persisted(){return e.className===last;}", cases[i]);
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
    puts("WPT classList replace subset: 10 selected string-token cases");
    return 0;
}
