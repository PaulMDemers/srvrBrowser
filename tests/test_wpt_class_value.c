#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Adapt selected assertions and the original assignment from pinned WPT
 * DOMTokenList-value.html. An existing empty span replaces createElement;
 * String(), class-string assertions and the WPT harness are not executed. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t read_file(const char *root, const char *path, char *out, size_t capacity) {
    char filename[2048]; int n = snprintf(filename, sizeof filename, "%s/%s", root, path);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb"); assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f)); fclose(f); out[length] = 0; return length;
}
static void call_true(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static void value_fixture(const char *root) {
    char html[8192], script[2048];
    size_t length = read_file(root, "dom/lists/DOMTokenList-value.html", html, sizeof html);
    const char *checks[] = {"classList.value), \"\"", "span.classList.value, \"   a  a b \"",
                            "span.classList.value, \" foo bar foo \"", "span.classList.length, 2"};
    for (size_t i = 0; i < sizeof checks / sizeof checks[0]; ++i) assert(strstr(html, checks[i]));
    const char *assignment = "span.classList.value = \" foo bar foo \";";
    assert(strstr(html, assignment));
    const char extra[] = "<span id=empty></span>";
    assert(length + sizeof extra < sizeof html); memcpy(html + length, extra, sizeof extra); length += sizeof extra - 1;
    int n = snprintf(script, sizeof script,
        "let span=document.querySelector('span');let empty=document.getElementById('empty');"
        "function initial(){return empty.classList.value==='' && !empty.hasAttribute('class') && "
        "span.classList.value==='   a  a b ';}"
        "function change(){%s return span.classList.value===' foo bar foo ' && span.classList.length===2;}"
        "function published(){return span.classList.value===' foo bar foo ' && span.classList.length===2;}", assignment);
    assert(n > 0 && (size_t)n < sizeof script);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call_true(realm, "initial"); call_true(realm, "change");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call_true(realm, "published");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
/* Adapter-authored value assignments applied to the existing :has fixture. */
static void rendering(const char *root) {
    char html[8192]; size_t length = read_file(root, "css/selectors/invalidation/has-with-not.html", html, sizeof html);
    const char script[] = "let e=document.getElementById('subject_child');"
                          "function change(){e.classList.value='';return e.classList.value==='';}"
                          "function restore(){e.classList.value='test';return e.classList.value==='test';}";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 300));
    size_t subject = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].id && !strcmp(v->doc.nodes[i].id, "subject")) subject = i;
    assert(subject);
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(v->doc.nodes[subject].style.color == 0x808080);
    call_true(realm, "change"); assert(v->doc.nodes[subject].style.color == 0x808080);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); assert(v->doc.nodes[subject].style.color == 0x008000);
    call_true(realm, "restore"); assert(v->doc.nodes[subject].style.color == 0x008000);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); assert(v->doc.nodes[subject].style.color == 0x808080);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    value_fixture(argv[1]); rendering(argv[1]);
    puts("WPT classList value subset and :has rendering passed"); return 0;
}
