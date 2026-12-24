#include "deferred.h"
#include "core/utf8.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include "entities.h"

/* This parser deliberately implements the small M1 tree-building subset. */
static int space(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}
static unsigned char lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : c;
}
static int namechar(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
           c == '_' || c == ':';
}
static int same(const char *s, size_t n, const char *t) {
    size_t i = 0;
    while (i < n && t[i] && lower((unsigned char)s[i]) == (unsigned char)t[i])
        i++;
    return i == n && !t[i];
}
/* Each invalid byte becomes U+FFFD. Valid sequences remain byte-for-byte. */
static size_t decode(char *out, const unsigned char *s, size_t n) {
    size_t i = 0, k = 0;
    if (n >= 3 && s[0] == 0xef && s[1] == 0xbb && s[2] == 0xbf)
        i = 3;
    while (i < n) {
        unsigned char c = s[i];
        size_t count = 0, j;
        uint32_t cp = 0;
        if (c == '\r') {
            out[k++] = '\n';
            i++;
            if (i < n && s[i] == '\n')
                i++;
            continue;
        }
        if (c && c < 0x80) {
            out[k++] = (char)c;
            i++;
            continue;
        }
        if (c >= 0xc2 && c <= 0xdf) {
            count = 2;
            cp = c & 31;
        } else if (c >= 0xe0 && c <= 0xef) {
            count = 3;
            cp = c & 15;
        } else if (c >= 0xf0 && c <= 0xf4) {
            count = 4;
            cp = c & 7;
        }
        if (count && count <= n - i) {
            for (j = 1; j < count && (s[i + j] & 0xc0) == 0x80; j++)
                cp = (cp << 6) | (s[i + j] & 63);
            if (j == count && !(count == 3 && cp < 0x800) && !(count == 4 && cp < 0x10000) &&
                cp <= 0x10ffff && !(cp >= 0xd800 && cp <= 0xdfff)) {
                for (j = 0; j < count; j++)
                    out[k++] = (char)s[i++];
                continue;
            }
        }
        k += sb_encode_utf8(out + k, 0xfffd);
        i++;
    }
    out[k] = 0;
    return k;
}
/* A candidate name is at most 31 ASCII characters; exact lookups are
 * bounded binary searches over the case-sensitive, sorted entity table. */
static size_t entity_index(const char *name, size_t length) {
    size_t lo = 0, hi = sizeof sb_entities / sizeof sb_entities[0];
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const char *entry = sb_entities[mid].name;
        size_t entry_length = strlen(entry);
        size_t common = length < entry_length ? length : entry_length;
        int order = memcmp(name, entry, common);
        if (!order) order = length < entry_length ? -1 : length > entry_length ? 1 : 0;
        if (order < 0) hi = mid;
        else if (order > 0) lo = mid + 1;
        else return mid;
    }
    return sizeof sb_entities / sizeof sb_entities[0];
}
static bool ascii_alnum(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}
/* Return consumed bytes, or zero when there are no numeric digits. */
static size_t numeric_reference(const char *s, size_t n, uint32_t *result) {
    static const uint16_t c1[32] = {
        0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
        0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008d, 0x017d, 0x008f,
        0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
        0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178
    };
    if (n < 2 || s[0] != '&' || s[1] != '#') return 0;
    size_t p = 2;
    unsigned base = 10;
    if (p < n && (s[p] == 'x' || s[p] == 'X')) { base = 16; ++p; }
    size_t start = p;
    uint32_t cp = 0;
    bool overflow = false;
    while (p < n) {
        unsigned char c = (unsigned char)s[p];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (base == 16 && lower(c) >= 'a' && lower(c) <= 'f')
            digit = lower(c) - 'a' + 10;
        else break;
        if (digit >= base) break;
        if (cp > (0x10ffffu - digit) / base) overflow = true;
        else if (!overflow) cp = cp * base + digit;
        ++p;
    }
    if (p == start) return 0;
    if (p < n && s[p] == ';') ++p;
    if (overflow || !cp || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    else if (cp >= 0x80 && cp <= 0x9f) cp = c1[cp - 0x80];
    *result = cp;
    return p;
}
/* The first character token after pre and textarea is ignored if it is LF. */
static size_t initial_line_feed(const char *s, size_t n) {
    uint32_t cp;
    size_t consumed;
    if (!n) return 0;
    if (*s == '\n') return 1;
    if (*s != '&') return 0;
    consumed = numeric_reference(s, n, &cp);
    if (consumed) return cp == '\n' ? consumed : 0;
    return n >= 9 && !memcmp(s, "&NewLine;", 9) ? 9 : 0;
}
static size_t references(char *out, const char *s, size_t n, bool attribute) {
    size_t i = 0, k = 0;
    const size_t no_entity = sizeof sb_entities / sizeof sb_entities[0];
    while (i < n) {
        if (s[i] == '&' && i + 1 < n && s[i + 1] != '#') {
            size_t candidate = no_entity, consumed = 0;
            size_t start = i + 1, p = start;
            /* One extra character detects a name longer than the table limit. */
            while (p < n && p - start < 32 && ascii_alnum((unsigned char)s[p])) ++p;
            size_t length = p - start;
            if (length <= 31 && p < n && s[p] == ';') {
                candidate = entity_index(s + start, length);
                if (candidate != no_entity) consumed = length + 2;
            }
            if (candidate == no_entity) {
                size_t legacy_length = length < 6 ? length : 6;
                while (legacy_length) {
                    size_t next = start + legacy_length;
                    size_t index = entity_index(s + start, legacy_length);
                    if (index != no_entity && sb_entities[index].legacy &&
                        !(attribute && next < n &&
                          (ascii_alnum((unsigned char)s[next]) || s[next] == '='))) {
                        candidate = index;
                        consumed = legacy_length + 1;
                        break;
                    }
                    --legacy_length;
                }
            }
            if (candidate != no_entity) {
                k += sb_encode_utf8(out + k, sb_entities[candidate].first);
                if (sb_entities[candidate].second)
                    k += sb_encode_utf8(out + k, sb_entities[candidate].second);
                i += consumed;
                continue;
            }
        } else if (s[i] == '&' && i + 1 < n && s[i + 1] == '#') {
            uint32_t cp;
            size_t consumed = numeric_reference(s + i, n - i, &cp);
            if (consumed) {
                k += sb_encode_utf8(out + k, cp);
                i += consumed;
                continue;
            }
        }
        out[k++] = s[i++];
    }
    out[k] = 0;
    return k;
}
/* Return zero for an invalid hint and INT_MIN for an explicit zero. */
static int image_hint(const char *s, size_t n) {
    size_t i = 0;
    int value = 0, digits = 0;
    while (i < n && space((unsigned char)s[i]))
        ++i;
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        int digit = s[i++] - '0';
        digits = 1;
        if (value > (32767 - digit) / 10)
            return 0;
        value = value * 10 + digit;
    }
    while (i < n && space((unsigned char)s[i]))
        ++i;
    if (!digits || i != n)
        return 0;
    return value ? value : INT_MIN;
}
/* Parse the HTML decimal prefix. Lengths saturate at INT_MAX; ordered-list
 * numbers reject values outside the signed 32-bit range. */
