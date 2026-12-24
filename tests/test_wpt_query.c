#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The pinned HTML is parsed as-is; its WPT scripts stay inert. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t fixture(const char *root, const char *name, char *html, size_t capacity) {
    char path[2048];
    int n = snprintf(path, sizeof path, "%s/css/selectors/%s", root, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb"); assert(f);
    size_t length = fread(html, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f)); fclose(f); html[length] = 0;
    return length;
}
static sb_view *load(const char *html, size_t length) {
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 800));
    return view;
}
static void append(char *dst, size_t capacity, size_t *length, const char *format, ...) {
    va_list args; va_start(args, format);
    int n = vsnprintf(dst + *length, capacity - *length, format, args);
    va_end(args);
    assert(n >= 0 && (size_t)n < capacity - *length);
    *length += (size_t)n;
}
static int run(sb_view *view, const char *script, const char *label) {
    sb_script_options options = sb_script_defaults(); options.steps = 5000000;
    sb_script_result result; sb_script_realm *realm = NULL;
    sb_script_status status = sb_script_dom_create(view, script, strlen(script), &options, &realm, &result);
    if (status != SB_SCRIPT_OK) {
        fprintf(stderr, "%s: script setup %s at %zu: %s\n", label, sb_script_status_name(status), result.offset, result.message);
        sb_script_result_dispose(&result); return 1;
    }
    sb_script_result_dispose(&result);
    status = sb_script_realm_call(realm, "probe", 5, &result);
    int failed = status != SB_SCRIPT_OK || result.kind != SB_SCRIPT_BOOLEAN || result.number != 1;
    if (failed) fprintf(stderr, "%s: script result %s at %zu: %s\n", label, sb_script_status_name(status), result.offset, result.message);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    return failed;
}
/* Preserve the upstream list order for querySelectorAll. Also check the
 * first result with querySelector and each candidate with matches. */
static int queries(const char *root, const char *name, int numbered, int total, int expected_count) {
    char html[16384], script[32768];
    size_t length = fixture(root, name, html, sizeof html);
    sb_view *view = load(html, length);
    const char *cursor = html; int cases = 0, errors = 0, entries = 0;
    while ((cursor = strstr(cursor, "test_selector_all('")) != NULL) {
        cursor += strlen("test_selector_all('");
        const char *end = strchr(cursor, '\'');
        assert(end && end > cursor && end - cursor < 1024);
        char selector[1024]; memcpy(selector, cursor, (size_t)(end - cursor)); selector[end - cursor] = 0;
        assert(!strchr(selector, '\\') && !strchr(selector, '\''));
        const char *list = strchr(end, '['), *close = list ? strchr(list, ']') : NULL;
        assert(close && close > list);
        unsigned char expected[81] = {0}; int ordered[80], count = 0;
        const char *q = list + 1;
        while (q < close) {
            if (*q == ' ' || *q == ',') { ++q; continue; }
            int i;
            if (numbered) {
                assert(q + 3 <= close && *q == 'd' && q[1] >= '0' && q[1] <= '9' && q[2] >= '0' && q[2] <= '9');
                i = (q[1] - '0') * 10 + q[2] - '0'; q += 3;
            } else { assert(*q >= 'a' && *q <= 'k'); i = *q++ - 'a' + 1; }
            assert(i > 0 && i <= total && count < 80 && !expected[i]);
            expected[i] = 1;
            ordered[count++] = i;
        }
        cursor = close + 1;
        size_t used = 0;
        append(script, sizeof script, &used,
               "function probe(){let m=document.querySelector('main');let q=m.querySelectorAll('%s');"
               "return q.length===%d && q[%d]===undefined && q.item(%d)===null",
               selector, count, count, count);
        for (int j = 0; j < count; ++j) {
            char id[8];
            if (numbered) snprintf(id, sizeof id, "d%02d", ordered[j]);
            else snprintf(id, sizeof id, "%c", 'a' + ordered[j] - 1);
            append(script, sizeof script, &used,
                   "&&q[%d]===document.getElementById('%s')&&q.item(%d)===q[%d]", j, id, j, j);
        }
        entries += count;
        append(script, sizeof script, &used, "&&m.querySelector('%s')", selector);
        if (count) {
            int first = ordered[0];
            char id[8]; if (numbered) snprintf(id, sizeof id, "d%02d", first); else snprintf(id, sizeof id, "%c", 'a' + first - 1);
            append(script, sizeof script, &used, "===document.getElementById('%s')", id);
        } else append(script, sizeof script, &used, "===null");
        for (int i = 1; i <= total; ++i) {
            char id[8]; if (numbered) snprintf(id, sizeof id, "d%02d", i); else snprintf(id, sizeof id, "%c", 'a' + i - 1);
            append(script, sizeof script, &used, "&&document.getElementById('%s').matches('%s')===%s", id, selector, expected[i] ? "true" : "false");
        }
        append(script, sizeof script, &used, ";}");
        char label[1200]; snprintf(label, sizeof label, "%s: %s", name, selector);
        errors += run(view, script, label); ++cases;
    }
    assert(cases == expected_count);
    printf("%s: %d selectors, %d matches checks, %d first-result checks, %d ordered entries\n",
           name, cases, cases * total, cases, entries);
    sb_view_destroy(view); return errors;
}
static int singles(const char *root) {
    char html[8192]; size_t length = fixture(root, "has-basic.html", html, sizeof html);
    assert(strstr(html, "test_selector('.sibling:has(.descendant)', c)"));
    assert(strstr(html, "test_closest(k, '.ancestor:has(.descendant)', h)"));
    assert(strstr(html, "test_matches(h, ':has(.target ~ .sibling .descendant)', true)"));
    sb_view *view = load(html, length);
    const char script[] =
        "function probe(){let m=document.querySelector('main');"
        "let c=document.getElementById('c');let h=document.getElementById('h');"
        "let k=document.getElementById('k');"
        "return m.querySelector('.sibling:has(.descendant)')===c && "
        "k.closest('.ancestor:has(.descendant)')===h && "
        "h.matches(':has(.target ~ .sibling .descendant)') && "
        "m.querySelector(':scope > #a')===document.getElementById('a') && "
        "m.querySelector(':scope')===null && m.matches(':scope') && m.closest(':scope')===m;}";
    int errors = run(view, script, "has-basic single selectors and element scope");
    sb_view_destroy(view); return errors;
}
static int document_scope(const char *root) {
    char html[8192]; size_t length = fixture(root, "scope-selector.html", html, sizeof html);
    assert(strstr(html, "document.querySelector(':scope'), document.documentElement"));
    sb_view *view = load(html, length);
    const char script[] =
        "function probe(){let root=document.documentElement;return root!==null && "
        "document.querySelector(':scope')===root && document.querySelector('html')===root && "
        "document.querySelector(':root')===root;}";
    int errors = run(view, script, "scope-selector document scope");
    sb_view_destroy(view); return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = singles(argv[1]);
    errors += document_scope(argv[1]);
    errors += queries(argv[1], "has-basic.html", 0, 11, 15);
    errors += queries(argv[1], "has-relative-argument.html", 1, 80, 35);
    if (errors) fprintf(stderr, "%d WPT DOM selector assertions failed\n", errors);
    else puts("WPT DOM selector checks passed");
    return errors ? 1 : 0;
}
