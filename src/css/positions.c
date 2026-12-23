#include "css/positions.h"
#include <limits.h>

static bool space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static bool keyword(const char *s, const char *end, const char *word) {
    for (; s < end && *word; ++s, ++word)
        if (*s != *word && *s != *word - 'a' + 'A') return false;
    return s == end && !*word;
}

/* CSS Syntax An+B. Whitespace can surround the offset sign but cannot
 * separate the coefficient from n. Keep both integers in a bounded range. */
static bool integer(const char **p, const char *end, int sign, int *out) {
    const char *s = *p;
    int value = 0;
    for (; s < end && *s >= '0' && *s <= '9'; ++s) {
        int digit = *s - '0';
        if (value > (INT_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (s == *p) return false;
    *out = sign * value;
    *p = s;
    return true;
}

bool sb_css_parse_anb(const char *s, size_t length, sb_css_anb *out) {
    const char *end = s + length;
    while (s < end && space(*s)) ++s;
    while (s < end && space(end[-1])) --end;
    if (s == end) return false;
    if (keyword(s, end, "odd") || keyword(s, end, "even")) {
        *out = (sb_css_anb){2, (int)(end - s == 3)};
        return true;
    }
    int sign = *s == '-' ? -1 : 1;
    if (*s == '+' || *s == '-') ++s;
    int a = sign, b = 0;
    if (s == end) return false;
    if (*s != 'n' && *s != 'N') {
        if (!integer(&s, end, sign, &a)) return false;
        if (s == end) {
            *out = (sb_css_anb){0, a};
            return true;
        }
        if (*s != 'n' && *s != 'N') return false;
    }
    ++s;
    while (s < end && space(*s)) ++s;
    if (s < end) {
        if (*s != '-' && *s != '+') return false;
        sign = *s++ == '-' ? -1 : 1;
        while (s < end && space(*s)) ++s;
        if (!integer(&s, end, sign, &b) || s != end) return false;
    }
    *out = (sb_css_anb){a, b};
    return true;
}

bool sb_css_anb_matches(sb_css_anb formula, size_t position) {
    if (!position) return false;
    int64_t a = formula.a, b = formula.b;
    if (!a) return b > 0 && position == (size_t)b;
    if (a < 0) return b > 0 && position <= (size_t)b && (b - (int64_t)position) % a == 0;
    if (b > 0 && position < (size_t)b) return false;
    /* Reduce before subtracting to avoid overflow even for SIZE_MAX. */
    return ((int64_t)(position % (size_t)a) - b) % a == 0;
}

typedef struct {
    sb_view *view;
    const sb_node *nodes;
    sb_style_budget *budget;
    int (*charge)(sb_view *, sb_style_budget *);
} position_work;

static int tick(position_work *w) {
    return w->budget && w->charge(w->view, w->budget);
}

/* HTML element names are already ASCII lowercased by the parser. */
static int compare(position_work *w, size_t left, size_t right, int *result) {
    const char *a = w->nodes[left].tag, *b = w->nodes[right].tag;
    for (size_t i = 0;; ++i) {
        if (!(i % 64) && tick(w)) return -1;
        if (a[i] != b[i] || !a[i]) {
            *result = (unsigned char)a[i] - (unsigned char)b[i];
            return 0;
        }
    }
}

/* Stable merge keeps equal element types in DOM order. Reuse the same
 * buffers across all parents, without rescanning siblings per selector. */
static int sort_types(position_work *w, size_t *ids, size_t *tmp, size_t n) {
    if (n < 2) return 0;
    size_t mid = n / 2;
    if (sort_types(w, ids, tmp, mid) ||
        sort_types(w, ids + mid, tmp + mid, n - mid)) return -1;
    int order;
    if (compare(w, ids[mid-1], ids[mid], &order)) return -1;
    if (order <= 0) return 0;
    size_t i = 0, j = mid;
    for (size_t k = 0; k < n; ++k) {
        if (tick(w)) return -1;
        if (i < mid && j < n && compare(w, ids[i], ids[j], &order)) return -1;
        tmp[k] = j == n || (i < mid && order <= 0) ? ids[i++] : ids[j++];
    }
    memcpy(ids, tmp, n * sizeof *ids);
    return 0;
}

sb_css_position *sb_css_positions(sb_arena *scratch, const sb_document *doc,
                                  bool needs_types, sb_style_budget *budget,
                                  int (*charge)(sb_view *, sb_style_budget *)) {
    position_work w = {scratch->view, doc->nodes, budget, charge};
    if (!doc->count || doc->count > SIZE_MAX / sizeof(sb_css_position)) {
        sb_fail(w.view, "Invalid CSS position count");
        return NULL;
    }
    sb_css_position *pos = sb_alloc(scratch, doc->count * sizeof *pos);
    if (!pos) return NULL;
    size_t *ids = needs_types ? sb_alloc(scratch, doc->count * 2 * sizeof *ids) : NULL;
    if (needs_types && !ids) return NULL;
    pos[0] = (sb_css_position){1, 1, 1, 1};
    for (size_t parent = 0; parent < doc->count; ++parent) {
        if (tick(&w)) return NULL;
        size_t count = 0;
        for (size_t i = w.nodes[parent].first; i; i = w.nodes[i].next) {
            if (tick(&w)) return NULL;
            if (!w.nodes[i].tag) continue;
            if (ids) ids[count] = i;
            pos[i] = (sb_css_position){.forward = ++count};
        }
        if (!count) continue;
        for (size_t i = w.nodes[parent].first; i; i = w.nodes[i].next) {
            if (tick(&w)) return NULL;
            if (w.nodes[i].tag) pos[i].reverse = count + 1 - pos[i].forward;
        }
        if (!ids) continue;
        if (sort_types(&w, ids, ids + doc->count, count)) return NULL;
        for (size_t start = 0; start < count;) {
            size_t end = start + 1;
            while (end < count) {
                int order;
                if (compare(&w, ids[start], ids[end], &order)) return NULL;
                if (order) break;
                ++end;
            }
            for (size_t i = start; i < end; ++i) {
                if (tick(&w)) return NULL;
                pos[ids[i]].type_forward = i - start + 1;
                pos[ids[i]].type_reverse = end - i;
            }
            start = end;
        }
    }
    return pos;
}