static bool html_integer(const char *s, size_t n, int *out, bool length) {
    size_t i = 0;
    bool negative = false;
    uint64_t value = 0;
    while (i < n && space((unsigned char)s[i])) ++i;
    if (i < n && (s[i] == '+' || s[i] == '-')) negative = s[i++] == '-';
    if (i == n || s[i] < '0' || s[i] > '9') return false;
    uint64_t limit = length ? (uint64_t)INT_MAX : (uint64_t)INT32_MAX + (negative ? 1u : 0u);
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        uint64_t digit = (uint64_t)(s[i++] - '0');
        if (length && negative && digit) return false;
        if (value > (limit - digit) / 10) {
            if (!length) return false;
            value = limit;
        } else {
            value = value * 10 + digit;
        }
    }
    int64_t signed_value = negative ? -(int64_t)value : (int64_t)value;
    *out = (int)signed_value;
    return true;
}
static int init_field(sb_document *doc, sb_node *node) {
    const char *value = node->value ? node->value : "";
    size_t length = 0;
    for (const char *p = value; *p; ++p) {
        if (*p == '\r' || *p == '\n')
            continue;
        if (length >= SB_FIELD_CAPACITY - 1)
            return sb_fail(doc->arena.view, "text field value limit exceeded");
        ++length;
    }
    node->field = sb_alloc(&doc->arena, sizeof(*node->field));
    if (!node->field)
        return -1;
    length = 0;
    for (const char *p = value; *p; ++p)
        if (*p != '\r' && *p != '\n')
            node->field->data[length++] = *p;
    node->field->data[length] = 0;
    node->field->anchor = node->field->focus = length;
    return 0;
}
static int text_node(sb_document *doc, size_t parent, const char *s, size_t n, char *scratch,
                     int refs) {
    sb_node *node;
    size_t len;
    if (!n)
        return 0;
    len = refs ? references(scratch, s, n, false) : n;
    node = sb_add_node(doc, parent, NULL);
    if (!node)
        return -1;
    node->text = sb_copy(&doc->arena, refs ? scratch : s, len);
    return node->text ? 0 : -1;
}
/* The subset uses the HTML in-body recovery rules for these block starts. */
static int heading(const char *s, size_t n) {
    return n == 2 && lower((unsigned char)s[0]) == 'h' && s[1] >= '1' && s[1] <= '6';
}
static int block(const char *s, size_t n) {
    static const char *const tags[] = {
        "address", "article", "aside",  "blockquote", "center",     "details", "dialog",
        "dir",     "div",     "dl",     "fieldset",   "figcaption", "figure",  "footer",
        "header",  "hgroup",  "hr",     "main",       "menu",       "nav",     "ol",
        "p",       "pre",     "plaintext", "search", "section", "summary", "ul", "form"};
    size_t i;
    if (heading(s, n))
        return 1;
    for (i = 0; i < sizeof(tags) / sizeof(tags[0]); i++)
        if (same(s, n, tags[i]))
            return 1;
    return 0;
}
/* List-item recovery stops at a special element, except address/div/p.
 * Unknown elements do not stop the search and remain in the tree. */
static int item_boundary(const char *tag) {
    static const char *const special[] = {
        "applet", "button", "caption", "dd", "dt",    "form", "li",    "marquee", "object",
        "select", "table",  "tbody",   "td", "tfoot", "th",   "thead", "tr"};
    size_t i;
    if (block(tag, strlen(tag)) && strcmp(tag, "address") && strcmp(tag, "div") && strcmp(tag, "p"))
        return 1;
    for (i = 0; i < sizeof(special) / sizeof(special[0]); i++)
        if (!strcmp(tag, special[i]))
            return 1;
    return 0;
}
static void close_item(sb_document *doc, const size_t *stack, size_t *depth, int list_item) {
    size_t j;
    for (j = *depth; j > 1; j--) {
        const char *tag = doc->nodes[stack[j]].tag;
        if ((list_item && !strcmp(tag, "li")) ||
            (!list_item && (!strcmp(tag, "dt") || !strcmp(tag, "dd")))) {
            *depth = j - 1;
            return;
        }
        if (item_boundary(tag))
            return;
    }
}
/* A button start closes an open button only within ordinary HTML scope.
 * Foreign namespaces and active formatting reconstruction are not modeled. */
static void close_button(sb_document *doc, const size_t *stack, size_t *depth) {
    static const char *const boundary[] = {
        "applet", "caption", "table", "td", "th", "marquee", "object", "select", "template"
    };
    for (size_t j = *depth; j > 1; --j) {
        const char *tag = doc->nodes[stack[j]].tag;
        if (!strcmp(tag, "button")) { *depth = j - 1; return; }
        for (size_t i = 0; i < sizeof boundary / sizeof boundary[0]; ++i)
            if (!strcmp(tag, boundary[i])) return;
    }
}
static int void_tag(const char *s, size_t n) {
    static const char *const tags[] = {"area",  "base", "br",   "col",   "embed",  "hr",    "img",
                                       "input", "link", "meta", "param", "source", "track", "wbr"};
    size_t i;
    for (i = 0; i < sizeof(tags) / sizeof(tags[0]); i++)
        if (same(s, n, tags[i]))
            return 1;
    return 0;
}
static int raw_end(const char *s, size_t n, size_t i, const char *tag) {
    size_t j = i + 2, start = j;
    if (i + 2 > n || s[i] != '<' || s[i + 1] != '/')
        return 0;
    while (j < n && namechar((unsigned char)s[j]))
        j++;
    return same(s + start, j - start, tag) &&
           (j == n || space((unsigned char)s[j]) || s[j] == '>' || s[j] == '/');
}

