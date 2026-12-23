#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Execute just the original add/remove statements. Supply the named
 * elements explicitly and check the computed colors at host flushes.
 * The WPT harness and separate insertion tests are not executed. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}

static void check_color(const sb_view *v, const char *id, uint32_t color) {
    for (size_t i = 0; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        if (n->tag && !strcmp(n->id, id)) {
            assert(n->style.color == color);
            return;
        }
    }
    assert(!"missing WPT color target");
}

static void colors(const sb_view *v, int shared, uint32_t expected) {
    if (shared) {
        check_color(v, "a", expected);
        check_color(v, "b", expected);
    } else check_color(v, "subject", expected);
}

static void mutation(const char *directory, const char *id, uint32_t changed) {
    int shared = !strcmp(id, "container");
    char path[2048], html[8192], script[1024];
    int n = snprintf(path, sizeof path, "%s/%s.html", directory,
                     shared ? "has-shared-argument-multiple-rules" : "has-with-not");
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    const char *name = shared ? "container" : "element";
    const char *prefix = shared ? "container.classList." : "element.classList.";
    const char *first = strstr(html, prefix);
    assert(first);
    const char *end = strchr(first, ';');
    assert(end);
    const char *second = strstr(end, prefix);
    assert(second);
    const char *last = strchr(second, ';');
    assert(last && !strstr(last, prefix));
    n = snprintf(script, sizeof script,
                 "let %s=document.getElementById('%s');"
                 "function change(){%.*s}function restore(){%.*s}",
                 name, id, (int)(end - first + 1), first, (int)(last - second + 1), second);
    assert(n > 0 && (size_t)n < sizeof script);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    const char *calls[] = {"change", "restore"};
    uint32_t expected[] = {0x808080, changed, 0x808080};
    for (int i = 0; i < 2; ++i) {
        colors(v, shared, expected[i]);
        assert(sb_script_realm_call(realm, calls[i], strlen(calls[i]), &result) == SB_SCRIPT_OK);
        sb_script_result_dispose(&result);
        colors(v, shared, expected[i]);
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        colors(v, shared, expected[i + 1]);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

/* The toggle statements below are adapter-authored; only the HTML/CSS and
 * expected colors come from the WPT :has() fixture. */
static void toggle_render(const char *directory, const char *id, uint32_t changed) {
    char path[2048], html[8192], script[512];
    int n = snprintf(path, sizeof path, "%s/has-with-not.html", directory);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    n = snprintf(script, sizeof script,
                 "let element=document.getElementById('%s');"
                 "function change(){return !element.classList.toggle('test');}"
                 "function restore(){return element.classList.toggle('test');}", id);
    assert(n > 0 && (size_t)n < sizeof script);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, (size_t)n, NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    const char *calls[] = {"change", "restore"};
    uint32_t expected[] = {0x808080, changed, 0x808080};
    for (int i = 0; i < 2; ++i) {
        check_color(v, "subject", expected[i]);
        assert(sb_script_realm_call(realm, calls[i], strlen(calls[i]), &result) == SB_SCRIPT_OK);
        assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
        sb_script_result_dispose(&result);
        check_color(v, "subject", expected[i]);
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        check_color(v, "subject", expected[i + 1]);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    mutation(argv[1], "container", 0x008000);
    mutation(argv[1], "subject_child", 0x008000);
    mutation(argv[1], "subject_descendant", 0xff0000);
    toggle_render(argv[1], "subject_child", 0x008000);
    toggle_render(argv[1], "subject_descendant", 0xff0000);
    puts("WPT classList mutations and toggle rendering passed");
    return 0;
}
