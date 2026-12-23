#include "core/internal.h"
#include "core/utf8.h"
#include <stdint.h>
#include <string.h>

/* Deliberately small, inert XML subset. No DTD expansion or namespaces other
 * than the default XHTML namespace are accepted. */
typedef struct {
    const char *s;
    size_t n, p;
    sb_document *doc;
    char *scratch;
} xml;
static int ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static void space(xml *x) {
    while (x->p < x->n && ws(x->s[x->p])) ++x->p;
}
static int starts(xml *x, const char *s) {
    size_t n = strlen(s);
    return n <= x->n - x->p && !memcmp(x->s + x->p, s, n);
}
static int namechar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '-' || c == '.';
}
static int name(xml *x, size_t *a, size_t *b) {
    *a = x->p;
    if (x->p == x->n || !((x->s[x->p] >= 'a' && x->s[x->p] <= 'z') ||
                          (x->s[x->p] >= 'A' && x->s[x->p] <= 'Z') || x->s[x->p] == '_'))
        return 0;
    while (x->p < x->n && namechar(x->s[x->p])) ++x->p;
    *b = x->p;
    return 1;
}
static int eq(const char *s, size_t n, const char *v) { return strlen(v) == n && !memcmp(s, v, n); }
static int xmlchar(uint32_t c) {
    return c == 9 || c == 10 || c == 13 || (c >= 32 && c <= 0xd7ff) ||
           (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff);
}
/* Validate UTF-8 and normalize XML line endings before tokenization. */
static int normalize(char *out, const unsigned char *in, size_t n, size_t *len) {
    size_t i = 0, o = 0;
    if (n >= 3 && in[0] == 0xef && in[1] == 0xbb && in[2] == 0xbf) i = 3;
    while (i < n) {
        unsigned c = in[i++];
        uint32_t cp = c;
        size_t k = 0;
        if (c >= 0xc2 && c <= 0xdf) {
            cp = c & 31;
            k = 1;
        } else if (c >= 0xe0 && c <= 0xef) {
            cp = c & 15;
            k = 2;
        } else if (c >= 0xf0 && c <= 0xf4) {
            cp = c & 7;
            k = 3;
        } else if (c >= 0x80)
            return 0;
        if (k > n - i) return 0;
        for (size_t j = 0; j < k; j++) {
            unsigned d = in[i++];
            if ((d & 0xc0) != 0x80) return 0;
            cp = (cp << 6) | (d & 63);
        }
        if ((k == 1 && cp < 0x80) || (k == 2 && cp < 0x800) || (k == 3 && cp < 0x10000) ||
            !xmlchar(cp))
            return 0;
        if (cp == 13) {
            if (i < n && in[i] == '\n') ++i;
            out[o++] = '\n';
        } else
            o += sb_encode_utf8(out + o, cp);
    }
    out[o] = 0;
    *len = o;
    return 1;
}
/* Decode only the five XML predefined entities and character references. */
static char *decode(xml *x, size_t a, size_t b, int attr) {
    size_t o = 0;
    while (a < b) {
        char c = x->s[a++];
        if (c == '<' && attr) return NULL;
        if (c != '&') {
            x->scratch[o++] = (attr && (c == '\n' || c == '\t')) ? ' ' : c;
            continue;
        }
        size_t start = a;
        while (a < b && x->s[a] != ';') ++a;
        if (a == b) return NULL;
        size_t len = a - start;
        ++a;
        uint32_t cp = 0;
        if (eq(x->s + start, len, "amp"))
            cp = '&';
        else if (eq(x->s + start, len, "lt"))
            cp = '<';
        else if (eq(x->s + start, len, "gt"))
            cp = '>';
        else if (eq(x->s + start, len, "quot"))
            cp = '"';
        else if (eq(x->s + start, len, "apos"))
            cp = '\'';
        else if (len > 1 && x->s[start] == '#') {
            size_t j = start + 1;
            unsigned base = 10;
            if (j < start + len && x->s[j] == 'x') {
                base = 16;
                ++j;
            }
            if (j == start + len) return NULL;
            for (; j < start + len; j++) {
                unsigned d;
                char t = x->s[j];
                if (t >= '0' && t <= '9')
                    d = t - '0';
                else if (base == 16 && t >= 'a' && t <= 'f')
                    d = t - 'a' + 10;
                else if (base == 16 && t >= 'A' && t <= 'F')
                    d = t - 'A' + 10;
                else
                    return NULL;
                if (d >= base || cp > (0x10ffff - d) / base) return NULL;
                cp = cp * base + d;
            }
        } else
            return NULL;
        if (!xmlchar(cp)) return NULL;
        o += sb_encode_utf8(x->scratch + o, cp);
    }
    return sb_copy(&x->doc->arena, x->scratch, o);
}
static int literal(xml *x) {
    if (x->p == x->n || (x->s[x->p] != '\'' && x->s[x->p] != '"')) return 0;
    char q = x->s[x->p++];
    while (x->p < x->n && x->s[x->p] != q) {
        if (x->s[x->p] == '<' || x->s[x->p] == '&') return 0;
        ++x->p;
    }
    if (x->p == x->n) return 0;
    ++x->p;
    return 1;
}
/* XML declaration is accepted only at the beginning and only for UTF-8. */
static int declaration(xml *x) {
    x->p += 5;
    if (x->p == x->n || !ws(x->s[x->p])) return 0;
    int stage = 0;
    for (;;) {
        space(x);
        if (starts(x, "?>")) {
            x->p += 2;
            return stage > 0;
        }
        size_t a, b;
        if (!name(x, &a, &b)) return 0;
        int which = eq(x->s + a, b - a, "version")      ? 1
                    : eq(x->s + a, b - a, "encoding")   ? 2
                    : eq(x->s + a, b - a, "standalone") ? 3
                                                        : 0;
        if (!which || which <= stage || (!stage && which != 1)) return 0;
        space(x);
        if (x->p == x->n || x->s[x->p++] != '=') return 0;
        space(x);
        if (x->p == x->n || (x->s[x->p] != '\'' && x->s[x->p] != '"')) return 0;
        char q = x->s[x->p++];
        size_t v = x->p;
        while (x->p < x->n && x->s[x->p] != q) ++x->p;
        if (x->p == x->n) return 0;
        size_t n = x->p++ - v;
        if (which == 1 && !eq(x->s + v, n, "1.0")) return 0;
        if (which == 2 && !(n == 5 && (x->s[v] | 32) == 'u' && (x->s[v + 1] | 32) == 't' &&
                            (x->s[v + 2] | 32) == 'f' && x->s[v + 3] == '-' && x->s[v + 4] == '8'))
            return 0;
        if (which == 3 && !eq(x->s + v, n, "yes") && !eq(x->s + v, n, "no")) return 0;
        stage = which;
        if (x->p < x->n && !ws(x->s[x->p]) && !starts(x, "?>")) return 0;
    }
}
static int doctype(xml *x) {
    x->p += 9;
    if (x->p == x->n || !ws(x->s[x->p])) return 0;
    space(x);
    size_t a, b;
    if (!name(x, &a, &b) || !eq(x->s + a, b - a, "html")) return 0;
    space(x);
    if (starts(x, "PUBLIC") || starts(x, "SYSTEM")) {
        int pub = starts(x, "PUBLIC");
        x->p += 6;
        if (x->p == x->n || !ws(x->s[x->p])) return 0;
        space(x);
        if (!literal(x)) return 0;
        if (pub) {
            if (x->p == x->n || !ws(x->s[x->p])) return 0;
            space(x);
            if (!literal(x)) return 0;
        }
        space(x);
    }
    if (x->p == x->n || x->s[x->p++] != '>') return 0;
    return 1;
}
static int textnode(xml *x, size_t parent, const char *text) {
    sb_node *node = sb_add_node(x->doc, parent, NULL);
    if (!node) return 0;
    node->text = text;
    return 1;
}
int sb_parse_xhtml(sb_document *doc, const unsigned char *bytes, size_t length) {
    if (!doc || !doc->arena.view || (!bytes && length) || doc->count || doc->arena.chunks)
        return -1;
    sb_view *view = doc->arena.view;
    sb_document candidate = {0};
    candidate.arena.view = view;
    sb_arena temp = {.view = view};
    int ok = 0, seen = 0, closed = 0, dtd = 0;
    size_t depth = 0, stack[128];
    if (length > view->limits.input_bytes || length == SIZE_MAX) goto done;
    char *input = sb_alloc(&temp, length + 1), *scratch = sb_alloc(&temp, length + 1);
    size_t n;
    if (!input || !scratch || !normalize(input, bytes, length, &n)) goto done;
    xml x = {input, n, 0, &candidate, scratch};
    candidate.title = "";
    if (starts(&x, "<?xml") && !declaration(&x)) goto done;
    while (x.p < x.n) {
        if (x.s[x.p] != '<') {
            size_t a = x.p;
            while (x.p < x.n && x.s[x.p] != '<') {
                if (starts(&x, "]]>")) goto done;
                ++x.p;
            }
            if (!depth) {
                for (size_t i = a; i < x.p; i++)
                    if (!ws(x.s[i])) goto done;
            } else {
                char *t = decode(&x, a, x.p, 0);
                if (!t || !textnode(&x, stack[depth - 1], t)) goto done;
            }
            continue;
        }
        if (starts(&x, "<!--")) {
            x.p += 4;
            size_t comment_start = x.p;
            while (x.p < x.n && !starts(&x, "-->")) {
                if (starts(&x, "--")) goto done;
                ++x.p;
            }
            if (x.p == x.n || (x.p > comment_start && x.s[x.p - 1] == '-')) goto done;
            x.p += 3;
            continue;
        }
        if (starts(&x, "<![CDATA[")) {
            if (!depth) goto done;
            x.p += 9;
            size_t a = x.p;
            while (x.p < x.n && !starts(&x, "]]>")) ++x.p;
            if (x.p == x.n) goto done;
            char *t = sb_copy(&candidate.arena, x.s + a, x.p - a);
            if (!t || !textnode(&x, stack[depth - 1], t)) goto done;
            x.p += 3;
            continue;
        }
        if (starts(&x, "<!DOCTYPE")) {
            if (seen || dtd || !doctype(&x)) goto done;
            dtd = 1;
            continue;
        }
        if (starts(&x, "</")) {
            x.p += 2;
            size_t a, b;
            if (!depth || !name(&x, &a, &b)) goto done;
            space(&x);
            if (x.p == x.n || x.s[x.p++] != '>' ||
                !eq(x.s + a, b - a, candidate.nodes[stack[depth - 1]].tag))
                goto done;
            if (!--depth) closed = 1;
            continue;
        }
        if (starts(&x, "<!") || starts(&x, "<?")) goto done;
        ++x.p;
        size_t a, b;
        if (!name(&x, &a, &b) || closed || (!depth && seen)) goto done;
        for (size_t i = a; i < b; i++)
            if (x.s[i] >= 'A' && x.s[i] <= 'Z') goto done;
        if (!depth && !eq(x.s + a, b - a, "html")) goto done;
        /* These elements require parser-time state or active behavior which
         * this static XHTML reader deliberately does not construct. */
        static const char *const unsupported[] = {"script", "input",  "textarea", "select",
                                                  "option", "button", "form",     "iframe",
                                                  "object", "embed",  "audio",    "video"};
        for (size_t j = 0; j < sizeof(unsupported) / sizeof(unsupported[0]); ++j)
            if (eq(x.s + a, b - a, unsupported[j])) goto done;
        if (depth >= 128 || depth >= view->limits.depth) goto done;
        char *tag = sb_copy(&candidate.arena, x.s + a, b - a);
        if (!tag) goto done;
        size_t index = candidate.count;
        if (!sb_add_node(&candidate, depth ? stack[depth - 1] : 0, tag)) goto done;
        candidate.nodes[index].xml_attributes = true;
        sb_attr *last = NULL;
        size_t names_a[64], names_b[64], count = 0;
        int ns = 0, self = 0;
        for (;;) {
            size_t before = x.p;
            space(&x);
            if (starts(&x, "/>")) {
                x.p += 2;
                self = 1;
                break;
            }
            if (x.p < x.n && x.s[x.p] == '>') {
                ++x.p;
                break;
            }
            if (before == x.p || count == 64 || !name(&x, &a, &b)) goto done;
            for (size_t j = 0; j < count; j++)
                if (names_b[j] - names_a[j] == b - a && !memcmp(x.s + names_a[j], x.s + a, b - a))
                    goto done;
            names_a[count] = a;
            names_b[count++] = b;
            space(&x);
            if (x.p == x.n || x.s[x.p++] != '=') goto done;
            space(&x);
            if (x.p == x.n || (x.s[x.p] != '\'' && x.s[x.p] != '"')) goto done;
            char quote = x.s[x.p++];
            size_t v = x.p;
            while (x.p < x.n && x.s[x.p] != quote) ++x.p;
            if (x.p == x.n) goto done;
            char *value = decode(&x, v, x.p, 1);
            ++x.p;
            if (!value) goto done;
            sb_node *node = &candidate.nodes[index];
            sb_attr *saved = sb_alloc(&candidate.arena, sizeof(*saved));
            char *attr_name = sb_copy(&candidate.arena, x.s + a, b - a);
            if (!saved || !attr_name) goto done;
            saved->name = attr_name;
            saved->value = value;
            if (last) last->next = saved;
            else node->attributes = saved;
            last = saved;
            if (eq(x.s + a, b - a, "xmlns")) {
                if (depth || strcmp(value, "http://www.w3.org/1999/xhtml")) goto done;
                ns = 1;
            } else if (eq(x.s + a, b - a, "id"))
                node->id = value;
            else if (eq(x.s + a, b - a, "class"))
                node->classes = value;
            else if (eq(x.s + a, b - a, "style"))
                node->inline_css = value;
            else if (eq(x.s + a, b - a, "href"))
                node->href = value;
            else if (eq(x.s + a, b - a, "rel"))
                node->rel = value;
            else if (eq(x.s + a, b - a, "src"))
                node->src = value;
            else if (eq(x.s + a, b - a, "alt"))
                node->alt = value;
            else if (eq(x.s + a, b - a, "name"))
                node->name = value;
            else if (eq(x.s + a, b - a, "hidden"))
                node->hidden = 1;
        }
        if (!depth && !ns) goto done;
        seen = 1;
        if (!self)
            stack[depth++] = index;
        else if (!depth)
            closed = 1;
    }
    if (!seen || !closed || depth) goto done;
    for (size_t i = 1; i < candidate.count; i++)
        if (candidate.nodes[i].tag && !strcmp(candidate.nodes[i].tag, "title")) {
            size_t total = 0;
            for (size_t c = candidate.nodes[i].first; c; c = candidate.nodes[c].next) {
                if (candidate.nodes[c].tag) goto done;
                size_t z = strlen(candidate.nodes[c].text);
                if (z > SIZE_MAX - total - 1) goto done;
                total += z;
            }
            char *title = sb_alloc(&candidate.arena, total + 1);
            if (!title) goto done;
            size_t p = 0;
            for (size_t c = candidate.nodes[i].first; c; c = candidate.nodes[c].next) {
                size_t z = strlen(candidate.nodes[c].text);
                memcpy(title + p, candidate.nodes[c].text, z);
                p += z;
            }
            title[p] = 0;
            candidate.title = title;
            break;
        }
    *doc = candidate;
    ok = 1;
done:
    sb_release(&temp);
    if (!ok) {
        sb_release(&candidate.arena);
        return sb_fail(view, "invalid or unsupported XHTML");
    }
    return 0;
}