typedef struct {
    size_t start, end, value, value_end;
    bool has_value, malformed;
} attribute;

/* The tree parser is forgiving; the deferred-script policy checks malformed
 * attributes explicitly while sharing the same quoted-value boundaries. */
static int next_attribute(const char *input, size_t n, size_t *cursor,
                          attribute *attr, int *self, int *closed, int *bad) {
    size_t j = *cursor;
    for (;;) {
        while (j < n && space((unsigned char)input[j])) ++j;
        if (j >= n) { *cursor = j; return 0; }
        if (input[j] == '>') { *cursor = j + 1; *closed = 1; return 0; }
        if (input[j] == '/' && j + 1 < n && input[j + 1] == '>') {
            *cursor = j + 2; *closed = *self = 1; return 0;
        }
        *attr = (attribute){.start = j};
        while (j < n && !space((unsigned char)input[j]) && input[j] != '=' &&
               input[j] != '>' && input[j] != '/') {
            if (input[j] == '\'' || input[j] == '"' || input[j] == '<' || input[j] == '`')
                attr->malformed = true;
            ++j;
        }
        attr->end = j;
        if (attr->start != attr->end) break;
        *bad = 1;
        ++j;
    }
    while (j < n && space((unsigned char)input[j])) ++j;
    attr->value = attr->value_end = j;
    if (j < n && input[j] == '=') {
        attr->has_value = true;
        ++j;
        while (j < n && space((unsigned char)input[j])) ++j;
        char quote = 0;
        if (j < n && (input[j] == '\'' || input[j] == '"')) quote = input[j++];
        attr->value = j;
        if (quote) {
            while (j < n && input[j] != quote) ++j;
            attr->value_end = j;
            if (j < n) {
                ++j;
                if (j < n && !space((unsigned char)input[j]) && input[j] != '>' && input[j] != '/')
                    attr->malformed = true;
            }
            else attr->malformed = true;
        } else {
            while (j < n && !space((unsigned char)input[j]) && input[j] != '>') {
                if (input[j] == '\'' || input[j] == '"' || input[j] == '<' ||
                    input[j] == '=' || input[j] == '`') attr->malformed = true;
                ++j;
            }
            attr->value_end = j;
            if (attr->value == attr->value_end) attr->malformed = true;
        }
    }
    *cursor = j;
    return 1;
}

static int unsupported_raw(const char *name, size_t length) {
    static const char *const tags[] = {"template", "textarea", "xmp", "iframe", "noembed",
                                       "noframes", "noscript", "plaintext", "base", "svg", "math"};
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); ++i)
        if (same(name, length, tags[i])) return 1;
    return 0;
}

static void reject_deferred(sb_deferred *script, const char *reason) {
    if (script && !script->error) script->error = reason;
}

static int simple_doctype(const char *input, size_t begin, size_t end) {
    size_t i = begin;
    while (i < end && namechar((unsigned char)input[i])) ++i;
    if (!same(input + begin, i - begin, "doctype") || i == end ||
        !space((unsigned char)input[i])) return 0;
    while (i < end && space((unsigned char)input[i])) ++i;
    size_t name = i;
    while (i < end && namechar((unsigned char)input[i])) ++i;
    if (!same(input + name, i - name, "html")) return 0;
    while (i < end && space((unsigned char)input[i])) ++i;
    return i == end;
}

static int simple_end_tag(const char *input, size_t n, size_t at) {
    size_t i = at + 2;
    while (i < n && namechar((unsigned char)input[i])) ++i;
    while (i < n && space((unsigned char)input[i])) ++i;
    return i < n && input[i] == '>';
}

