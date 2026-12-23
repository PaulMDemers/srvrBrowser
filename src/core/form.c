#include "core/internal.h"
#include <stdint.h>
#include <string.h>

static int ascii_equal(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char x = (unsigned char)*a++, y = (unsigned char)*b++;
        if (x >= 'A' && x <= 'Z')
            x = (unsigned char)(x + ('a' - 'A'));
        if (y >= 'A' && y <= 'Z')
            y = (unsigned char)(y + ('a' - 'A'));
        if (x != y)
            return 0;
    }
    return !*a && !*b;
}
static int safe_byte(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '*' ||
           c == '-' || c == '.' || c == '_';
}
static int put_byte(char *out, size_t *used, unsigned char c) {
    static const char hex[] = "0123456789ABCDEF";
    size_t n = safe_byte(c) || c == ' ' ? 1 : 3;
    if (*used > SIZE_MAX - n)
        return -1;
    if (out) {
        if (safe_byte(c))
            out[*used] = (char)c;
        else if (c == ' ')
            out[*used] = '+';
        else {
            out[*used] = '%';
            out[*used + 1] = hex[c >> 4];
            out[*used + 2] = hex[c & 15];
        }
    }
    *used += n;
    return 0;
}
/* Form entry names and values normalize every line break to CRLF before
 * percent encoding, treating an existing CRLF as one break. */
static int encode(char *out, size_t *used, const char *text) {
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        if (*p == '\r' || *p == '\n') {
            if (*p == '\r' && p[1] == '\n')
                ++p;
            if (put_byte(out, used, '\r') || put_byte(out, used, '\n'))
                return -1;
        } else if (put_byte(out, used, *p))
            return -1;
        ++p;
    }
    return 0;
}
const char *sb_control_value(const sb_node *node) {
    if (node->field) return node->field->data;
    if (node->checkbox) return node->value ? node->value : "on";
    if (node->button) return node->value ? node->value : "";
    if (node->choice) {
        const sb_choice *choice = node->choice;
        return choice->selected < choice->count ? choice->options[choice->selected].value : "";
    }
    return NULL;
}

static int entries(const sb_view *v, size_t form, size_t submitter, char *out, size_t *length) {
    size_t used = 0;
    bool first = true;
    for (size_t i = 0; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        if (n->form != form)
            continue;
        if (n->form_override)
            return -1;
        if (n->disabled || !n->name || !*n->name)
            continue;
        if ((n->button && i != submitter) || (n->checkbox && !n->checked))
            continue;
        if (n->choice && (n->choice->selected >= n->choice->count ||
                          n->choice->options[n->choice->selected].disabled))
            continue;
        const char *value = sb_control_value(n);
        if (!value)
            continue;
        if (!first) {
            if (used == SIZE_MAX)
                return -1;
            if (out)
                out[used] = '&';
            ++used;
        }
        first = false;
        if (encode(out, &used, n->name))
            return -1;
        if (used == SIZE_MAX)
            return -1;
        if (out)
            out[used] = '=';
        ++used;
        if (encode(out, &used, value))
            return -1;
    }
    *length = used;
    return 0;
}
int sb_view_encode_form(const sb_view *v, size_t submitter, sb_form_data *data, char *out,
                        size_t capacity) {
    if (!v || !data || !v->doc.nodes || !submitter || submitter >= v->doc.count ||
        (!out && capacity))
        return -1;
    const sb_node *button = &v->doc.nodes[submitter];
    if (!button->button || button->disabled || button->form_override || !button->form ||
        button->form >= v->doc.count)
        return -1;
    const sb_node *form = &v->doc.nodes[button->form];
    if (!form->tag || strcmp(form->tag, "form") || form->form_override)
        return -1;
    const char *method = form->method;
    int post = 0;
    if (method && *method) {
        if (ascii_equal(method, "post"))
            post = 1;
        else if (!ascii_equal(method, "get"))
            return -1;
    }
    if (form->enctype && *form->enctype &&
        !ascii_equal(form->enctype, "application/x-www-form-urlencoded"))
        return -1;
    size_t length;
    if (entries(v, button->form, submitter, NULL, &length))
        return -1;
    if (out) {
        if (length >= capacity)
            return -1;
        size_t written;
        if (entries(v, button->form, submitter, out, &written))
            return -1;
        out[written] = 0;
    }
    *data =
        (sb_form_data){.action = form->action ? form->action : "", .post = post, .length = length};
    return 0;
}
