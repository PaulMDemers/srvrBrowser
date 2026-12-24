#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Selected direct toString assertions and classList assignment from pinned
 * WPT fixtures. The harness, createElement, removeAttribute, implicit String
 * conversion and class-string assertions are not executed. */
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
static void string_fixture(const char *root) {
    char html[8192], other[32768], script[2048];
    size_t length = read_file(root, "dom/lists/DOMTokenList-stringifier.html", html, sizeof html);
    (void)read_file(root, "dom/nodes/Element-classlist.html", other, sizeof other);
    assert(strstr(html, "span.classList.toString(), \"   a  a b \""));
    assert(strstr(other, "checkStringifier(null, \"\");"));
    assert(strstr(other, "checkStringifier(\"foo\", \"foo\");"));
    assert(strstr(other, "checkStringifier(\"   a  a b\", \"   a  a b\");"));
    const char *assignment = "e.classList = \"foo\";";
    assert(strstr(other, assignment));
    const char extra[] = "<span id=empty></span>";
    assert(length + sizeof extra < sizeof html); memcpy(html + length, extra, sizeof extra); length += sizeof extra - 1;
    int n = snprintf(script, sizeof script,
        "let span=document.querySelector('span');let e=document.getElementById('empty');let list=e.classList;"
        "function initial(){return e.classList.toString()==='' && !e.hasAttribute('class') && "
        "span.classList.toString()==='   a  a b ';}"
        "function change(){%s return e.classList===list && list.toString()==='foo';}"
        "function published(){return e.classList===list && list.toString()==='foo';}"
        "function whitespace(){e.className='   a  a b';return list.toString()==='   a  a b';}"
        "function whitespacePublished(){return list.toString()==='   a  a b';}", assignment);
    assert(n > 0 && (size_t)n < sizeof script);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 300));
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result); call_true(realm, "initial"); call_true(realm, "change");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call_true(realm, "published");
    call_true(realm, "whitespace");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK); call_true(realm, "whitespacePublished");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK); sb_view_destroy(view);
}
/* Adapter-authored forwarded assignments applied to the existing :has fixture. */
static void rendering(const char *root) {
    char html[8192]; size_t length = read_file(root, "css/selectors/invalidation/has-with-not.html", html, sizeof html);
    const char script[] = "let e=document.getElementById('subject_child');"
                          "function change(){e.classList='';return e.classList.toString()==='';}"
                          "function restore(){e.classList='test';return e.classList.toString()==='test';}";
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
    string_fixture(argv[1]); rendering(argv[1]);
    puts("WPT classList string subset and :has rendering passed"); return 0;
}