static size_t deferred_script(const char *input, size_t n, size_t start, char *scratch,
                              sb_deferred *script, char *destination) {
    size_t j = start;
    int self = 0, closed = 0, bad = 0, saw_src = 0, saw_defer = 0, saw_title = 0;
    attribute attr;
    while (next_attribute(input, n, &j, &attr, &self, &closed, &bad)) {
        if (!script) continue;
        size_t len = references(scratch, input + attr.value, attr.value_end - attr.value, true);
        if (attr.malformed) reject_deferred(script, "malformed script attribute");
        if (same(input + attr.start, attr.end - attr.start, "src")) {
            if (saw_src || !attr.has_value || !len || len >= sizeof(script->src[0]))
                reject_deferred(script, "invalid script src");
            else {
                if (scratch[0] == ' ' || scratch[len - 1] == ' ')
                    reject_deferred(script, "invalid script src");
                for (size_t k = 0; k < len; ++k)
                    if ((unsigned char)scratch[k] < 32 || (unsigned char)scratch[k] == 127)
                        reject_deferred(script, "invalid script src");
                if (destination) memcpy(destination, scratch, len + 1);
            }
            saw_src = 1;
        } else if (same(input + attr.start, attr.end - attr.start, "defer")) {
            if (saw_defer || (len && !same(scratch, len, "defer")))
                reject_deferred(script, "invalid defer attribute");
            saw_defer = 1;
        } else if (same(input + attr.start, attr.end - attr.start, "title")) {
            if (saw_title) reject_deferred(script, "duplicate script attribute");
            saw_title = 1;
        } else reject_deferred(script, "unsupported script attribute");
    }
    if (!closed || self || bad) reject_deferred(script, "malformed script tag");
    if (!saw_src || !saw_defer) reject_deferred(script, "expected deferred script src");
    size_t body = j;
    while (j < n && !raw_end(input, n, j, "script")) ++j;
    if (script)
        for (size_t k = body; k < j; ++k)
            if (!space((unsigned char)input[k])) { reject_deferred(script, "inline script unsupported"); break; }
    if (j == n) { reject_deferred(script, "unterminated script"); return j; }
    j += 2;
    while (j < n && namechar((unsigned char)input[j])) ++j;
    while (j < n && space((unsigned char)input[j])) ++j;
    if (j == n || input[j] != '>') {
        reject_deferred(script, "malformed script end tag");
        while (j < n && input[j] != '>') ++j;
    }
    return j < n ? j + 1 : n;
}
static int parse_document(sb_document *doc, const unsigned char *bytes, size_t length,
                          sb_arena *temporary, sb_deferred *script) {
    sb_view *view = doc->arena.view;
    char *input, *scratch;
    size_t n, i = 0, depth = 1, stack_cap, *stack;
    size_t head, body;
    /* These synthetic wrappers may receive attributes from multiple tags. */
    sb_attr *wrapper_last[3] = {0};
    unsigned wrapper_seen[3] = {0};
    int in_body = 0;
    sb_node *node;
    if (length > view->limits.input_bytes)
        return sb_fail(view, "HTML input limit exceeded");
    if (length > (SIZE_MAX - 1) / 3)
        return sb_fail(view, "HTML input too large");
    input = sb_alloc(temporary, length * 3 + 1);
    if (!input)
        return -1;
    n = decode(input, bytes, length);
    /* The generated table verifies only &nLt; and &nGt; expand input by one
     * byte each, so counting every &n safely bounds the extra space. */
    size_t extra = 0;
    for (size_t j = 0; j + 1 < n; ++j)
        if (input[j] == '&' && input[j + 1] == 'n') ++extra;
    if (extra > SIZE_MAX - n - 1) return sb_fail(view, "HTML reference buffer too large");
    scratch = sb_alloc(temporary, n + extra + 1);
    if (!scratch)
        return -1;
    stack_cap = view->limits.depth;
    if (stack_cap > n + 3)
        stack_cap = n + 3;
    if (stack_cap < 2 || stack_cap > SIZE_MAX / sizeof(*stack))
        return sb_fail(view, "HTML depth limit exceeded");
    stack = sb_alloc(temporary, stack_cap * sizeof(*stack));
    if (!stack)
        return -1;
    if (!sb_add_node(doc, 0, "html"))
        return -1;
    head = doc->count;
    if (!sb_add_node(doc, 0, "head"))
        return -1;
    body = doc->count;
    if (!sb_add_node(doc, 0, "body"))
        return -1;
    stack[0] = 0;
    stack[1] = head;
    doc->title = "";
    while (i < n) {
        size_t start, end, j;
        int closing = 0, self = 0;
        if (input[i] != '<') {
            start = i;
            while (i < n && input[i] != '<')
                i++;
            if (!in_body && depth == 1) {
                int only_space = 1;
                for (j = start; j < i; j++)
                    if (!space((unsigned char)input[j]))
                        only_space = 0;
                if (only_space)
                    continue;
                in_body = 1;
                stack[1] = body;
            }
            if (text_node(doc, stack[depth], input + start, i - start, scratch, 1))
                return -1;
            continue;
        }
        if (i + 4 <= n && !memcmp(input + i, "<!--", 4)) {
            i += 4;
            while (i + 3 <= n && memcmp(input + i, "-->", 3))
                i++;
            if (i + 3 <= n)
                i += 3;
            else {
                reject_deferred(script, "unterminated comment");
                i = n;
            }
            continue;
        }
        if (i + 2 <= n && (input[i + 1] == '!' || input[i + 1] == '?')) {
            size_t begin = i;
            i += 2;
            while (i < n && input[i] != '>')
                i++;
            if (script && (input[begin + 1] != '!' || i == n ||
                           !simple_doctype(input, begin + 2, i)))
                reject_deferred(script, "unsupported declaration");
            if (i < n)
                i++;
            continue;
        }
        j = i + 1;
        if (j < n && input[j] == '/') {
            closing = 1;
            j++;
        }
        start = j;
        if (j < n && ((input[j] >= 'a' && input[j] <= 'z') || (input[j] >= 'A' && input[j] <= 'Z')))
            while (j < n && namechar((unsigned char)input[j]))
                j++;
        if (start == j) {
            if (!in_body && depth == 1) {
                in_body = 1;
                stack[1] = body;
            }
            if (text_node(doc, stack[depth], "<", 1, scratch, 0))
                return -1;
            i++;
            continue;
        }
        end = j;
        if (script && unsupported_raw(input + start, end - start))
            reject_deferred(script, "unsupported HTML context");
        if (script && closing && same(input + start, end - start, "script"))
            reject_deferred(script, "unexpected script end tag");
        if (closing) {
            if (script && !simple_end_tag(input, n, i))
                reject_deferred(script, "malformed end tag");
            while (j < n && input[j] != '>')
                j++;
            i = j < n ? j + 1 : n;
            if (same(input + start, end - start, "head")) {
                in_body = 1;
                depth = 1;
                stack[1] = body;
                continue;
            }
            if (same(input + start, end - start, "body") ||
                same(input + start, end - start, "html")) {
                depth = 1;
                stack[1] = body;
                in_body = 1;
                continue;
            }
            for (j = depth; j > 1; j--)
                if (same(input + start, end - start, doc->nodes[stack[j]].tag) ||
                    (heading(input + start, end - start) &&
                     heading(doc->nodes[stack[j]].tag, strlen(doc->nodes[stack[j]].tag)))) {
                    depth = j - 1;
                    break;
                }
            continue;
        }
        if (same(input + start, end - start, "html") || same(input + start, end - start, "head") ||
            same(input + start, end - start, "body")) {
            size_t target = same(input + start, end - start, "html")   ? 0
                            : same(input + start, end - start, "head") ? head
                                                                       : body;
            if (target == body) {
                in_body = 1;
                depth = 1;
                stack[1] = body;
            } else if (target == head && !in_body) {
                depth = 1;
                stack[1] = head;
            }
            /* Parse wrapper attributes using the common path below. */
            node = &doc->nodes[target];
        } else {
            if (!in_body && depth == 1 && !same(input + start, end - start, "title") &&
                !same(input + start, end - start, "style") &&
                !same(input + start, end - start, "script") &&
                !same(input + start, end - start, "meta") &&
                !same(input + start, end - start, "link") &&
                !same(input + start, end - start, "base")) {
                in_body = 1;
                stack[1] = body;
            }
            if (same(input + start, end - start, "option")) {
                /* An option start closes the open option in the nearest select. */
                for (j = depth; j > 1; --j) {
                    const char *tag = doc->nodes[stack[j]].tag;
                    if (!strcmp(tag, "option")) {
                        depth = j - 1;
                        break;
                    }
                    if (!strcmp(tag, "select"))
                        break;
                }
            }
            if (same(input + start, end - start, "button"))
                close_button(doc, stack, &depth);
            if (same(input + start, end - start, "a")) {
                for (j = depth; j > 1; j--) {
                    if (doc->nodes[stack[j]].tag && !strcmp(doc->nodes[stack[j]].tag, "a")) {
                        depth = j - 1;
                        break;
                    }
                }
            }
            if (same(input + start, end - start, "li"))
                close_item(doc, stack, &depth, 1);
            else if (same(input + start, end - start, "dt") ||
                     same(input + start, end - start, "dd"))
                close_item(doc, stack, &depth, 0);
            if (block(input + start, end - start) || same(input + start, end - start, "li") ||
                same(input + start, end - start, "dt") || same(input + start, end - start, "dd")) {
                for (j = depth; j > 1; j--)
                    if (doc->nodes[stack[j]].tag && !strcmp(doc->nodes[stack[j]].tag, "p")) {
                        depth = j - 1;
                        break;
                    }
            }
            if (heading(input + start, end - start) && depth > 1 &&
                heading(doc->nodes[stack[depth]].tag, strlen(doc->nodes[stack[depth]].tag)))
                depth--;
            if (same(input + start, end - start, "script")) {
                char *destination = NULL;
                if (script) {
                    if (script->count == SB_DEFERRED_LIMIT)
                        script->error = "deferred script limit exceeded";
                    else
                        destination = script->src[script->count++];
                }
                i = deferred_script(input, n, end, scratch, script, destination);
                continue;
            }
            for (j = start; j < end; j++)
                input[j] = (char)lower((unsigned char)input[j]);
            {
                char *tag = sb_copy(&doc->arena, input + start, end - start);
                if (!tag)
                    return -1;
                node = sb_add_node(doc, stack[depth], tag);
                if (!node)
                    return -1;
            }
        }
        {
            size_t index = (size_t)(node - doc->nodes);
            int wrapper = index == 0 ? 0 : index == head ? 1 : index == body ? 2 : -1;
            sb_attr *last = wrapper >= 0 ? wrapper_last[wrapper] : NULL;
            unsigned seen = wrapper >= 0 ? wrapper_seen[wrapper] : 0;
            int saw_width = 0, saw_height = 0;
            int saw_id = !!(seen & 1), saw_class = !!(seen & 2), saw_style = !!(seen & 4);
            int saw_align = 0, saw_list_number = 0, saw_min_length = 0, saw_max_length = 0;
            int min_length = -1, max_length = -1;
            j = end;
            int closed = 0, bad = 0;
            attribute attr;
            while (next_attribute(input, n, &j, &attr, &self, &closed, &bad)) {
                size_t a = attr.start, ae = attr.end, v = attr.value, ve = attr.value_end, l;
                if (script && attr.malformed) reject_deferred(script, "malformed start tag");
                const char **slot = NULL;
                int first_value = 0;
                node = &doc->nodes[index];
                sb_attr *saved = sb_alloc(&doc->arena, sizeof(*saved));
                char *attr_name = sb_copy(&doc->arena, input + a, ae - a);
                l = references(scratch, input + v, ve - v, true);
                char *attr_value = sb_copy(&doc->arena, scratch, l);
                if (!saved || !attr_name || !attr_value) return -1;
                for (size_t k = 0; k < ae - a; ++k)
                    attr_name[k] = (char)lower((unsigned char)attr_name[k]);
                saved->name = attr_name;
                saved->value = attr_value;
                if (last) last->next = saved;
                else node->attributes = saved;
                last = saved;
                if (wrapper >= 0) wrapper_last[wrapper] = saved;
                if (same(input + a, ae - a, "hidden")) {
                    /* Until-found is not implemented; hide it as a fallback. */
                    node->hidden = true;
                } else if (same(input + a, ae - a, "id")) {
                    if (!saw_id) {
                        slot = &node->id;
                        first_value = 1;
                    }
                    saw_id = 1;
                } else if (same(input + a, ae - a, "class")) {
                    if (!saw_class) {
                        slot = &node->classes;
                        first_value = 1;
                    }
                    saw_class = 1;
                } else if (same(input + a, ae - a, "style")) {
                    if (!saw_style) {
                        slot = &node->inline_css;
                        first_value = 1;
                    }
                    saw_style = 1;
                } else if (same(input + a, ae - a, "aria-label")) {
                    slot = &node->aria_label;
                } else if (node->tag && (!strcmp(node->tag, "a") || !strcmp(node->tag, "link")) &&
                           same(input + a, ae - a, "href")) {
                    slot = &node->href;
                } else if (node->tag &&
                           (!strcmp(node->tag, "a") || !strcmp(node->tag, "input") ||
                            !strcmp(node->tag, "select") || !strcmp(node->tag, "button")) &&
                           same(input + a, ae - a, "name")) {
                    slot = &node->name;
                } else if (node->tag && !strcmp(node->tag, "link") &&
                           same(input + a, ae - a, "rel")) {
                    slot = &node->rel;
                } else if (node->tag && !strcmp(node->tag, "img") &&
                           same(input + a, ae - a, "src")) {
                    slot = &node->src;
                } else if (node->tag && !strcmp(node->tag, "img") &&
                           same(input + a, ae - a, "alt")) {
                    slot = &node->alt;
                }
                if (node->tag && (!strcmp(node->tag, "input") || !strcmp(node->tag, "button"))) {
                    if (same(input + a, ae - a, "type")) {
                        slot = &node->type;
                    } else if (same(input + a, ae - a, "value")) {
                        slot = &node->value;
                    } else if (!strcmp(node->tag, "input") && same(input + a, ae - a, "checked"))
                        node->checked = true;
                    else if (same(input + a, ae - a, "disabled"))
                        node->disabled = true;
                    else if (!strcmp(node->tag, "input") && same(input + a, ae - a, "required"))
                        node->required = true;
                    else if (!strcmp(node->tag, "input") && same(input + a, ae - a, "readonly"))
                        node->readonly = true;
                    else if (same(input + a, ae - a, "formnovalidate"))
                        node->novalidate = true;
                } else if (node->tag && !strcmp(node->tag, "select")) {
                    if (same(input + a, ae - a, "size"))
                        slot = &node->select_size;
                    else if (same(input + a, ae - a, "multiple"))
                        node->multiple = true;
                    else if (same(input + a, ae - a, "disabled"))
                        node->disabled = true;
                    else if (same(input + a, ae - a, "required"))
                        node->required = true;
                } else if (node->tag && !strcmp(node->tag, "option")) {
                    if (same(input + a, ae - a, "value"))
                        slot = &node->value;
                    else if (same(input + a, ae - a, "label"))
                        slot = &node->option_label;
                    else if (same(input + a, ae - a, "selected"))
                        node->selected = true;
                    else if (same(input + a, ae - a, "disabled"))
                        node->disabled = true;
                } else if (node->tag && !strcmp(node->tag, "form")) {
                    if (same(input + a, ae - a, "action"))
                        slot = &node->action;
                    else if (same(input + a, ae - a, "method"))
                        slot = &node->method;
                    else if (same(input + a, ae - a, "enctype"))
                        slot = &node->enctype;
                    else if (same(input + a, ae - a, "target"))
                        node->form_override = true;
                    else if (same(input + a, ae - a, "novalidate"))
                        node->novalidate = true;
                } else if (node->tag && !strcmp(node->tag, "label") &&
                           same(input + a, ae - a, "for")) {
                    slot = &node->label_for;
                }
                if (node->tag && (!strcmp(node->tag, "input") || !strcmp(node->tag, "button") ||
                                  !strcmp(node->tag, "select"))) {
                    if (same(input + a, ae - a, "form") ||
                        ((!strcmp(node->tag, "input") || !strcmp(node->tag, "button")) &&
                         (same(input + a, ae - a, "formaction") ||
                          same(input + a, ae - a, "formmethod") ||
                          same(input + a, ae - a, "formenctype") ||
                          same(input + a, ae - a, "formtarget"))))
                        node->form_override = true;
                }
                if (node->tag && !strcmp(node->tag, "ol") &&
                    same(input + a, ae - a, "reversed"))
                    node->list_reversed = true;
                if (node->tag && !saw_align && same(input + a, ae - a, "align") &&
                    (!strcmp(node->tag, "div") || !strcmp(node->tag, "p") ||
                     heading(node->tag, strlen(node->tag)))) {
                    saw_align = 1;
                    if (same(attr_value, l, "left")) node->hint_align = SB_ALIGN_LEFT + 1;
                    else if (same(attr_value, l, "right")) node->hint_align = SB_ALIGN_RIGHT + 1;
                    else if (same(attr_value, l, "center") ||
                             (!strcmp(node->tag, "div") && same(attr_value, l, "middle")))
                        node->hint_align = SB_ALIGN_CENTER + 1;
                }
                if (node->tag && !saw_list_number &&
                    ((!strcmp(node->tag, "ol") && same(input + a, ae - a, "start")) ||
                     (!strcmp(node->tag, "li") && same(input + a, ae - a, "value")))) {
                    saw_list_number = 1;
                    node->has_list_number = html_integer(attr_value, l, &node->list_number, false);
                }
                if (node->tag && !strcmp(node->tag, "input")) {
                    if (!saw_min_length && same(input + a, ae - a, "minlength")) {
                        saw_min_length = 1;
                        (void)html_integer(attr_value, l, &min_length, true);
                    } else if (!saw_max_length && same(input + a, ae - a, "maxlength")) {
                        saw_max_length = 1;
                        (void)html_integer(attr_value, l, &max_length, true);
                    }
                }
                if (node->tag && !strcmp(node->tag, "img")) {
                    if (same(input + a, ae - a, "width") && !saw_width) {
                        saw_width = 1;
                        node->hint_width = image_hint(attr_value, l);
                    } else if (same(input + a, ae - a, "height") && !saw_height) {
                        saw_height = 1;
                        node->hint_height = image_hint(attr_value, l);
                    }
                }
                if (slot && (first_value || !*slot))
                    *slot = attr_value;
            }
            if (wrapper >= 0)
                wrapper_seen[wrapper] = (saw_id ? 1u : 0u) | (saw_class ? 2u : 0u) |
                                        (saw_style ? 4u : 0u);
            if (script && (!closed || bad)) reject_deferred(script, "malformed start tag");
            i = j;
            node = &doc->nodes[index];
            if (node->tag && !strcmp(node->tag, "input")) {
                node->checkbox = node->type && same(node->type, strlen(node->type), "checkbox");
                if (node->type && same(node->type, strlen(node->type), "submit"))
                    node->button = node->value ? node->value : "Submit";
                if ((!node->type || !*node->type || same(node->type, strlen(node->type), "text")) &&
                    init_field(doc, node))
                    return -1;
                if (node->field) {
                    node->field->min_length = min_length;
                    node->field->max_length = max_length;
                }
            }
            if (index == 0 || index == head || index == body)
                continue;
            if (same(input + start, end - start, "plaintext")) {
                /* PLAINTEXT never recognizes end tags or character references.
                 * Check the same depth bound as other non-void elements even
                 * though the remainder can be appended without a stack push. */
                if (depth + 1 >= stack_cap)
                    return sb_fail(view, "HTML depth limit exceeded");
                if (text_node(doc, index, input + i, n - i, scratch, 0)) return -1;
                i = n;
                continue;
            }
            if (same(input + start, end - start, "textarea")) {
                /* RCDATA resolves references but treats markup as text. A
                 * candidate end tag needs a delimiter even at EOF. */
                i += initial_line_feed(input + i, n - i);
                size_t raw = i;
                while (i < n && !(n - i > 10 && raw_end(input, n, i, "textarea"))) ++i;
                if (text_node(doc, index, input + raw, i - raw, scratch, 1)) return -1;
                if (i < n) {
                    int end_self = 0, end_closed = 0, end_bad = 0;
                    attribute end_attr;
                    i += 10; /* </textarea */
                    while (next_attribute(input, n, &i, &end_attr, &end_self, &end_closed, &end_bad)) {}
                }
                continue;
            }
            if (same(input + start, end - start, "style") ||
                same(input + start, end - start, "title")) {
                int is_title = same(input + start, end - start, "title");
                const char *tag = is_title ? "title" : "style";
                size_t raw = i;
                while (i < n && !raw_end(input, n, i, tag))
                    i++;
                if (text_node(doc, index, input + raw, i - raw, scratch, is_title))
                    return -1;
                if (is_title && !*doc->title) {
                    size_t l = references(scratch, input + raw, i - raw, false);
                    doc->title = sb_copy(&doc->arena, scratch, l);
                    if (!doc->title)
                        return -1;
                }
                if (script && (i == n || !simple_end_tag(input, n, i)))
                    reject_deferred(script, "malformed raw-text end tag");
                if (i < n) {
                    while (i < n && input[i] != '>')
                        i++;
                    if (i < n)
                        i++;
                }
                continue;
            }
            if (same(input + start, end - start, "pre"))
                i += initial_line_feed(input + i, n - i);
            /* HTML ignores the self-closing flag on non-void start tags.
             * Keep the subset's existing handling for unsupported contexts,
             * including foreign content, whose tree rules are not modeled. */
            if (!void_tag(input + start, end - start) &&
                (!self || !unsupported_raw(input + start, end - start))) {
                if (depth + 1 >= stack_cap)
                    return sb_fail(view, "HTML depth limit exceeded");
                stack[++depth] = index;
            }
        }
    }
    if (script && !script->count) reject_deferred(script, "missing deferred script");
    return 0;
}

