#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Six original WPT checkItems inputs and supported indexed assertions.
 * Negative and 0xffffffff bracket keys, the full harness, and other element
 * types are excluded because non-index host properties are unsupported. */
typedef struct { const char *original, *value, *checks; } item_case;
static const item_case cases[] = {
    {"checkItems(null, []);", "null", ""},
    {"checkItems(\"a\", [\"a\"]);", "\"a\"", "e.classList.item(0)==='a' && e.classList[0]==='a' && "},
    {"checkItems(\"aa AA aa\", [\"aa\", \"AA\"]);", "\"aa AA aa\"", "e.classList.item(0)==='aa' && e.classList[0]==='aa' && e.classList.item(1)==='AA' && e.classList[1]==='AA' && "},
    {"checkItems(\"a b\", [\"a\", \"b\"]);", "\"a b\"", "e.classList.item(0)==='a' && e.classList[0]==='a' && e.classList.item(1)==='b' && e.classList[1]==='b' && "},
    {"checkItems(\"   a  a b\", [\"a\", \"b\"]);", "\"   a  a b\"", "e.classList.item(0)==='a' && e.classList[0]==='a' && e.classList.item(1)==='b' && e.classList[1]==='b' && "},
    {"checkItems(\"\\t\\n\\f\\r a\\t\\n\\f\\r b\\t\\n\\f\\r \", [\"a\", \"b\"]);", "\"\\t\\n\\f\\r a\\t\\n\\f\\r b\\t\\n\\f\\r \"", "e.classList.item(0)==='a' && e.classList[0]==='a' && e.classList.item(1)==='b' && e.classList[1]==='b' && "}
};
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static void call_true(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char path[2048], fixture[65536];
    int n = snprintf(path, sizeof path, "%s/dom/nodes/Element-classlist.html", argv[1]);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb"); assert(f);
    size_t length = fread(fixture, 1, sizeof fixture - 1, f);
    assert(feof(f) && !ferror(f)); fclose(f); fixture[length] = 0;
    const char html[] = "<div id=target></div>";
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const char *original = strstr(fixture, cases[i].original);
        assert(original && !strstr(original + strlen(cases[i].original), cases[i].original));
        int count = i == 0 ? 0 : i == 1 ? 1 : 2;
        char script[2048];
        n = snprintf(script, sizeof script,
            "let e=document.getElementById('target');let value=%s;"
            "function run(){if(value!==null)e.className=value;return check();}"
            "function check(){return %s e.classList.item(-1)===null && e.classList.item(%d)===null && "
            "e.classList.item(4294967295)===null && e.classList.item(4294967294)===null && "
            "e.classList[%d]===undefined && e.classList[4294967294]===undefined;}",
            cases[i].value, cases[i].checks, count, count);
        assert(n > 0 && (size_t)n < sizeof script);
        sb_view *view = sb_view_create(measure, NULL, NULL);
        assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 300));
        sb_script_realm *realm = NULL; sb_script_result result = {0};
        assert(sb_script_dom_create(view, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
        sb_script_result_dispose(&result); call_true(realm, "run");
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call_true(realm, "check");
        assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
    }
    puts("WPT classList subset: 6 inputs, 33 item and 21 indexed assertions per pass");
    return 0;
}