/* Option fallback text concatenates descendant text, then collapses and
 * trims ASCII whitespace. Each direct option subtree is visited twice. */
static int option_text(sb_document *doc, size_t option, const char **out) {
    size_t limit = 0, i = doc->nodes[option].first, used = 0;
    char *result = NULL;
    for (int pass = 0; pass < 2; ++pass) {
        bool pending = false;
        i = doc->nodes[option].first;
        while (i) {
            const sb_node *n = &doc->nodes[i];
            if (!n->tag) {
                const char *s = n->text;
                if (!pass) {
                    size_t length = strlen(s);
                    if (length > SIZE_MAX - limit - 1)
                        return sb_fail(doc->arena.view, "option text too large");
                    limit += length;
                } else {
                    while (*s) {
                        if (space((unsigned char)*s)) {
                            if (used)
                                pending = true;
                        } else {
                            if (pending)
                                result[used++] = ' ';
                            result[used++] = *s;
                            pending = false;
                        }
                        ++s;
                    }
                }
            }
            if (n->first) {
                i = n->first;
                continue;
            }
            while (i != option && !doc->nodes[i].next)
                i = doc->nodes[i].parent;
            if (i == option)
                break;
            i = doc->nodes[i].next;
        }
        if (!pass) {
            result = sb_alloc(&doc->arena, limit + 1);
            if (!result)
                return -1;
        }
    }
    result[used] = 0;
    *out = result;
    return 0;
}
static int select_is_multiple(const sb_node *node) {
    const char *s = node->select_size;
    int value = 0;
    if (node->multiple)
        return 1;
    if (!s)
        return 0;
    while (space((unsigned char)*s))
        ++s;
    if (*s == '+')
        ++s;
    while (*s >= '0' && *s <= '9') {
        value = value * 10 + (*s - '0');
        if (value > 1)
            return 1;
        ++s;
    }
    return 0;
}
static int init_choices(sb_document *doc) {
    for (size_t i = 0; i < doc->count; ++i) {
        sb_node *node = &doc->nodes[i];
        size_t count = 0, first_enabled = SIZE_MAX;
        if (!node->tag || strcmp(node->tag, "select"))
            continue;
        for (size_t j = node->first; j; j = doc->nodes[j].next) {
            const sb_node *option = &doc->nodes[j];
            if (option->tag && !strcmp(option->tag, "option") && ++count > SB_OPTION_LIMIT)
                return sb_fail(doc->arena.view, "select option limit exceeded");
        }
        if (select_is_multiple(node))
            continue;
        node->choice = sb_alloc(&doc->arena, sizeof(*node->choice));
        if (!node->choice)
            return -1;
        node->choice->selected = SIZE_MAX;
        for (size_t j = node->first; j; j = doc->nodes[j].next) {
            const sb_node *option = &doc->nodes[j];
            const char *fallback = NULL;
            sb_option *out;
            size_t index;
            if (!option->tag || strcmp(option->tag, "option"))
                continue;
            if ((!option->option_label || !*option->option_label || !option->value) &&
                option_text(doc, j, &fallback))
                return -1;
            index = node->choice->count++;
            out = &node->choice->options[index];
            out->label =
                option->option_label && *option->option_label ? option->option_label : fallback;
            out->value = option->value ? option->value : fallback;
            out->disabled = option->disabled;
            if (!out->disabled && first_enabled == SIZE_MAX)
                first_enabled = index;
            if (option->selected)
                node->choice->selected = index;
        }
        if (node->choice->selected == SIZE_MAX)
            node->choice->selected = first_enabled;
    }
    return 0;
}

static int init_buttons_and_owners(sb_document *doc) {
    for (size_t i = 0; i < doc->count; ++i) {
        sb_node *n = &doc->nodes[i];
        if (!n->tag || strcmp(n->tag, "button") ||
            (n->type && *n->type && !same(n->type, strlen(n->type), "submit")))
            continue;
        if (option_text(doc, i, &n->button))
            return -1;
    }
    for (size_t i = 1; i < doc->count; ++i) {
        sb_node *n = &doc->nodes[i];
        size_t ancestor = n->parent, steps = 0;
        if (!n->checkbox && !n->field && !n->choice && !n->button)
            continue;
        while (ancestor && ancestor < doc->count && steps++ < doc->count) {
            if (doc->nodes[ancestor].tag && !strcmp(doc->nodes[ancestor].tag, "form")) {
                n->form = ancestor;
                break;
            }
            ancestor = doc->nodes[ancestor].parent;
        }
    }
    return 0;
}

typedef struct {
    const char *id;
    size_t node;
} label_id;

/* An unsupported labelable element still prevents an implicit label from
 * selecting a later supported control. */
static int labelable(const sb_node *node) {
    const char *tag = node->tag;
    if (!tag)
        return 0;
    if (!strcmp(tag, "input"))
        return !node->type || !same(node->type, strlen(node->type), "hidden");
    return !strcmp(tag, "button") || !strcmp(tag, "meter") || !strcmp(tag, "output") ||
           !strcmp(tag, "progress") || !strcmp(tag, "select") || !strcmp(tag, "textarea");
}

/* Stable mergesort gives explicit labels the first matching ID in tree order,
 * without hash-collision worst cases from untrusted markup. */
static void sort_ids(label_id *ids, label_id *work, size_t count) {
    for (size_t width = 1; width < count;) {
        for (size_t lo = 0; lo < count;) {
            size_t mid = lo + (width < count - lo ? width : count - lo);
            size_t hi = mid + (width < count - mid ? width : count - mid);
            size_t left = lo, right = mid, out = lo;
            while (left < mid || right < hi) {
                if (right == hi || (left < mid && strcmp(ids[left].id, ids[right].id) <= 0))
                    work[out++] = ids[left++];
                else
                    work[out++] = ids[right++];
            }
            lo = hi;
        }
        memcpy(ids, work, count * sizeof(*ids));
        if (width > count / 2)
            break;
        width *= 2;
    }
}
static int associate_labels(sb_document *doc, sb_arena *scratch) {
    size_t count = doc->count, used = 0, ids_count = 0, id_capacity = 0, current = 0;
    size_t *order = NULL, *first = NULL;
    label_id *ids = NULL, *work = NULL;
    int explicit_labels = 0, implicit_labels = 0;
    for (size_t i = 0; i < count; ++i) {
        const sb_node *n = &doc->nodes[i];
        if (!n->tag || strcmp(n->tag, "label"))
            continue;
        if (!n->label_for)
            implicit_labels = 1;
        else if (*n->label_for)
            explicit_labels = 1;
    }
    if (!explicit_labels && !implicit_labels)
        return 0;
    if (implicit_labels) {
        if (count > SIZE_MAX / sizeof(*order))
            return sb_fail(doc->arena.view, "label association limit exceeded");
        order = sb_alloc(scratch, count * sizeof(*order));
        first = sb_alloc(scratch, count * sizeof(*first));
        if (!order || !first)
            return -1;
    }
    if (explicit_labels) {
        for (size_t i = 0; i < count; ++i)
            if (doc->nodes[i].id && *doc->nodes[i].id)
                ++id_capacity;
        if (id_capacity > SIZE_MAX / sizeof(*ids))
            return sb_fail(doc->arena.view, "label association limit exceeded");
        if (id_capacity) {
            ids = sb_alloc(scratch, id_capacity * sizeof(*ids));
            work = sb_alloc(scratch, id_capacity * sizeof(*work));
            if (!ids || !work)
                return -1;
        }
    }
    /* Walk the tree, rather than array order: head/body wrappers predate
     * their descendants and therefore do not imply preorder indices. */
    for (;;) {
        sb_node *n;
        if (current >= count || used >= count)
            return sb_fail(doc->arena.view, "invalid label tree");
        if (order)
            order[used] = current;
        ++used;
        n = &doc->nodes[current];
        if (ids && n->id && *n->id)
            ids[ids_count++] = (label_id){n->id, current};
        if (n->first) {
            current = n->first;
            continue;
        }
        while (current && !doc->nodes[current].next)
            current = doc->nodes[current].parent;
        if (!current)
            break;
        current = doc->nodes[current].next;
    }
    if (ids_count)
        sort_ids(ids, work, ids_count);
    if (implicit_labels) {
        for (size_t k = used; k > 0; --k) {
            size_t i = order[k - 1], candidate;
            sb_node *n = &doc->nodes[i];
            if (n->tag && !strcmp(n->tag, "label") && !n->label_for && first[i] &&
                (doc->nodes[first[i]].checkbox || doc->nodes[first[i]].field ||
                 doc->nodes[first[i]].choice || doc->nodes[first[i]].button))
                n->labeled_control = first[i];
            candidate = labelable(n) ? i : first[i];
            if (i && candidate)
                first[n->parent] = candidate;
        }
    }
    if (ids_count) {
        for (size_t i = 0; i < count; ++i) {
            sb_node *n = &doc->nodes[i];
            size_t lo = 0, hi = ids_count;
            if (!n->tag || strcmp(n->tag, "label") || !n->label_for || !*n->label_for)
                continue;
            while (lo < hi) {
                size_t mid = lo + (hi - lo) / 2;
                if (strcmp(ids[mid].id, n->label_for) < 0)
                    lo = mid + 1;
                else
                    hi = mid;
            }
            if (lo < ids_count && !strcmp(ids[lo].id, n->label_for) &&
                (doc->nodes[ids[lo].node].checkbox || doc->nodes[ids[lo].node].field ||
                 doc->nodes[ids[lo].node].choice || doc->nodes[ids[lo].node].button))
                n->labeled_control = ids[lo].node;
        }
    }
    return 0;
}

int sb_parse_deferred(sb_document *doc, const unsigned char *bytes, size_t length,
                      sb_deferred *script) {
    if (script) *script = (sb_deferred){0};
    sb_arena temporary = {.view = doc->arena.view};
    int result = parse_document(doc, bytes, length, &temporary, script);
    if (!result)
        result = init_choices(doc);
    if (!result)
        result = init_buttons_and_owners(doc);
    if (!result)
        result = associate_labels(doc, &temporary);
    sb_release(&temporary);
    return result;
}

int sb_parse(sb_document *doc, const unsigned char *bytes, size_t length) {
    return sb_parse_deferred(doc, bytes, length, NULL);
}
