#include "core/internal.h"
#include "css/positions.h"
#include "css/absolute.h"
#include "css/color.h"
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>

/* Scratch strings and rules have a separate arena so styling does not retain
 * the stylesheet twice. Selector and rule complexity are bounded below. */
typedef enum { COLOR_EXPLICIT, COLOR_CURRENT, COLOR_INHERIT } color_kind;
typedef enum { Z_NUMBER, Z_AUTO, Z_INHERIT } z_kind;
typedef struct { const char *name, *value; } custom_decl;
typedef struct decl {
    int prop, value, important;
    color_kind color_kind;
    bool order_inherit, grid_negative, has_pending;
    uint8_t pending_shorthand; /* Ordinary, grid-area, logical margin axis, or the original border property. */
    z_kind z_kind;
    sb_gradient *gradient;
    union { int32_t pair[2]; int32_t *tracks; const char *pending; custom_decl *custom; };
    struct decl *next;
} decl;
enum { SELECTOR_PARTS = 32, SELECTOR_TERMS = 64, SELECTOR_LIST = 32, LOGICAL_DEPTH = 8 };
enum { CUSTOM_LIMIT = 64, CUSTOM_DEPTH = 32, CUSTOM_TEXT = 4096, CUSTOM_CHAIN = 4096 };
enum { INITIAL_FONT_SIZE = 16 };
enum { PENDING_LOGICAL_INLINE = 3, PENDING_LOGICAL_BLOCK = 4, PENDING_ALL = UINT8_MAX };
enum { STRUCT_FIRST = 1, STRUCT_LAST = 2, STRUCT_EMPTY = 4 };
enum {
    TERM_TYPE = 1, TERM_NO_NAMESPACE, TERM_ID, TERM_CLASS, TERM_ROOT, TERM_SCOPE, TERM_FIRST_CHILD, TERM_LAST_CHILD,
    TERM_ONLY_CHILD, TERM_EMPTY, TERM_FIRST_OF_TYPE, TERM_LAST_OF_TYPE, TERM_ONLY_OF_TYPE,
    TERM_NTH_CHILD, TERM_NTH_LAST_CHILD, TERM_NTH_OF_TYPE, TERM_NTH_LAST_OF_TYPE,
    TERM_ATTRIBUTE, TERM_LINK, TERM_VISITED, TERM_LANG, TERM_ENABLED, TERM_DISABLED, TERM_REQUIRED, TERM_OPTIONAL,
    TERM_CHECKED, TERM_DEFAULT, TERM_INDETERMINATE, TERM_VALID, TERM_INVALID, TERM_PLACEHOLDER,
    TERM_READ_ONLY, TERM_READ_WRITE, TERM_DEFINED,
    TERM_IS, TERM_WHERE, TERM_NOT, TERM_HAS,
    TERM_FILTERED_CHILD, TERM_FILTERED_LAST_CHILD
};
typedef enum { ATTR_PRESENT, ATTR_EQUAL, ATTR_WORD, ATTR_DASH, ATTR_PREFIX, ATTR_SUFFIX, ATTR_SUBSTRING } attr_op;
typedef struct {
    const char *name, *value;
    size_t length, value_length;
    size_t *failure[2];
    attr_op op;
    unsigned char case_mode;
    bool html_insensitive;
} attr_selector;
typedef struct {
    struct logical_branch *branches;
    unsigned char *bits;
    sb_css_anb filter;
} selector_list;
typedef struct {
    unsigned char kind;
    union {
        struct { const char *name; size_t length; };
        attr_selector *attribute;
        selector_list *list;
        sb_css_anb formula;
    };
} term;
typedef enum { REL_DESCENDANT, REL_CHILD, REL_ADJACENT, REL_SUBSEQUENT } relation_kind;
typedef struct {
    int first, count;
    relation_kind relation;
} compound;
typedef struct {
    compound parts[SELECTOR_PARTS];
    term terms[SELECTOR_TERMS];
    int part_count, term_count, specificity;
    bool uses_siblings;
} selector;
typedef struct logical_branch {
    selector sel;
    struct logical_branch *next;
} logical_branch;
typedef struct rule {
    selector selector;
    decl *decls;
    int layer;
    unsigned char *sibling_matches;
    struct rule *next;
} rule;
typedef struct {
    int set, important, specificity, layer;
    color_kind color_kind;
    size_t order;
} rank;

enum {
    COLOR,
    BACKGROUND,
    BACKGROUND_IMAGE,
    BACKGROUND_CLIP, BACKGROUND_ORIGIN, BACKGROUND_SIZE, BACKGROUND_POSITION, BACKGROUND_REPEAT,
    DISPLAY,
    ROW_GAP,
    COLUMN_GAP,
    GRID_COLUMNS,
    GRID_ROWS,
    GRID_AUTO_ROWS,
    GRID_AUTO_COLUMN,
    GRID_AUTO_FLOW,
    GRID_ROW_START, GRID_ROW_END, GRID_COLUMN_START, GRID_COLUMN_END,
    FLEX_GROW,
    FLEX_SHRINK,
    FLEX_BASIS,
    ORDER,
    FLEX_DIRECTION,
    FLEX_WRAP,
    JUSTIFY_CONTENT,
    ALIGN_CONTENT,
    ALIGN_ITEMS,
    ALIGN_SELF,
    JUSTIFY_ITEMS,
    JUSTIFY_SELF,
    PADDING_TOP,
    PADDING_RIGHT,
    PADDING_BOTTOM,
    PADDING_LEFT,
    FONT_SIZE,
    LINE_HEIGHT,
    VISIBILITY,
    WHITESPACE,
    OVERFLOW_WRAP,
    TEXT_ALIGN,
    TEXT_ALIGN_LAST,
    VERTICAL_ALIGN,
    TEXT_INDENT,
    WIDTH,
    MIN_WIDTH,
    MAX_WIDTH,
    HEIGHT,
    MIN_HEIGHT,
    MAX_HEIGHT,
    OVERFLOW,
    OBJECT_FIT,
    OBJECT_X,
    OBJECT_Y,
    POSITION,
    FLOAT,
    CLEAR,
    INSET_TOP,
    INSET_RIGHT,
    INSET_BOTTOM,
    INSET_LEFT,
    Z_INDEX,
    MARGIN_TOP,
    MARGIN_RIGHT,
    MARGIN_BOTTOM,
    MARGIN_LEFT,
    BOX_SIZING, ASPECT_RATIO,
    /* Each group is ordered top, right, bottom, left. */
    BORDER, BORDER_RIGHT_WIDTH, BORDER_BOTTOM_WIDTH, BORDER_LEFT_WIDTH,
    BORDER_STYLE, BORDER_RIGHT_STYLE, BORDER_BOTTOM_STYLE, BORDER_LEFT_STYLE,
    BORDER_COLOR, BORDER_RIGHT_COLOR, BORDER_BOTTOM_COLOR, BORDER_LEFT_COLOR,
    DECORATION_LINE,
    DECORATION_COLOR,
    PROPERTIES,
    BACKGROUND_SHORTHAND,
    MARGIN_SHORTHAND,
    MARGIN_INLINE_SHORTHAND, MARGIN_BLOCK_SHORTHAND,
    PADDING_SHORTHAND,
    PADDING_INLINE_SHORTHAND, PADDING_BLOCK_SHORTHAND,
    INSET_SHORTHAND,
    INSET_INLINE_SHORTHAND, INSET_BLOCK_SHORTHAND,
    BORDER_SHORTHAND,
    BORDER_TOP, BORDER_RIGHT, BORDER_BOTTOM, BORDER_LEFT,
    BORDER_WIDTH_ALL, BORDER_STYLE_ALL, BORDER_COLOR_ALL,
    BORDER_INLINE_WIDTH, BORDER_BLOCK_WIDTH, BORDER_INLINE_STYLE, BORDER_BLOCK_STYLE,
    BORDER_INLINE_COLOR, BORDER_BLOCK_COLOR, BORDER_INLINE, BORDER_BLOCK,
    DECORATION_SHORTHAND,
    PLACE_ITEMS,
    PLACE_SELF,
    PLACE_CONTENT,
    FLEX_FLOW,
    FLEX_SHORTHAND,
    OBJECT_POSITION,
    GAP_SHORTHAND,
    GRID_SHORTHAND,
    GRID_TEMPLATE_SHORTHAND,
    GRID_ROW_SHORTHAND, GRID_COLUMN_SHORTHAND, GRID_AREA_SHORTHAND, FONT_SHORTHAND, ALL_SHORTHAND
};
static bool sizing_property(int p) { return p >= WIDTH && p <= MAX_HEIGHT; }
static bool spacing_property(int p) {
    return (p >= MARGIN_TOP && p <= MARGIN_LEFT) || (p >= PADDING_TOP && p <= PADDING_LEFT);
}
static bool inset_property(int p) { return p >= INSET_TOP && p <= INSET_LEFT; }
static bool text_style_property(int p) { return p == WHITESPACE || p == OVERFLOW_WRAP || p == TEXT_ALIGN || p == TEXT_ALIGN_LAST || p == VERTICAL_ALIGN; }
static bool box_style_property(int p) { return p == FLOAT || p == CLEAR || p == BOX_SIZING || p == ASPECT_RATIO || p == OVERFLOW; }
static bool object_style_property(int p) { return p == OBJECT_FIT || p == OBJECT_X || p == OBJECT_Y; }
static bool grid_template_property(int p) { return p == GRID_COLUMNS || p == GRID_ROWS; }
static bool grid_auto_property(int p) { return p == GRID_AUTO_ROWS || p == GRID_AUTO_COLUMN; }
static bool grid_track_property(int p) { return grid_template_property(p) || grid_auto_property(p); }
static bool grid_line_property(int p) { return p >= GRID_ROW_START && p <= GRID_COLUMN_END; }
static bool typography_property(int p) { return p == FONT_SIZE || p == LINE_HEIGHT || p == TEXT_INDENT; }
static bool flex_flow_property(int p) { return p == FLEX_DIRECTION || p == FLEX_WRAP; }
static bool flex_size_property(int p) { return p >= FLEX_GROW && p <= FLEX_BASIS; }
static bool alignment_property(int p) { return p >= JUSTIFY_CONTENT && p <= JUSTIFY_SELF; }
static bool border_longhand(int p) { return p >= BORDER && p <= BORDER_LEFT_COLOR; }
static bool border_property(int p) {
    return border_longhand(p) || (p >= BORDER_SHORTHAND && p <= BORDER_BLOCK);
}
static bool pending_property(int p) {
    return border_longhand(p) || p == DECORATION_LINE || p == DECORATION_COLOR || p == COLOR ||
           p == BACKGROUND || p == BACKGROUND_IMAGE || p == BACKGROUND_CLIP ||
           p == BACKGROUND_SIZE || p == BACKGROUND_POSITION || p == BACKGROUND_REPEAT || p == BACKGROUND_ORIGIN || p == GRID_AUTO_FLOW ||
           p == DISPLAY || p == POSITION || p == VISIBILITY || p == ORDER || p == Z_INDEX ||
           p == ROW_GAP || p == COLUMN_GAP ||
           sizing_property(p) || spacing_property(p) || inset_property(p) || typography_property(p) || text_style_property(p) || box_style_property(p) || object_style_property(p) ||
           grid_track_property(p) || grid_line_property(p) || flex_flow_property(p) || flex_size_property(p) || alignment_property(p);
}
enum { DISPLAY_FLEX = 4, DISPLAY_GRID = 5, DISPLAY_FLOW_ROOT = 6,
       DISPLAY_INLINE_FLEX = 7, DISPLAY_INLINE_GRID = 8, DISPLAY_INHERIT = 9 };
enum { EXPLICIT_STRETCH = SB_ITEM_FLEX_END + 1 };
enum { FLOW_NOWRAP, FLOW_WRAP, FLOW_WRAP_REVERSE };
enum { ALIGN_INHERIT = 3 };
enum { SIZE_INHERIT = INT_MAX };
enum { WIDTH_FIT_CONTENT = INT_MAX, WIDTH_MAX_CONTENT = INT_MAX - 1, WIDTH_INHERIT = INT_MAX - 2, WIDTH_MIN_CONTENT = INT_MAX - 3 };
enum { SPACE_NORMAL, SPACE_PRE, SPACE_NOWRAP, SPACE_PRE_LINE, SPACE_INHERIT };
/* Parse the legacy blink token for validity without scheduling blinking. */
enum { DECORATION_BLINK = 8 };
static int ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static char *trim(char *s) {
    char *e;
    while (ws(*s))
        s++;
    e = s + strlen(s);
    while (e > s && ws(e[-1]))
        *--e = 0;
    return s;
}
static int ident(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
           c == '-';
}
static int ident_start(const char *s, size_t left) {
    if (!left || !ident(*s) || (*s >= '0' && *s <= '9'))
        return 0;
    if (*s == '-' && (left == 1 || (s[1] >= '0' && s[1] <= '9')))
        return 0;
    return 1;
}
static bool contains_var(const char *s) {
    const char *start = s; char quote = 0;
    for (; *s; ++s) {
        if (*s == '\\' && s[1]) { ++s; continue; }
        if (quote) { if (*s == quote) quote = 0; continue; }
        if (*s == '\'' || *s == '"') { quote = *s; continue; }
        if ((s == start || (!ident(s[-1]) && (unsigned char)s[-1] < 0x80)) &&
            tolower((unsigned char)s[0]) == 'v' && s[1] && s[2] && s[3] &&
            tolower((unsigned char)s[1]) == 'a' && tolower((unsigned char)s[2]) == 'r' && s[3] == '(')
            return true;
    }
    return false;
}
static int eq_ascii(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char x = (unsigned char)*a++, y = (unsigned char)*b++;
        if (tolower(x) != tolower(y))
            return 0;
    }
    return !*a && !*b;
}
static int css_word(const char **cursor, const char *word) {
    const char *p = *cursor, *w = word;
    while (*w && *p && tolower((unsigned char)*p) == (unsigned char)*w) {
        ++p;
        ++w;
    }
    if (*w || ident(*p))
        return 0;
    *cursor = p;
    return 1;
}
/* Replace comments without changing quoted strings or merging adjacent tokens.
 */
static void comments(char *s) {
    char quote = 0;
    size_t i = 0;
    while (s[i]) {
        if (quote) {
            if (s[i] == '\\' && s[i + 1]) {
                i += 2;
                continue;
            }
            if (s[i] == quote)
                quote = 0;
            i++;
        } else if (s[i] == '\\' && s[i + 1] && s[i + 1] != '\n' &&
                   s[i + 1] != '\r' && s[i + 1] != '\f') {
            i += 2;
        } else if (s[i] == '\'' || s[i] == '"') {
            quote = s[i++];
        } else if (s[i] == '/' && s[i + 1] == '*') {
            s[i++] = ' ';
            s[i++] = ' ';
            while (s[i] && !(s[i] == '*' && s[i + 1] == '/'))
                s[i++] = ' ';
            if (s[i]) {
                s[i++] = ' ';
                s[i++] = ' ';
            }
        } else
            i++;
    }
}
/* Comments disappear between tokens, without introducing whitespace. */
static size_t selector_comment_end(const char *s, size_t len, size_t i) {
    if (i + 1 >= len || s[i] != '/' || s[i + 1] != '*') return i;
    i += 2;
    while (i < len && !(s[i] == '*' && i + 1 < len && s[i + 1] == '/')) ++i;
    return i < len ? i + 2 : len;
}
static size_t selector_comments_end(const char *s, size_t len, size_t i) {
    for (;;) {
        size_t end = selector_comment_end(s, len, i);
        if (end == i) return i;
        i = end;
    }
}
static void selector_trivia(const char *s, size_t len, size_t *i, int *spaced) {
    while (*i < len) {
        if (ws(s[*i])) { if (spaced) *spaced = 1; ++*i; }
        else {
            size_t end = selector_comment_end(s, len, *i);
            if (end == *i) break;
            *i = end;
        }
    }
}
/* Find a delimiter outside strings and nested parentheses/brackets. */
static char *delimiter_mode(char *s, const char *ends, int selector_escapes) {
    int par = 0, bracket = 0, brace = 0;
    char q = 0;
    for (; *s; s++) {
        if (q) {
            if (*s == '\\' && s[1])
                s++;
            else if (*s == q)
                q = 0;
            continue;
        }
        if (selector_escapes && *s == '\\' && s[1] && s[1] != '\n' && s[1] != '\r' && s[1] != '\f') {
            ++s;
            continue;
        }
        if (!selector_escapes && *s == '\\' &&
            (s[1] == '\\' || (s[1] == '/' && s[2] == '*'))) {
            ++s;
            continue;
        }
        if (*s == '/' && s[1] == '*') {
            s += 2;
            while (*s && !(s[0] == '*' && s[1] == '/')) ++s;
            if (!*s) return s;
            ++s;
            continue;
        }
        if (*s == '\'' || *s == '"') {
            q = *s;
            continue;
        }
        if (!par && !bracket && !brace && strchr(ends, *s))
            return s;
        if (*s == '(')
            par++;
        else if (*s == ')' && par)
            par--;
        else if (*s == '[')
            bracket++;
        else if (*s == ']' && bracket)
            bracket--;
        else if (*s == '{')
            brace++;
        else if (*s == '}' && brace)
            brace--;
    }
    return s;
}
static char *delimiter(char *s, const char *ends) {
    return delimiter_mode(s, ends, 0);
}
static int hex(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}
/* Resolve on the existing integer grid, except for line-height which
 * carries thousandths of a CSS pixel through the cascade. Check limits on
 * the exact value first so rounding cannot admit an out-of-range token. */
static int absolute_value(const char *s, int minimum, int maximum, int scale, int *out) {
    int64_t num, den;
    if (!sb_css_absolute(&s, maximum, &num, &den) || *s || num < minimum * den) return 0;
    *out = (int)((num * scale + den / 2) / den);
    return 1;
}
static int length_value(const char *s, int percent, int *out) {
    if (*s == '+') ++s;
    if (absolute_value(s, 0, 32767, 1, out)) return 1;
    int n = 0;
    if (!isdigit((unsigned char)*s)) return 0;
    while (isdigit((unsigned char)*s)) {
        int digit = *s++ - '0';
        if (n > (1000 - digit) / 10) return 0;
        n = n * 10 + digit;
    }
    if (percent && !strcmp(s, "%")) *out = n ? -n : INT_MIN;
    else if (!*s && !n) *out = 0;
    else return 0;
    return 1;
}
/* Declaration-only tag: offsets represent signed whole percentages and never
 * overlap with relative length tags, auto, or inherit. */
enum { BOX_PERCENT = 0x40000000, BOX_PERCENT_OFFSET = 1000 };
static int box_percent(int raw) {
    return raw >= BOX_PERCENT && raw <= BOX_PERCENT + 2 * BOX_PERCENT_OFFSET;
}
static int percent_value(const char *s, int sign, int *out) {
    size_t len = strlen(s);
    int value;
    if (!len || s[len - 1] != '%' || !length_value(s, 1, &value)) return 0;
    value = value == INT_MIN ? 0 : -value;
    *out = BOX_PERCENT + BOX_PERCENT_OFFSET + sign * value;
    return 1;
}
/* Insets retain signed hundredths of a percent until layout. This tag is
 * distinct from auto/inherit, absolute lengths, and relative font units. */
enum { INSET_PERCENT_TAG = 0x41000000, INSET_PERCENT_OFFSET = 100000 };
static int percentage_hundredths_end(const char *s, const char **end, int *out) {
    int whole = 0, fraction = 0, places = 0, digits = 0;
    while (*s >= '0' && *s <= '9') {
        int d = *s++ - '0';
        if (whole > (1000 - d) / 10) return 0;
        whole = whole * 10 + d;
        digits = 1;
    }
    if (*s == '.') {
        ++s;
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') {
            int d = *s++ - '0';
            if (places < 2) { fraction = fraction * 10 + d; ++places; }
            else if (d) return 0;
            digits = 1;
        }
    }
    if (!digits || *s != '%') return 0;
    if (places == 1) fraction *= 10;
    if (whole == 1000 && fraction) return 0;
    *out = whole * 100 + fraction;
    *end = s + 1;
    return 1;
}
static int percentage_hundredths(const char *s, int *out) {
    const char *end;
    return percentage_hundredths_end(s, &end, out) && !*end;
}
static int nonnegative_percentage(const char *s, int *out) {
    bool negative = *s == '-';
    if (*s == '+' || *s == '-') ++s;
    int value;
    if (!percentage_hundredths(s, &value) || (negative && value)) return 0;
    *out = value;
    return 1;
}
/* Widths and flex bases share nonzero percent encodings but use distinct
 * zero-percent sentinels, since flex-basis also distinguishes zero pixels. */
static int width_percent_encoding(int hundredths, int zero) {
    return !hundredths ? zero : !(hundredths % 100) ? -(hundredths / 100) : -(1000 + hundredths);
}
static int inset_percent_value(const char *s, int sign, int *out) {
    int value;
    if (!percentage_hundredths(s, &value)) return 0;
    *out = INSET_PERCENT_TAG + INSET_PERCENT_OFFSET + sign * value;
    return 1;
}
static int inset_percent_tagged(int value) {
    return value >= INSET_PERCENT_TAG && value <= INSET_PERCENT_TAG + 2 * INSET_PERCENT_OFFSET;
}
static int border_width_value(const char *s, int *out) {
    if (eq_ascii(s, "thin")) *out = 1;
    else if (eq_ascii(s, "medium")) *out = 3;
    else if (eq_ascii(s, "thick")) *out = 5;
    else return length_value(s, 0, out);
    return 1;
}
static int border_style_value(const char *s, int *out) {
    if (eq_ascii(s, "solid")) *out = 1;
    else if (eq_ascii(s, "none") || eq_ascii(s, "hidden")) *out = 0;
    else return 0;
    return 1;
}
/* Nonnegative fixed-point factors: four fractional digits, followed by
 * optional zeroes, with the existing maximum of 32767. */
static int flex_factor_end(const char *s, const char **end, int *out) {
    bool negative = *s == '-';
    if (*s == '+' || *s == '-') ++s;
    int whole = 0, fraction = 0, places = 0, digits = 0;
    while (*s >= '0' && *s <= '9') {
        int digit = *s++ - '0';
        if (whole > (32767 - digit) / 10) return 0;
        whole = whole * 10 + digit;
        digits = 1;
    }
    if (*s == '.') {
        ++s;
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') {
            int digit = *s++ - '0';
            if (places < 4) { fraction = fraction * 10 + digit; ++places; }
            else if (digit) return 0;
            digits = 1;
        }
    }
    if (!digits || (whole == 32767 && fraction)) return 0;
    while (places < 4) { fraction *= 10; ++places; }
    int value = whole * SB_FLEX_ONE + fraction;
    if (negative && value) return 0;
    *out = value;
    *end = s;
    return 1;
}
/* Retain both parts of a reduced ratio in the declaration integer.
 * A negative pair also carries auto. Zero is auto, -1 means inherit. */
static int aspect_value(const char *s, int *out) {
    if (eq_ascii(s, "inherit")) { *out = -1; return 1; }
    if (eq_ascii(s, "auto") || eq_ascii(s, "initial") || eq_ascii(s, "unset")) {
        *out = 0;
        return 1;
    }
    bool automatic = css_word(&s, "auto");
    if (automatic && !ws(*s)) return 0;
    while (ws(*s)) ++s;
    int width, height = SB_FLEX_ONE;
    if (!flex_factor_end(s, &s, &width)) return 0;
    const char *end = s;
    while (ws(*s)) ++s;
    if (*s == '/') {
        ++s;
        while (ws(*s)) ++s;
        if (!flex_factor_end(s, &s, &height)) return 0;
        end = s;
        while (ws(*s)) ++s;
    }
    if (*s) {
        if (automatic || s == end || !eq_ascii(s, "auto")) return 0;
        automatic = true;
    }
    if (!width || !height) { *out = 0; return 1; }
    int a = width, b = height;
    while (b) { int next = a % b; a = b; b = next; }
    width /= a;
    height /= a;
    if (width > 32767 || height > 65535) return 0;
    int pair = (width << 16) | height;
    *out = automatic ? -pair : pair;
    return 1;
}

/* Reduce arithmetic to a number or a length plus a percentage. The
 * percentage remains unresolved until layout. Round only the final
 * coefficients to the engine's whole px and hundredths of a percent. */
typedef struct {
    double pixels, percent;
    bool scalar, has_percent;
} calc_value;
typedef struct { const char *s; int terms; } calc_parser;

static bool calc_bounded(calc_value v) {
    return v.pixels >= -1e9 && v.pixels <= 1e9 && v.percent >= -1e9 && v.percent <= 1e9;
}
static bool calc_sum(calc_parser *, int, calc_value *);

static bool calc_atom(calc_parser *p, int depth, calc_value *out) {
    const char *s = p->s;
    while (ws(*s)) ++s;
    if (*s == '(' || css_word(&s, "calc")) {
        if (*s != '(' || depth >= 32) return false;
        p->s = s + 1;
        return calc_sum(p, depth + 1, out);
    }
    if (++p->terms > 64) return false;
    int sign = 1;
    if (*s == '+' || *s == '-') {
        if (*s++ == '-') sign = -1;
        if (*s == '+' || *s == '-') return false;
    }
    int amount;
    int64_t numerator, denominator;
    if (percentage_hundredths_end(s, &s, &amount))
        *out = (calc_value){.percent = sign * amount, .has_percent = true};
    else if (sb_css_absolute(&s, 32767, &numerator, &denominator))
        *out = (calc_value){.pixels = (double)(sign * numerator) / (double)denominator};
    else if (flex_factor_end(s, &s, &amount))
        *out = (calc_value){.pixels = (double)(sign * amount) / SB_FLEX_ONE, .scalar = true};
    else return false;
    p->s = s;
    return true;
}

static bool calc_product(calc_parser *p, int depth, calc_value *out) {
    if (!calc_atom(p, depth, out)) return false;
    for (;;) {
        const char *s = p->s;
        while (ws(*s)) ++s;
        if (*s != '*' && *s != '/') return true;
        p->s = s + 1;
        calc_value right;
        if (!calc_atom(p, depth, &right)) return false;
        if (*s == '/') {
            if (!right.scalar || (right.pixels > -1e-9 && right.pixels < 1e-9)) return false;
            out->pixels /= right.pixels;
            out->percent /= right.pixels;
        } else {
            if (!out->scalar && !right.scalar) return false;
            if (!right.scalar) {
                calc_value swap = *out;
                *out = right;
                right = swap;
            }
            out->pixels *= right.pixels;
            out->percent *= right.pixels;
        }
        if (!calc_bounded(*out)) return false;
    }
}

static bool calc_sum(calc_parser *p, int depth, calc_value *out) {
    if (!calc_product(p, depth, out)) return false;
    for (;;) {
        const char *s = p->s;
        while (ws(*s)) ++s;
        if (*s == ')') { p->s = s + 1; return true; }
        if (s == p->s || (*s != '+' && *s != '-') || !ws(s[1])) return false;
        int sign = *s == '+' ? 1 : -1;
        p->s = s + 1;
        calc_value right;
        if (!calc_product(p, depth, &right) || out->scalar != right.scalar) return false;
        out->pixels += sign * right.pixels;
        out->percent += sign * right.percent;
        out->has_percent |= right.has_percent;
        if (!calc_bounded(*out)) return false;
    }
}

static int mixed_length(int percent, int pixels, int limit) {
    return -(SB_CALC_BASE + (percent + SB_CALC_PERCENT) * (2 * limit) + pixels + limit);
}
typedef enum { CALC_WIDTH, CALC_HEIGHT, CALC_INSET, CALC_SIGNED, CALC_NONNEGATIVE } calc_kind;
static int calc_size(const char *s, calc_kind kind, int *out) {
    bool signed_length = kind == CALC_INSET || kind == CALC_SIGNED;
    if (!css_word(&s, "calc") || *s != '(') return 0;
    calc_parser parser = {.s = s + 1};
    calc_value result;
    if (!calc_sum(&parser, 1, &result) || *parser.s || result.scalar ||
        result.percent < -SB_CALC_PERCENT || result.percent > SB_CALC_PERCENT ||
        result.pixels < -32767 || result.pixels > 32767) return 0;
    int percent = (int)(result.percent + (result.percent < 0 ? -0.5 : 0.5));
    int pixels = (int)(result.pixels + (result.pixels < 0 ? -0.5 : 0.5));
    /* A zero percentage is still indefinite in an auto-height parent,
     * even if it cancels out or is added to an absolute length. */
    if (!result.has_percent) {
        if (signed_length || pixels > 0) *out = pixels;
        else *out = kind == CALC_NONNEGATIVE ? 0 : INT_MIN;
    } else if (kind == CALC_INSET && !pixels) *out = INSET_PERCENT_TAG + INSET_PERCENT_OFFSET + percent;
    else if (!pixels && (kind == CALC_WIDTH || kind == CALC_HEIGHT)) {
        if (percent < 0) percent = 0;
        *out = kind == CALC_HEIGHT ? -(percent + 1) : width_percent_encoding(percent, INT_MIN);
    } else {
        int limit = signed_length ? SB_SIGNED_CALC_PX : SB_CALC_PX;
        if (pixels < -limit || pixels >= limit) return 0;
        *out = mixed_length(percent, pixels, limit);
    }
    return 1;
}
/* Preserve a fixed fractional gap without treating it as percentage-dependent. */
static int fixed_gap(double pixels) {
    if (pixels <= 0) return 0;
    int scaled = (int)(pixels * SB_GAP_SCALE + 0.5);
    if (scaled % SB_GAP_SCALE == 0) return scaled / SB_GAP_SCALE;
    return SB_GAP_FRACTION + scaled;
}
static int fixed_gap_calc(const char *s, int *out) {
    if (!css_word(&s, "calc") || *s != '(') return 0;
    calc_parser parser = {.s = s + 1};
    calc_value result;
    if (!calc_sum(&parser, 1, &result) || *parser.s || result.scalar ||
        result.has_percent || result.pixels < -32767 || result.pixels > 32767) return 0;
    *out = fixed_gap(result.pixels);
    return 1;
}
static int flex_factor(const char *s, int *out) {
    const char *end;
    return flex_factor_end(s, &end, out) && !*end;
}
static int flex_basis_value(const char *s, int *out) {
    if (eq_ascii(s, "content")) { *out = SB_FLEX_CONTENT; return 1; }
    if (eq_ascii(s, "auto")) { *out = 0; return 1; }
    int n;
    if (nonnegative_percentage(s, &n)) {
        *out = width_percent_encoding(n, INT_MIN + 1);
        return 1;
    }
    if (strchr(s, '%')) return 0;
    if (flex_factor(s, &n) && !n) { *out = INT_MIN; return 1; }
    if (*s == '-') {
        const char *zero = s + 1;
        int64_t numerator, denominator;
        if ((!strcmp(zero, "0")) ||
            (sb_css_absolute(&zero, 32767, &numerator, &denominator) && !*zero && !numerator)) {
            *out = INT_MIN; return 1;
        }
        return 0;
    }
    if (!length_value(s, 0, &n)) return 0;
    *out = n ? n : INT_MIN; /* positive pixels or zero pixels */
    return 1;
}
static int decoration_piece(const char *s) {
    if (eq_ascii(s, "underline")) return SB_UNDERLINE;
    if (eq_ascii(s, "overline")) return SB_OVERLINE;
    if (eq_ascii(s, "line-through")) return SB_LINE_THROUGH;
    if (eq_ascii(s, "blink")) return DECORATION_BLINK;
    if (eq_ascii(s, "none")) return -1;
    return 0;
}
static int decoration_line_value(const char *s, int *out) {
    int bits = 0, none = 0, count = 0;
    while (*s) {
        while (ws(*s)) ++s;
        if (!*s) break;
        char word[32];
        size_t n = 0;
        while (*s && !ws(*s)) {
            if (n + 1 == sizeof word) return 0;
            word[n++] = *s++;
        }
        word[n] = 0;
        int bit = decoration_piece(word);
        if (!bit || (bit < 0 && count) || (bit > 0 && (none || (bits & bit)))) return 0;
        if (bit < 0) none = 1;
        else bits |= bit;
        ++count;
    }
    if (!count) return 0;
    *out = bits & ~DECORATION_BLINK;
    return 1;
}
/* Relative sizes are encoded in hundredths so declarations remain
 * context-independent until the cascade is applied. */
enum {
    FONT_PERCENT = 0x10000000,
    FONT_EM = 0x20000000,
    FONT_REM = 0x30000000,
    FONT_UNIT_MASK = 0x30000000,
    FONT_VALUE_MASK = 0x0fffffff,
    FONT_MAX_FIXED = 100000000
};
/* Mixed signed lengths must stay distinct from negative em/rem values. */
_Static_assert(SB_CALC_BASE + (2 * SB_CALC_PERCENT + 1) * (2 * SB_SIGNED_CALC_PX) < FONT_EM,
               "mixed length overlaps font-relative lengths");
static bool signed_calc(int value) {
    return value <= -SB_CALC_BASE && value > -FONT_EM;
}
static int relative_value(const char *s, int allow_ch, int *out) {
    int whole = 0, fraction = 0, digits = 0, places = 0, unit;
    if (*s == '+')
        ++s;
    while (isdigit((unsigned char)*s)) {
        int digit = *s++ - '0';
        digits = 1;
        if (whole < FONT_MAX_FIXED / 100)
            whole = whole > (FONT_MAX_FIXED / 100 - digit) / 10 ? FONT_MAX_FIXED / 100
                                                                : whole * 10 + digit;
    }
    if (*s == '.') {
        ++s;
        while (isdigit((unsigned char)*s)) {
            int digit = *s++ - '0';
            digits = 1;
            if (places < 2)
                fraction = fraction * 10 + digit;
            ++places;
        }
        if (!places)
            return 0;
    }
    if (!digits)
        return 0;
    if (!strcmp(s, "%"))
        unit = FONT_PERCENT;
    else if (eq_ascii(s, "em"))
        unit = FONT_EM;
    else if (eq_ascii(s, "rem"))
        unit = FONT_REM;
    else if (allow_ch && eq_ascii(s, "ch"))
        unit = SB_WIDTH_CH;
    else
        return 0;
    if (places == 1)
        fraction *= 10;
    if (whole >= FONT_MAX_FIXED / 100)
        fraction = 0;
    *out = unit | (whole * 100 + fraction);
    return 1;
}
/* Indent keeps signed units until the winning font size is computed. */
enum { INDENT_PERCENT = 0x40000000, INDENT_INHERIT = INT_MIN };
static int indent_value(const char *s, int *out) {
    if ((*s == 'c' || *s == 'C') && calc_size(s, CALC_SIGNED, out)) return 1;
    if (eq_ascii(s, "inherit") || eq_ascii(s, "unset")) {
        *out = INDENT_INHERIT;
        return 1;
    }
    if (eq_ascii(s, "initial")) {
        *out = 0;
        return 1;
    }
    int sign = 1, n;
    if (*s == '+' || *s == '-') {
        if (*s == '-') sign = -1;
        ++s;
        if (*s == '+' || *s == '-') return 0;
    }
    if (relative_value(s, 0, &n) &&
        ((n & FONT_UNIT_MASK) == FONT_EM || (n & FONT_UNIT_MASK) == FONT_REM)) {
        *out = n * sign;
        return 1;
    }
    const char *p = s;
    int percent = 0;
    while (isdigit((unsigned char)*p)) {
        int digit = *p++ - '0';
        if (percent > (FONT_VALUE_MASK - digit) / 10) return 0;
        percent = percent * 10 + digit;
    }
    if (p != s && !strcmp(p, "%"))
        *out = (INDENT_PERCENT | percent) * sign;
    else {
        if (!length_value(s, 0, &n)) return 0;
        *out = n * sign;
    }
    return 1;
}
static int computed_font(int value, int parent, int root) {
    int unit = value & FONT_UNIT_MASK;
    int64_t scaled;
    if (!unit)
        return value;
    scaled = (int64_t)(value & FONT_VALUE_MASK) * (unit == FONT_REM ? root : parent);
    scaled = unit == FONT_PERCENT ? (scaled + 5000) / 10000 : (scaled + 50) / 100;
    return scaled < 8 ? 8 : scaled > 96 ? 96 : (int)scaled;
}
/* Keep specified units until the winning font-size is known. Values use
 * thousandths and fit below LINE_UNIT_MASK at the declared limits. */
enum {
    LINE_NORMAL = 0x10000000,
    LINE_INHERIT = 0x20000000,
    LINE_NUMBER = 0x30000000,
    LINE_PX = 0x40000000,
    LINE_PERCENT = 0x50000000,
    LINE_EM = 0x60000000,
    LINE_REM = 0x70000000,
    LINE_UNIT_MASK = 0x70000000,
    LINE_VALUE_MASK = 0x0fffffff
};
static int line_value(const char *s, int *out) {
    if (eq_ascii(s, "normal")) {
        *out = LINE_NORMAL;
        return 1;
    }
    if (eq_ascii(s, "inherit")) {
        *out = LINE_INHERIT;
        return 1;
    }
    if (*s == '+')
        ++s;
    int absolute;
    if (absolute_value(s, 0, 16384, 1000, &absolute)) {
        *out = LINE_PX | absolute;
        return 1;
    }
    int whole = 0, fraction = 0, digits = 0, places = 0;
    while (isdigit((unsigned char)*s)) {
        int digit = *s++ - '0';
        digits = 1;
        if (whole > (16384 - digit) / 10)
            return 0;
        whole = whole * 10 + digit;
    }
    if (*s == '.') {
        ++s;
        while (isdigit((unsigned char)*s)) {
            if (places == 3)
                return 0;
            fraction = fraction * 10 + (*s++ - '0');
            ++places;
            digits = 1;
        }
        if (!places)
            return 0;
    }
    if (!digits)
        return 0;
    while (places < 3) {
        fraction *= 10;
        ++places;
    }
    int fixed = whole * 1000 + fraction;
    int unit, limit;
    if (!*s) {
        unit = LINE_NUMBER;
        limit = 100000;
    } else if (!strcmp(s, "%")) {
        unit = LINE_PERCENT;
        limit = 10000000;
    } else if (eq_ascii(s, "em")) {
        unit = LINE_EM;
        limit = 100000;
    } else if (eq_ascii(s, "rem")) {
        unit = LINE_REM;
        limit = 100000;
    } else
        return 0;
    if (fixed > limit)
        return 0;
    *out = unit | fixed;
    return 1;
}
static void computed_line(sb_style *style, int raw, int root_font) {
    int unit = raw & LINE_UNIT_MASK;
    int fixed = raw & LINE_VALUE_MASK;
    if (unit == LINE_INHERIT)
        return;
    if (unit == LINE_NORMAL) {
        style->line_kind = SB_LINE_NORMAL;
        style->line_height = 0;
    } else if (unit == LINE_NUMBER) {
        style->line_kind = SB_LINE_NUMBER;
        style->line_height = fixed;
    } else {
        int64_t length = fixed;
        if (unit == LINE_PERCENT)
            length = (length * style->font_size + 50) / 100;
        else if (unit == LINE_EM)
            length *= style->font_size;
        else if (unit == LINE_REM)
            length *= root_font;
        style->line_kind = SB_LINE_LENGTH;
        style->line_height = (int)length;
    }
}

/* Retain fourteen decimal places after shifting the decimal point. Only
 * eighteen significant digits are needed before the channel saturates.
 * Avoid locale-dependent conversion and loops proportional to an exponent. */
#define COLOR_SCALE INT64_C(100000000000000)
static int color_number(const char **cursor, int64_t *out, int *percent) {
    const char *p = *cursor;
    int negative = 0, digits = 0, point = 0;
    int64_t n = 0, shift = 14;
    if (*p == '+' || *p == '-') negative = *p++ == '-';
    for (;;) {
        if (*p == '.' && !point) {
            ++p;
            if (*p < '0' || *p > '9') return 0;
            point = 1;
        }
        if (*p < '0' || *p > '9') break;
        digits = 1;
        if (n < INT64_C(100000000000000000)) {
            n = n * 10 + (*p - '0');
            if (point) --shift;
        } else if (!point) ++shift;
        ++p;
    }
    if (!digits) return 0;
    if (*p == 'e' || *p == 'E') {
        ++p;
        int sign = 1;
        if (*p == '+' || *p == '-') sign = *p++ == '-' ? -1 : 1;
        if (*p < '0' || *p > '9') return 0;
        int64_t exponent = 0;
        do {
            if (exponent < INT_MAX) exponent = exponent * 10 + (*p - '0');
            ++p;
        } while (*p >= '0' && *p <= '9');
        shift += sign * exponent;
    }
    while (n && shift < 0) { n /= 10; ++shift; }
    while (n && shift > 0 && n < 1000 * COLOR_SCALE) { n *= 10; --shift; }
    *percent = *p == '%';
    if (*percent) ++p;
    *out = negative ? -n : n;
    *cursor = p;
    return 1;
}

/* Paint color declarations carry transparency in the high byte until applied. */
static int paint_color_value(int rgb, int transparency) {
    int64_t packed = (int64_t)rgb + (int64_t)transparency * 0x1000000;
    return (int)(packed >= INT64_C(0x80000000) ? packed - INT64_C(0x100000000) : packed);
}
static int rgb_value(const char *s, int allow_transparency, int *out) {
    const char *p = s;
    if ((!css_word(&p, "rgb") && !css_word(&p, "rgba")) || *p++ != '(') return 0;
    int channels[3], comma = -1, first_percent = -1;
    for (int i = 0; i < 3; ++i) {
        while (ws(*p)) ++p;
        int64_t n; int percent;
        int missing = css_word(&p, "none");
        if (missing) { n = 0; percent = 0; }
        else if (!color_number(&p, &n, &percent)) return 0;
        if (missing && comma == 1) return 0;
        if (i == 0) first_percent = percent;
        if (comma == 1 && percent != first_percent) return 0;
        int64_t max = (percent ? 100 : 255) * COLOR_SCALE;
        if (n < 0) n = 0;
        if (n > max) n = max;
        channels[i] = percent ? (int)((n * 255 + 50 * COLOR_SCALE) / (100 * COLOR_SCALE))
                              : (int)((n + COLOR_SCALE / 2) / COLOR_SCALE);
        int spaced = 0;
        while (ws(*p)) { spaced = 1; ++p; }
        if (i < 2) {
            int next_comma = *p == ',';
            if (missing && next_comma) return 0;
            if (comma < 0) comma = next_comma;
            if (comma != next_comma || (!next_comma && !spaced)) return 0;
            if (next_comma) ++p;
        }
    }
    int rgb = (channels[0] << 16) | (channels[1] << 8) | channels[2];
    return sb_css_finish_color(p, comma, allow_transparency, rgb, out);
}

int sb_css_finish_color(const char *p, int comma, int allow_transparency, int rgb, int *out) {
    while (ws(*p)) ++p;
    int transparency = 0;
    if (*p == (comma ? ',' : '/')) {
        ++p;
        while (ws(*p)) ++p;
        int64_t alpha; int percent;
        if (!comma && css_word(&p, "none")) { alpha = 0; percent = 0; }
        else if (!color_number(&p, &alpha, &percent)) return 0;
        int64_t max = (percent ? 100 : 1) * COLOR_SCALE;
        if (!allow_transparency && alpha < max) return 0;
        if (alpha < 0) alpha = 0;
        if (alpha > max) alpha = max;
        transparency = 255 - (int)((alpha * 255 + max / 2) / max);
        while (ws(*p)) ++p;
    }
    if (*p++ != ')' || *p) return 0;
    *out = paint_color_value(rgb, transparency);
    return 1;
}

/* Keep keywords separate from the full signed integer domain. Saturate
 * oversized integers only after consuming the entire otherwise-valid token. */
static int z_index_value(const char *s, int *out, z_kind *kind) {
    if (eq_ascii(s, "auto") || eq_ascii(s, "initial") || eq_ascii(s, "unset")) {
        *out = 0; *kind = Z_AUTO; return 1;
    }
    if (eq_ascii(s, "inherit")) { *out = 0; *kind = Z_INHERIT; return 1; }
    bool negative = false;
    if (*s == '+' || *s == '-') negative = *s++ == '-';
    if (*s < '0' || *s > '9') return 0;
    uint64_t magnitude = 0, limit = (uint64_t)INT_MAX + (negative ? 1u : 0u);
    while (*s >= '0' && *s <= '9') {
        unsigned digit = (unsigned)(*s++ - '0');
        if (magnitude > (limit - digit) / 10) magnitude = limit;
        else magnitude = magnitude * 10 + digit;
    }
    if (*s) return 0;
    *out = negative ? (int)(-(int64_t)magnitude) : (int)magnitude;
    *kind = Z_NUMBER;
    return 1;
}
static int repeat_axis(const char **s) {
    if (css_word(s, "repeat")) return SB_TILE_REPEAT;
    if (css_word(s, "no-repeat")) return SB_TILE_ONCE;
    if (css_word(s, "space")) return SB_TILE_SPACE;
    if (css_word(s, "round")) return SB_TILE_ROUND;
    return -1;
}

static int repeat_style(const char *s, int *out) {
    if (eq_ascii(s, "repeat-x")) *out = SB_TILE_ONCE << 2;
    else if (eq_ascii(s, "repeat-y")) *out = SB_TILE_ONCE;
    else {
        int x = repeat_axis(&s);
        if (x < 0 || (*s && !ws(*s))) return 0;
        while (ws(*s)) ++s;
        int y = *s ? repeat_axis(&s) : x;
        if (y < 0 || *s) return 0;
        *out = x | (y << 2);
    }
    return 1;
}

/* CSS Display 3 accepts one outside and one inside keyword, in either
 * order. Legacy spellings and CSS-wide keywords must stand alone. */
static int display_value(const char *s, int *out) {
    if (eq_ascii(s, "none")) *out = SB_NONE;
    else if (eq_ascii(s, "inline-block")) *out = SB_INLINE_BLOCK;
    else if (eq_ascii(s, "inline-flex")) *out = DISPLAY_INLINE_FLEX;
    else if (eq_ascii(s, "inline-grid")) *out = DISPLAY_INLINE_GRID;
    else if (eq_ascii(s, "inherit")) *out = DISPLAY_INHERIT;
    else if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) *out = SB_INLINE;
    else {
        int outside = -1, inside = -1;
        do {
            if (outside < 0 && css_word(&s, "inline")) outside = SB_INLINE;
            else if (outside < 0 && css_word(&s, "block")) outside = SB_BLOCK;
            else if (inside < 0 && css_word(&s, "flow")) inside = SB_BLOCK;
            else if (inside < 0 && css_word(&s, "flow-root")) inside = DISPLAY_FLOW_ROOT;
            else if (inside < 0 && css_word(&s, "flex")) inside = DISPLAY_FLEX;
            else if (inside < 0 && css_word(&s, "grid")) inside = DISPLAY_GRID;
            else return 0;
            if (*s && !ws(*s)) return 0;
            while (ws(*s)) ++s;
        } while (*s);
        if (outside == SB_INLINE)
            *out = inside == DISPLAY_FLEX ? DISPLAY_INLINE_FLEX : inside == DISPLAY_GRID ? DISPLAY_INLINE_GRID :
                   inside == DISPLAY_FLOW_ROOT ? SB_INLINE_BLOCK : SB_INLINE;
        else *out = inside < 0 ? SB_BLOCK : inside;
    }
    return 1;
}

static int value(int prop, const char *s, int *out) {
    if (prop == FLEX_GROW || prop == FLEX_SHRINK) {
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) {
            *out = prop == FLEX_GROW ? 0 : SB_FLEX_ONE;
            return 1;
        }
        if (eq_ascii(s, "inherit")) { *out = -1; return 1; }
        return flex_factor(s, out);
    }
    if (prop == FLEX_BASIS) {
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) { *out = 0; return 1; }
        if (eq_ascii(s, "inherit")) { *out = INT_MAX; return 1; }
        return flex_basis_value(s, out);
    }
    if (prop == ORDER) {
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) { *out = 0; return 1; }
        bool negative = false;
        if (*s == '+' || *s == '-') negative = *s++ == '-';
        if (!isdigit((unsigned char)*s)) return 0;
        int64_t magnitude = 0, limit = (int64_t)INT_MAX + (negative ? 1 : 0);
        while (isdigit((unsigned char)*s)) {
            int digit = *s++ - '0';
            if (magnitude > (limit - digit) / 10) return 0;
            magnitude = magnitude * 10 + digit;
        }
        if (*s) return 0;
        *out = (int)(negative ? -magnitude : magnitude);
        return 1;
    }
    if (prop == FLOAT || prop == CLEAR) {
        if (eq_ascii(s, "none") || eq_ascii(s, "initial") || eq_ascii(s, "unset")) *out = SB_FLOAT_NONE;
        else if (eq_ascii(s, "left") || eq_ascii(s, "inline-start")) *out = SB_FLOAT_LEFT;
        else if (eq_ascii(s, "right") || eq_ascii(s, "inline-end")) *out = SB_FLOAT_RIGHT;
        else if (prop == CLEAR && eq_ascii(s, "both")) *out = SB_FLOAT_BOTH;
        else if (eq_ascii(s, "inherit")) *out = -1;
        else return 0;
        return 1;
    }
    if (prop == ALIGN_ITEMS || prop == ALIGN_SELF || prop == JUSTIFY_ITEMS || prop == JUSTIFY_SELF) {
        bool self = prop == ALIGN_SELF || prop == JUSTIFY_SELF;
        bool justify = prop == JUSTIFY_ITEMS || prop == JUSTIFY_SELF;
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset"))
            *out = self ? SB_ITEM_AUTO : SB_ITEM_STRETCH;
        else if (eq_ascii(s, "inherit")) *out = -1;
        else if (eq_ascii(s, "normal")) *out = SB_ITEM_STRETCH;
        else if (eq_ascii(s, "stretch")) *out = EXPLICIT_STRETCH;
        else if (eq_ascii(s, "flex-start")) *out = SB_ITEM_FLEX_START;
        else if (eq_ascii(s, "flex-end")) *out = SB_ITEM_FLEX_END;
        else if (eq_ascii(s, "start") || eq_ascii(s, "self-start") ||
                 (justify && eq_ascii(s, "left")))
            *out = SB_ITEM_START;
        else if (eq_ascii(s, "end") || eq_ascii(s, "self-end") ||
                 (justify && eq_ascii(s, "right")))
            *out = SB_ITEM_END;
        else if (eq_ascii(s, "center")) *out = SB_ITEM_CENTER;
        else if (self && eq_ascii(s, "auto")) *out = SB_ITEM_AUTO;
        else return 0;
        return 1;
    }
    if (prop == FLEX_DIRECTION || prop == FLEX_WRAP) {
        if (eq_ascii(s, "inherit")) *out = -1;
        else if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) *out = 0;
        else if (prop == FLEX_DIRECTION && eq_ascii(s, "row")) *out = 0;
        else if (prop == FLEX_DIRECTION && eq_ascii(s, "row-reverse")) *out = 1;
        else if (prop == FLEX_DIRECTION && eq_ascii(s, "column")) *out = 2;
        else if (prop == FLEX_DIRECTION && eq_ascii(s, "column-reverse")) *out = 3;
        else if (prop == FLEX_WRAP && eq_ascii(s, "nowrap")) *out = FLOW_NOWRAP;
        else if (prop == FLEX_WRAP && eq_ascii(s, "wrap")) *out = FLOW_WRAP;
        else if (prop == FLEX_WRAP && eq_ascii(s, "wrap-reverse")) *out = FLOW_WRAP_REVERSE;
        else return 0;
        return 1;
    }
    if (prop == JUSTIFY_CONTENT || prop == ALIGN_CONTENT) {
        if (eq_ascii(s, "normal") || eq_ascii(s, "stretch") || eq_ascii(s, "initial") ||
            eq_ascii(s, "unset")) *out = SB_JUSTIFY_STRETCH;
        else if (eq_ascii(s, "flex-start")) *out = SB_JUSTIFY_FLEX_START;
        else if (eq_ascii(s, "flex-end")) *out = SB_JUSTIFY_FLEX_END;
        else if (prop == JUSTIFY_CONTENT && eq_ascii(s, "left")) *out = SB_JUSTIFY_LEFT;
        else if (prop == JUSTIFY_CONTENT && eq_ascii(s, "right")) *out = SB_JUSTIFY_RIGHT;
        else if (eq_ascii(s, "start"))
            *out = SB_JUSTIFY_START;
        else if (eq_ascii(s, "end"))
            *out = SB_JUSTIFY_END;
        else if (eq_ascii(s, "center")) *out = SB_JUSTIFY_CENTER;
        else if (eq_ascii(s, "space-between")) *out = SB_JUSTIFY_BETWEEN;
        else if (eq_ascii(s, "space-around")) *out = SB_JUSTIFY_AROUND;
        else if (eq_ascii(s, "space-evenly")) *out = SB_JUSTIFY_EVENLY;
        else if (eq_ascii(s, "inherit")) *out = -1;
        else return 0;
        return 1;
    }
    if (prop == TEXT_INDENT) return indent_value(s, out);
    if (prop == VERTICAL_ALIGN) {
        if (eq_ascii(s, "baseline") || eq_ascii(s, "initial") || eq_ascii(s, "unset"))
            *out = SB_VALIGN_BASELINE;
        else if (eq_ascii(s, "inherit")) *out = -1;
        else if (eq_ascii(s, "top")) *out = SB_VALIGN_TOP;
        else if (eq_ascii(s, "bottom")) *out = SB_VALIGN_BOTTOM;
        else if (eq_ascii(s, "text-top")) *out = SB_VALIGN_TEXT_TOP;
        else if (eq_ascii(s, "text-bottom")) *out = SB_VALIGN_TEXT_BOTTOM;
        else if (eq_ascii(s, "middle")) *out = SB_VALIGN_MIDDLE;
        else {
            int sign = *s == '-' ? -1 : 1, amount;
            if (*s == '-' || *s == '+') ++s;
            if (*s == '-' || *s == '+' || !line_value(s, &amount)) return 0;
            int unit = amount & LINE_UNIT_MASK, fixed = amount & LINE_VALUE_MASK;
            if (unit == LINE_NUMBER && !fixed) *out = SB_VALIGN_BASELINE;
            else if (unit < LINE_PX || (fixed + 5) / 10 > 524287) return 0;
            else *out = sign * amount;
        }
        return 1;
    }
    if (prop == TEXT_ALIGN_LAST) {
        if (eq_ascii(s, "auto") || eq_ascii(s, "initial")) *out = SB_ALIGN_AUTO;
        else if (eq_ascii(s, "left") || eq_ascii(s, "start")) *out = SB_ALIGN_LEFT;
        else if (eq_ascii(s, "right") || eq_ascii(s, "end")) *out = SB_ALIGN_RIGHT;
        else if (eq_ascii(s, "center")) *out = SB_ALIGN_CENTER;
        else if (eq_ascii(s, "inherit") || eq_ascii(s, "unset")) *out = -1;
        else return 0;
        return 1;
    }
    if (prop == DECORATION_LINE) return decoration_line_value(s, out);
    if (prop == DECORATION_COLOR) return value(COLOR, s, out);
    if (prop == BACKGROUND_REPEAT) {
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) *out = 0;
        else if (eq_ascii(s, "inherit")) *out = -1;
        else return repeat_style(s, out);
        return 1;
    }
    if (prop == BACKGROUND_CLIP || prop == BACKGROUND_ORIGIN) {
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset"))
            *out = prop == BACKGROUND_ORIGIN ? SB_BACKGROUND_PADDING : SB_BACKGROUND_BORDER;
        else if (eq_ascii(s, "border-box")) *out = SB_BACKGROUND_BORDER;
        else if (eq_ascii(s, "padding-box")) *out = SB_BACKGROUND_PADDING;
        else if (eq_ascii(s, "content-box")) *out = SB_BACKGROUND_CONTENT;
        else if (eq_ascii(s, "inherit")) *out = -1;
        else return 0;
        return 1;
    }
    if (prop == BORDER) return border_width_value(s, out);
    if (prop == BORDER_STYLE) return border_style_value(s, out);
    if (prop == COLOR || prop == BACKGROUND || prop == BORDER_COLOR) {
        if (sb_css_named_color(s, out)) return 1;
        if (prop != COLOR && eq_ascii(s, "transparent")) {
            *out = paint_color_value(0, 255);
            return 1;
        }
        if (rgb_value(s, prop != COLOR, out) || sb_css_hue(s, prop != COLOR, out)) return 1;
        int n = 0;
        size_t length = strlen(s);
        if ((length != 4 && length != 5 && length != 7 && length != 9) || *s != '#')
            return 0;
        int alpha = 255;
        if (length == 5) {
            int h = hex(s[4]);
            if (h < 0) return 0;
            alpha = h * 17;
        } else if (length == 9) {
            int hi = hex(s[7]), lo = hex(s[8]);
            if (hi < 0 || lo < 0) return 0;
            alpha = hi * 16 + lo;
        }
        if (prop == COLOR && alpha != 255) return 0;
        size_t rgb_length = length <= 5 ? 4 : 7;
        for (size_t i = 1; i < rgb_length; ++i) {
            int h = hex(s[i]);
            if (h < 0)
                return 0;
            n = rgb_length == 4 ? n * 256 + h * 17 : n * 16 + h;
        }
        *out = paint_color_value(n, 255 - alpha);
        return 1;
    }
    if (prop == DISPLAY) return display_value(s, out);
    if (prop == VISIBILITY) {
        if (eq_ascii(s, "visible") || eq_ascii(s, "initial")) *out = 0;
        else if (eq_ascii(s, "hidden")) *out = 1;
        else if (eq_ascii(s, "inherit") || eq_ascii(s, "unset")) *out = -1;
        else return 0;
        return 1;
    }
    if (prop == WHITESPACE) {
        if (eq_ascii(s, "pre"))
            *out = SPACE_PRE;
        else if (eq_ascii(s, "nowrap"))
            *out = SPACE_NOWRAP;
        else if (eq_ascii(s, "pre-line"))
            *out = SPACE_PRE_LINE;
        else if (eq_ascii(s, "normal") || eq_ascii(s, "initial"))
            *out = SPACE_NORMAL;
        else if (eq_ascii(s, "inherit") || eq_ascii(s, "unset"))
            *out = SPACE_INHERIT;
        else
            return 0;
        return 1;
    }
    if (prop == OVERFLOW_WRAP) {
        if (eq_ascii(s, "normal"))
            *out = 0;
        else if (eq_ascii(s, "anywhere") || eq_ascii(s, "break-word"))
            *out = 1;
        else if (eq_ascii(s, "inherit"))
            *out = 2;
        else
            return 0;
        return 1;
    }
    if (prop == TEXT_ALIGN) {
        if (eq_ascii(s, "left") || eq_ascii(s, "start") || eq_ascii(s, "initial"))
            *out = SB_ALIGN_LEFT;
        else if (eq_ascii(s, "center"))
            *out = SB_ALIGN_CENTER;
        else if (eq_ascii(s, "right") || eq_ascii(s, "end"))
            *out = SB_ALIGN_RIGHT;
        else if (eq_ascii(s, "inherit") || eq_ascii(s, "unset"))
            *out = ALIGN_INHERIT;
        else
            return 0;
        return 1;
    }
    if (prop == ASPECT_RATIO) return aspect_value(s, out);
    if (prop == BOX_SIZING) {
        if (eq_ascii(s, "border-box"))
            *out = 1;
        else if (eq_ascii(s, "content-box"))
            *out = 0;
        else
            return 0;
        return 1;
    }
    if (prop == OVERFLOW) {
        if (eq_ascii(s, "visible") || eq_ascii(s, "initial") || eq_ascii(s, "unset")) {
            *out = 0;
            return 1;
        }
        if (eq_ascii(s, "inherit")) { *out = -1; return 1; }
        if (eq_ascii(s, "clip")) *out = 2;
        /* For the initial viewport, hidden, auto and scroll all clip and
         * make the automatic minimum zero. No nested scrolling UI yet. */
        else if (eq_ascii(s, "hidden") || eq_ascii(s, "auto") || eq_ascii(s, "scroll")) *out = 1;
        else return 0;
        return 1;
    }
    if (prop == OBJECT_FIT) {
        if (eq_ascii(s, "fill"))
            *out = SB_FIT_FILL;
        else if (eq_ascii(s, "contain"))
            *out = SB_FIT_CONTAIN;
        else if (eq_ascii(s, "cover"))
            *out = SB_FIT_COVER;
        else if (eq_ascii(s, "none"))
            *out = SB_FIT_NONE;
        else if (eq_ascii(s, "scale-down"))
            *out = SB_FIT_SCALE_DOWN;
        else
            return 0;
        return 1;
    }
    if (prop == POSITION) {
        if (eq_ascii(s, "static"))
            *out = SB_STATIC;
        else if (eq_ascii(s, "relative"))
            *out = SB_RELATIVE;
        else if (eq_ascii(s, "absolute"))
            *out = SB_ABSOLUTE;
        else
            return 0;
        return 1;
    }
    if (prop >= INSET_TOP && prop <= INSET_LEFT) {
        if ((*s == 'c' || *s == 'C') && calc_size(s, CALC_INSET, out)) return 1;
        if (eq_ascii(s, "auto") || eq_ascii(s, "initial") || eq_ascii(s, "unset")) {
            *out = INT_MIN; return 1;
        }
        if (eq_ascii(s, "inherit")) { *out = INT_MIN + 1; return 1; }
        int sign = 1, n = 0;
        if (*s == '+' || *s == '-') {
            if (*s == '-') sign = -1;
            ++s;
            if (*s == '+' || *s == '-') return 0;
        }
        if (inset_percent_value(s, sign, out)) return 1;
        if (relative_value(s, 0, &n) &&
            ((n & FONT_UNIT_MASK) == FONT_EM || (n & FONT_UNIT_MASK) == FONT_REM)) {
            *out = n * sign;
            return 1;
        }
        if (!length_value(s, 0, &n)) return 0;
        *out = n * sign;
        return 1;
    }
    if (prop == HEIGHT || prop == MIN_HEIGHT || prop == MAX_HEIGHT) {
        if (eq_ascii(s, "inherit")) { *out = SIZE_INHERIT; return 1; }
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset") ||
            (prop != MAX_HEIGHT && eq_ascii(s, "auto")) ||
            (prop == MAX_HEIGHT && eq_ascii(s, "none"))) {
            *out = 0; return 1;
        }
    }
    if (prop == WIDTH || prop == MIN_WIDTH || prop == MAX_WIDTH ||
        prop == HEIGHT || prop == MIN_HEIGHT || prop == MAX_HEIGHT) {
        bool vertical = prop == HEIGHT || prop == MIN_HEIGHT || prop == MAX_HEIGHT;
        if ((*s == 'c' || *s == 'C') && calc_size(s, vertical ? CALC_HEIGHT : CALC_WIDTH, out)) return 1;
        int hundredths;
        if (nonnegative_percentage(s, &hundredths)) {
            if (vertical) *out = -(hundredths + 1);
            else
                *out = width_percent_encoding(hundredths, INT_MIN);
            return 1;
        }
        /* Invalid percent tokens must not reach the whole-percent fallback. */
        if (strchr(s, '%')) return 0;
    }
    if (prop == MIN_WIDTH && eq_ascii(s, "inherit")) {
        *out = SIZE_INHERIT;
        return 1;
    }
    if (prop == MAX_WIDTH && eq_ascii(s, "inherit")) { *out = SIZE_INHERIT; return 1; }
    if (prop == WIDTH && eq_ascii(s, "inherit")) { *out = WIDTH_INHERIT; return 1; }
    if (prop == WIDTH && (eq_ascii(s, "fit-content") || eq_ascii(s, "max-content") ||
                          eq_ascii(s, "min-content"))) {
        *out = eq_ascii(s, "fit-content") ? WIDTH_FIT_CONTENT :
               eq_ascii(s, "max-content") ? WIDTH_MAX_CONTENT : WIDTH_MIN_CONTENT;
        return 1;
    }
    if ((prop == WIDTH && (eq_ascii(s, "initial") || eq_ascii(s, "unset"))) ||
        ((prop == WIDTH || prop == MIN_WIDTH) && eq_ascii(s, "auto")) ||
        (prop == MIN_WIDTH && (eq_ascii(s, "initial") || eq_ascii(s, "unset"))) ||
        (prop == MAX_WIDTH && (eq_ascii(s, "none") || eq_ascii(s, "initial") || eq_ascii(s, "unset")))) {
        *out = 0;
        return 1;
    }
    if (prop == ROW_GAP || prop == COLUMN_GAP) {
        if ((*s == 'c' || *s == 'C') &&
            (fixed_gap_calc(s, out) || calc_size(s, CALC_NONNEGATIVE, out))) return 1;
        if (eq_ascii(s, "inherit")) { *out = INT_MIN; return 1; }
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset") || eq_ascii(s, "normal")) {
            *out = 0; return 1;
        }
        if (*s == '-' || *s == '+') {
            /* A signed zero is valid, but a tiny negative is still invalid
             * even if the fixed-point representation would round it to 0. */
            bool negative = *s++ == '-', digit = false, zero = true;
            const char *p = s;
            while (isdigit((unsigned char)*p)) {
                digit = true;
                if (*p++ != '0') zero = false;
            }
            if (*p == '.') {
                ++p;
                if (!isdigit((unsigned char)*p)) return 0;
                while (isdigit((unsigned char)*p)) {
                    digit = true;
                    if (*p++ != '0') zero = false;
                }
            }
            if (!digit || (negative && !zero)) return 0;
            if (zero && !*p) { *out = 0; return 1; }
            if (zero && *p == '%' && !p[1]) {
                *out = BOX_PERCENT + BOX_PERCENT_OFFSET;
                return 1;
            }
        }
        if (*s == '+' || *s == '-') return 0;
        int n;
        if (percent_value(s, 1, out)) return 1;
        if (relative_value(s, 0, &n) &&
            ((n & FONT_UNIT_MASK) == FONT_EM || (n & FONT_UNIT_MASK) == FONT_REM)) {
            *out = n; return 1;
        }
        int64_t num, den;
        const char *end = s;
        if (sb_css_absolute(&end, 32767, &num, &den) && !*end) {
            int64_t fixed = (num * SB_GAP_SCALE + den / 2) / den;
            *out = fixed % SB_GAP_SCALE == 0 ? (int)(fixed / SB_GAP_SCALE)
                                              : SB_GAP_FRACTION + (int)fixed;
            return 1;
        }
        return length_value(s, 0, out);
    }
    if (prop >= MARGIN_TOP && prop <= MARGIN_LEFT) {
        if ((*s == 'c' || *s == 'C') && calc_size(s, CALC_SIGNED, out)) return 1;
        if (eq_ascii(s, "auto")) { *out = SB_MARGIN_AUTO; return 1; }
        if (eq_ascii(s, "inherit")) { *out = INT_MIN + 1; return 1; }
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) { *out = 0; return 1; }
        int sign = 1, n;
        if (*s == '+' || *s == '-') {
            if (*s == '-') sign = -1;
            ++s;
            if (*s == '+' || *s == '-') return 0;
        }
        if (percent_value(s, sign, out)) return 1;
        if (relative_value(s, 0, &n) &&
            ((n & FONT_UNIT_MASK) == FONT_EM || (n & FONT_UNIT_MASK) == FONT_REM)) {
            *out = sign * n;
            return 1;
        }
        if (!length_value(s, 0, &n)) return 0;
        *out = sign * n;
        return 1;
    }
    if (prop >= PADDING_TOP && prop <= PADDING_LEFT) {
        if ((*s == 'c' || *s == 'C') && calc_size(s, CALC_NONNEGATIVE, out)) return 1;
        if (eq_ascii(s, "inherit")) { *out = SIZE_INHERIT; return 1; }
        if (eq_ascii(s, "initial") || eq_ascii(s, "unset")) { *out = 0; return 1; }
    }
    if ((prop == WIDTH || prop == MIN_WIDTH || prop == MAX_WIDTH ||
         prop == HEIGHT || prop == MIN_HEIGHT || prop == MAX_HEIGHT ||
         (prop >= PADDING_TOP && prop <= PADDING_LEFT))) {
        int relative;
        if (relative_value(s, prop == WIDTH || prop == MIN_WIDTH || prop == MAX_WIDTH, &relative) &&
            ((relative & FONT_UNIT_MASK) == FONT_EM ||
             (relative & FONT_UNIT_MASK) == FONT_REM || (relative & SB_WIDTH_CH))) {
            *out = (relative == SB_WIDTH_CH) ? INT_MIN : relative;
            return 1;
        }
    }
    if (prop == FONT_SIZE)
        return absolute_value(*s == '+' ? s + 1 : s, 8, 96, 1, out) || relative_value(s, 0, out);
    if (prop == LINE_HEIGHT)
        return line_value(s, out);
    if (!length_value(s, prop == WIDTH || prop == MIN_WIDTH || prop == MAX_WIDTH ||
                         (prop >= PADDING_TOP && prop <= PADDING_LEFT), out))
        return 0;
    if ((prop == WIDTH || prop == MIN_WIDTH || prop == MAX_WIDTH ||
         prop == HEIGHT || prop == MIN_HEIGHT || prop == MAX_HEIGHT) && *out == 0)
        *out = INT_MIN;
    return 1;
}
static int property(const char *s) {
    static const struct {
        const char *name;
        int prop;
    } names[] = {{"all", ALL_SHORTHAND},
                 {"color", COLOR},
                 {"background-color", BACKGROUND},
                 {"background-image", BACKGROUND_IMAGE},
                 {"background", BACKGROUND_SHORTHAND},
                 {"background-clip", BACKGROUND_CLIP},
                 {"background-origin", BACKGROUND_ORIGIN},
                 {"background-position", BACKGROUND_POSITION},
                 {"background-size", BACKGROUND_SIZE},
                 {"background-repeat", BACKGROUND_REPEAT},
                 {"display", DISPLAY},
                 {"gap", GAP_SHORTHAND},
                 {"row-gap", ROW_GAP},
                 {"column-gap", COLUMN_GAP},
                 {"grid-template", GRID_TEMPLATE_SHORTHAND},
                 {"grid", GRID_SHORTHAND},
                 {"grid-template-columns", GRID_COLUMNS},
                 {"grid-template-rows", GRID_ROWS},
                 {"grid-auto-rows", GRID_AUTO_ROWS},
                 {"grid-auto-columns", GRID_AUTO_COLUMN},
                 {"grid-auto-flow", GRID_AUTO_FLOW},
                 {"grid-row-start", GRID_ROW_START},
                 {"grid-row-end", GRID_ROW_END},
                 {"grid-column-start", GRID_COLUMN_START},
                 {"grid-column-end", GRID_COLUMN_END},
                 {"grid-row", GRID_ROW_SHORTHAND},
                 {"grid-column", GRID_COLUMN_SHORTHAND},
                 {"grid-area", GRID_AREA_SHORTHAND},
                 {"flex", FLEX_SHORTHAND},
                 {"flex-grow", FLEX_GROW},
                 {"flex-shrink", FLEX_SHRINK},
                 {"flex-basis", FLEX_BASIS},
                 {"order", ORDER},
                 {"flex-direction", FLEX_DIRECTION},
                 {"flex-wrap", FLEX_WRAP},
                 {"flex-flow", FLEX_FLOW},
                 {"justify-content", JUSTIFY_CONTENT},
                 {"align-content", ALIGN_CONTENT},
                 {"align-items", ALIGN_ITEMS},
                 {"align-self", ALIGN_SELF},
                 {"justify-items", JUSTIFY_ITEMS},
                 {"justify-self", JUSTIFY_SELF},
                 {"place-items", PLACE_ITEMS},
                 {"place-self", PLACE_SELF},
                 {"place-content", PLACE_CONTENT},
                 {"padding", PADDING_SHORTHAND},
                 {"padding-inline", PADDING_INLINE_SHORTHAND},
                 {"padding-block", PADDING_BLOCK_SHORTHAND},
                 {"padding-inline-start", PADDING_LEFT},
                 {"padding-inline-end", PADDING_RIGHT},
                 {"padding-block-start", PADDING_TOP},
                 {"padding-block-end", PADDING_BOTTOM},
                 {"padding-top", PADDING_TOP},
                 {"padding-right", PADDING_RIGHT},
                 {"padding-bottom", PADDING_BOTTOM},
                 {"padding-left", PADDING_LEFT},
                 {"font-size", FONT_SIZE}, {"font", FONT_SHORTHAND},
                 {"line-height", LINE_HEIGHT},
                 {"visibility", VISIBILITY},
                 {"white-space", WHITESPACE},
                 {"overflow-wrap", OVERFLOW_WRAP},
                 {"word-wrap", OVERFLOW_WRAP},
                 {"text-align", TEXT_ALIGN},
                 {"text-align-last", TEXT_ALIGN_LAST},
                 {"vertical-align", VERTICAL_ALIGN},
                 {"text-indent", TEXT_INDENT},
                 /* The supported horizontal writing mode maps logical and
                  * physical sizes to the same cascade slots. */
                 {"inline-size", WIDTH},
                 {"min-inline-size", MIN_WIDTH},
                 {"max-inline-size", MAX_WIDTH},
                 {"block-size", HEIGHT},
                 {"min-block-size", MIN_HEIGHT},
                 {"max-block-size", MAX_HEIGHT},
                 {"width", WIDTH},
                 {"min-width", MIN_WIDTH},
                 {"max-width", MAX_WIDTH},
                 {"height", HEIGHT},
                 {"min-height", MIN_HEIGHT},
                 {"max-height", MAX_HEIGHT},
                 {"overflow", OVERFLOW},
                 {"object-fit", OBJECT_FIT},
                 {"object-position", OBJECT_POSITION},
                 {"position", POSITION},
                 {"float", FLOAT},
                 {"clear", CLEAR},
                 {"inset", INSET_SHORTHAND},
                 {"inset-inline", INSET_INLINE_SHORTHAND},
                 {"inset-block", INSET_BLOCK_SHORTHAND},
                 {"inset-inline-start", INSET_LEFT},
                 {"inset-inline-end", INSET_RIGHT},
                 {"inset-block-start", INSET_TOP},
                 {"inset-block-end", INSET_BOTTOM},
                 {"top", INSET_TOP},
                 {"right", INSET_RIGHT},
                 {"bottom", INSET_BOTTOM},
                 {"left", INSET_LEFT},
                 {"z-index", Z_INDEX},
                 {"margin", MARGIN_SHORTHAND},
                 /* Flow-relative edges map to horizontal LTR in the current
                  * layout model, which does not yet support direction or vertical writing. */
                 {"margin-inline", MARGIN_INLINE_SHORTHAND},
                 {"margin-block", MARGIN_BLOCK_SHORTHAND},
                 {"margin-inline-start", MARGIN_LEFT},
                 {"margin-inline-end", MARGIN_RIGHT},
                 {"margin-block-start", MARGIN_TOP},
                 {"margin-block-end", MARGIN_BOTTOM},
                 {"margin-top", MARGIN_TOP},
                 {"margin-right", MARGIN_RIGHT},
                 {"margin-bottom", MARGIN_BOTTOM},
                 {"margin-left", MARGIN_LEFT},
                 {"box-sizing", BOX_SIZING}, {"aspect-ratio", ASPECT_RATIO},
                 {"border", BORDER_SHORTHAND},
                 {"border-width", BORDER_WIDTH_ALL},
                 {"border-style", BORDER_STYLE_ALL},
                 {"border-color", BORDER_COLOR_ALL},
                 /* Logical borders follow the supported horizontal LTR flow. */
                 {"border-block-start-width", BORDER},
                 {"border-block-start-style", BORDER_STYLE},
                 {"border-block-start-color", BORDER_COLOR},
                 {"border-inline-end-width", BORDER_RIGHT_WIDTH},
                 {"border-inline-end-style", BORDER_RIGHT_STYLE},
                 {"border-inline-end-color", BORDER_RIGHT_COLOR},
                 {"border-block-end-width", BORDER_BOTTOM_WIDTH},
                 {"border-block-end-style", BORDER_BOTTOM_STYLE},
                 {"border-block-end-color", BORDER_BOTTOM_COLOR},
                 {"border-inline-start-width", BORDER_LEFT_WIDTH},
                 {"border-inline-start-style", BORDER_LEFT_STYLE},
                 {"border-inline-start-color", BORDER_LEFT_COLOR},
                 {"border-block-start", BORDER_TOP},
                 {"border-inline-end", BORDER_RIGHT},
                 {"border-block-end", BORDER_BOTTOM},
                 {"border-inline-start", BORDER_LEFT},
                 {"border-inline-width", BORDER_INLINE_WIDTH},
                 {"border-block-width", BORDER_BLOCK_WIDTH},
                 {"border-inline-style", BORDER_INLINE_STYLE},
                 {"border-block-style", BORDER_BLOCK_STYLE},
                 {"border-inline-color", BORDER_INLINE_COLOR},
                 {"border-block-color", BORDER_BLOCK_COLOR},
                 {"border-inline", BORDER_INLINE},
                 {"border-block", BORDER_BLOCK},
                 {"border-top", BORDER_TOP},
                 {"border-top-width", BORDER},
                 {"border-top-style", BORDER_STYLE},
                 {"border-top-color", BORDER_COLOR},
                 {"border-right", BORDER_RIGHT},
                 {"border-right-width", BORDER_RIGHT_WIDTH},
                 {"border-right-style", BORDER_RIGHT_STYLE},
                 {"border-right-color", BORDER_RIGHT_COLOR},
                 {"border-bottom", BORDER_BOTTOM},
                 {"border-bottom-width", BORDER_BOTTOM_WIDTH},
                 {"border-bottom-style", BORDER_BOTTOM_STYLE},
                 {"border-bottom-color", BORDER_BOTTOM_COLOR},
                 {"border-left", BORDER_LEFT},
                 {"border-left-width", BORDER_LEFT_WIDTH},
                 {"border-left-style", BORDER_LEFT_STYLE},
                 {"border-left-color", BORDER_LEFT_COLOR},
                 {"text-decoration", DECORATION_SHORTHAND},
                 {"text-decoration-line", DECORATION_LINE},
                 {"text-decoration-color", DECORATION_COLOR}};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (eq_ascii(s, names[i].name))
            return names[i].prop;
    return -1;
}
/* Directions wrap in hundredths of a degree. Angular color stops keep
 * signed thousandths of a degree, including stops outside a full turn. */
static int gradient_angle(const char *s, bool stop, int *out) {
    int negative = 0, digits = 0, fractional = 0;
    int64_t whole = 0, fraction = 0, scale = 1000000000;
    if (*s == '+' || *s == '-') negative = *s++ == '-';
    while (*s >= '0' && *s <= '9') {
        if (whole > 1000000) return 0;
        whole = whole * 10 + (*s++ - '0');
        digits = 1;
    }
    if (*s == '.') {
        ++s;
        if (*s < '0' || *s > '9') return 0;
        while (*s >= '0' && *s <= '9') {
            int d = *s++ - '0';
            if (fractional < 9) { fraction = fraction * 10 + d; ++fractional; }
            digits = 1;
        }
    }
    if (!digits || whole > 1000000) return 0;
    while (fractional++ < 9) fraction *= 10;
    int64_t angle = whole * scale + fraction, period;
    if (eq_ascii(s, "deg")) period = 360 * scale;
    else if (eq_ascii(s, "grad")) period = 400 * scale;
    else if (eq_ascii(s, "turn")) period = scale;
    else if (eq_ascii(s, "rad")) {
        int64_t units = (int64_t)(angle * ((stop ? 180000.0 : 18000.0) /
                                          (3.14159265358979323846 * scale)) + 0.5);
        if (stop && units > INT32_MAX) return 0;
        if (negative) units = -units;
        *out = stop ? (int)units : (int)(units % 36000 + 36000) % 36000;
        return 1;
    } else if (!*s && !angle) period = scale;
    else return 0;
    if (stop) {
        int64_t units = angle / period * 360000 + ((angle % period) * 360000 + period/2) / period;
        if (units > INT32_MAX) return 0;
        *out = (int)(negative ? -units : units);
    } else {
        int units = (int)(((angle % period) * 36000 + period / 2) / period);
        *out = (negative ? 36000 - units : units) % 36000;
    }
    return 1;
}

static int shorthand_tokens(char *v, char **tokens, int capacity);
/* A turn is a known percentage basis, so angle and percentage terms can
 * be compared immediately. Bound nesting independently of stop count. */
static bool angular_position(char *s, int32_t *out, int depth) {
    if (depth > 8) return false;
    int percent;
    if (percentage_hundredths(s + (*s == '-' || *s == '+'), &percent)) {
        *out = (*s == '-' ? -36 : 36) * percent;
        return true;
    }
    if (gradient_angle(s, true, out)) {
        /* The unitless zero exception does not extend into math functions. */
        char last = s[strlen(s)-1];
        return !depth || last < '0' || last > '9';
    }
    const char *func = s;
    bool calc = css_word(&func, "calc");
    bool minimum = !calc && css_word(&func, "min");
    bool maximum = !calc && !minimum && css_word(&func, "max");
    bool clamp = !calc && !minimum && !maximum && css_word(&func, "clamp");
    if ((!calc && !minimum && !maximum && !clamp) || *func != '(') return false;
    size_t length = strlen(s);
    if (s[length-1] != ')') return false;
    s[length-1] = 0;
    char *rest = s + (func-s) + 1;
    if (calc) {
        char *parts[15];
        int count = shorthand_tokens(rest, parts, 15);
        if (!(count & 1)) return false;
        int64_t total = 0;
        for (int i = 0; i < count; i += 2) {
            int32_t term;
            if (!angular_position(parts[i], &term, depth+1)) return false;
            if (!i || !strcmp(parts[i-1], "+")) total += term;
            else if (!strcmp(parts[i-1], "-")) total -= term;
            else return false;
        }
        if (total <= INT32_MIN || total > INT32_MAX) return false;
        *out = (int32_t)total;
        return true;
    }
    int count = 0;
    int32_t values[12];
    for (;;) {
        if (count == 12) return false;
        char *end = delimiter(rest, ",");
        bool last = !*end;
        *end = 0;
        if (!angular_position(trim(rest), &values[count], depth+1)) return false;
        ++count;
        if (last) break;
        rest = end+1;
    }
    if (clamp) {
        if (count != 3) return false;
        int32_t preferred = values[1] < values[2] ? values[1] : values[2];
        *out = preferred > values[0] ? preferred : values[0];
    } else {
        *out = values[0];
        for (int i = 1; i < count; ++i)
            if (minimum ? values[i] < *out : values[i] > *out) *out = values[i];
    }
    return true;
}

/* A corner keyword denotes a direction relative to the box's aspect
 * ratio. Keep its quadrant distinct from a numeric angle. */
static int gradient_direction(const char *text, sb_gradient *gradient) {
    int x = 0, y = 0;
    while (*text) {
        if (!x && css_word(&text, "left")) x = -1;
        else if (!x && css_word(&text, "right")) x = 1;
        else if (!y && css_word(&text, "top")) y = -1;
        else if (!y && css_word(&text, "bottom")) y = 1;
        else return 0;
        if (*text && !ws(*text)) return 0;
        while (ws(*text)) ++text;
    }
    if (!x && !y) return 0;
    if (x && y) {
        gradient->corner = true;
        gradient->angle = x > 0 ? (y > 0 ? 13500 : 4500) : (y > 0 ? 22500 : 31500);
    } else {
        gradient->vertical = !x;
        gradient->reverse = x < 0 || y < 0;
    }
    return 1;
}

static bool gradient_position(const char *position, int32_t *out) {
    int raw;
    if ((*position == 'c' || *position == 'C') && calc_size(position, CALC_SIGNED, &raw)) {
        *out = raw < 0 && !signed_calc(raw) ? SB_GRADIENT_NEGATIVE - raw : raw;
        return true;
    }
    bool negative = *position == '-';
    if (negative || *position == '+') ++position;
    if (*position == '+' || *position == '-') return false;
    if (percentage_hundredths(position, &raw)) {
        if (negative) raw = -raw;
        *out = raw >= 0 && raw <= 10000 && !(raw % 100) ?
               -1 - raw / 100 : mixed_length(raw, 0, SB_SIGNED_CALC_PX);
    } else {
        if (!length_value(position, 0, &raw)) return false;
        *out = negative ? SB_GRADIENT_NEGATIVE + raw : raw;
    }
    return true;
}
/* Scan one color or length while preserving spaces inside functions. */
static char *gradient_token(char **remaining) {
    char *start = *remaining, *cursor = start;
    int depth = 0;
    while (*cursor && (!ws(*cursor) || depth)) {
        if (*cursor == '(') ++depth;
        else if (*cursor == ')' && --depth < 0) return NULL;
        ++cursor;
    }
    if (depth) return NULL;
    if (*cursor) *cursor++ = 0;
    while (ws(*cursor)) ++cursor;
    *remaining = cursor;
    return start;
}
static int radial_header(const char *text, sb_gradient *gradient);
static int conic_header(const char *text, sb_gradient *gradient);
/* A bounded, single-layer subset. Stop colors use the background alpha encoding. */
static int gradient_value(const char *s, sb_gradient *out) {
    char storage[2048];
    size_t length = strlen(s);
    const char *prefix = s;
    bool repeating = css_word(&prefix, "repeating-linear-gradient");
    bool radial = false, conic = false;
    if (!repeating && !css_word(&prefix, "linear-gradient")) {
        repeating = css_word(&prefix, "repeating-radial-gradient");
        if (repeating || css_word(&prefix, "radial-gradient")) radial = true;
        else {
            repeating = css_word(&prefix, "repeating-conic-gradient");
            if (!repeating && !css_word(&prefix, "conic-gradient")) return 0;
            conic = true;
        }
    }
    if (length >= sizeof storage || *prefix++ != '(' || s[length - 1] != ')') return 0;
    size_t inner = (size_t)(s + length - 1 - prefix);
    if (inner >= sizeof storage) return 0;
    memcpy(storage, prefix, inner);
    storage[inner] = 0;
    sb_gradient gradient = {.vertical = true, .repeating = repeating, .radial = radial, .conic = conic,
                            .radius = {SB_FARTHEST_CORNER, 0}};
    int32_t omitted = conic ? INT32_MIN : INT16_MIN;
    char *part = storage;
    bool first_part = true;
    for (;;) {
        char *end = delimiter(part, ",");
        char delimiter_char = *end;
        *end = 0;
        char *stop = trim(part);
        const char *direction = stop;
        int angle;
        if (first_part && ((radial && radial_header(stop, &gradient)) ||
                           (conic && conic_header(stop, &gradient)))) {
            if (!delimiter_char) return 0;
        } else if (first_part && !radial && !conic && css_word(&direction, "to") && ws(*direction)) {
            while (ws(*direction)) ++direction;
            if (!gradient_direction(direction, &gradient) || !delimiter_char) return 0;
        } else if (first_part && !radial && !conic && gradient_angle(stop, false, &angle)) {
            if (angle % 9000) gradient.angle = (uint16_t)angle;
            else {
                gradient.vertical = angle == 0 || angle == 18000;
                gradient.reverse = angle == 0 || angle == 27000;
            }
            if (!delimiter_char) return 0;
        } else {
            char *name = gradient_token(&stop);
            int color;
            if (!name) return 0;
            if (!value(BACKGROUND, name, &color)) {
                /* Hints participate in position fixup. Charge a slot and
                 * require a color on either side, even after expansion. */
                int index = gradient.count;
                if (*stop || !delimiter_char || !index || index >= SB_GRADIENT_STOPS - 1 ||
                    (gradient.hints & (1u << (index - 1)))) return 0;
                int32_t hint;
                if (!(conic ? angular_position(name, &hint, 0) : gradient_position(name, &hint))) return 0;
                gradient.hints |= 1u << index;
                gradient.positions[gradient.count++] = hint;
                part = end + 1;
                continue;
            }
            if ((uint32_t)color >> 24) gradient.translucent = true;
            /* A two-position stop expands to two adjacent stops of the
             * same color. Count both against the existing stop bound. */
            int positions = 0;
            do {
                if (positions == 2 || gradient.count == SB_GRADIENT_STOPS) return 0;
                int32_t position = omitted;
                if (*stop) {
                    char *token = gradient_token(&stop);
                    if (!token || !(conic ? angular_position(token, &position, 0) :
                                           gradient_position(token, &position))) return 0;
                }
                gradient.colors[gradient.count] = (uint32_t)color;
                gradient.positions[gradient.count++] = position;
                ++positions;
            } while (*stop);
        }
        first_part = false;
        if (!delimiter_char) break;
        part = end + 1;
    }
    if (gradient.count < 2) return 0;
    for (int i = 0; i < gradient.count; ++i) {
        if (gradient.positions[i] != omitted) continue;
        if (i == 0) gradient.positions[i] = conic ? 0 : -1;
        else if (i == gradient.count - 1) gradient.positions[i] = conic ? 360000 : -101;
    }
    *out = gradient;
    return 1;
}
static int set_declaration_kind(sb_arena *a, decl **first, int p, int n, int imp,
                                const int32_t *tracks, color_kind kind) {
    decl **slot = first;
    while (*slot && (*slot)->prop != p)
        slot = &(*slot)->next;
    if (*slot && (*slot)->important > imp)
        return 0;
    if (!*slot) {
        *slot = sb_alloc(a, sizeof(**slot));
        if (!*slot)
            return -1;
        (*slot)->prop = p;
    }
    (*slot)->value = n;
    (*slot)->important = imp;
    (*slot)->color_kind = kind;
    if (pending_property(p)) {
        /* Track arrays and pending text share a union. Preserve an existing
         * parsed array only when the previous value was also parsed. */
        if (!grid_track_property(p) || !tracks || (*slot)->has_pending) (*slot)->pending = NULL;
        (*slot)->has_pending = false; (*slot)->pending_shorthand = false;
    }
    if (tracks) {
        if (!(*slot)->tracks) {
            (*slot)->tracks = sb_alloc(a, 2 * SB_GRID_COLUMNS * sizeof(*tracks));
            if (!(*slot)->tracks) return -1;
        }
        memcpy((*slot)->tracks, tracks, 2 * SB_GRID_COLUMNS * sizeof(*tracks));
    }
    return 0;
}
static int set_declaration(sb_arena *a, decl **first, int p, int n, int imp,
                           const int32_t *tracks) {
    return set_declaration_kind(a, first, p, n, imp, tracks, COLOR_EXPLICIT);
}
static int set_pending(sb_arena *a, decl **first, int p, int imp, const char *raw, uint8_t shorthand_value) {
    if (set_declaration(a, first, p, 0, imp, NULL)) return -1;
    decl *d = *first;
    while (d && d->prop != p) d = d->next;
    if (d && d->important <= imp) { d->pending = raw; d->has_pending = true; d->pending_shorthand = shorthand_value; }
    return 0;
}
static int set_color_declaration(sb_arena *a, decl **first, int p, int n, int imp,
                                 color_kind kind) {
    return set_declaration_kind(a, first, p, n, imp, NULL, kind);
}
static int set_order_declaration(sb_arena *a, decl **first, int value, int imp, bool inherit) {
    decl *d = *first;
    while (d && d->prop != ORDER) d = d->next;
    if (d && d->important > imp) return 0;
    if (set_declaration(a, first, ORDER, value, imp, NULL)) return -1;
    for (d = *first; d->prop != ORDER; d = d->next) {}
    d->order_inherit = inherit;
    return 0;
}
static int set_z_declaration(sb_arena *a, decl **first, int value, int imp, z_kind kind) {
    decl *d = *first;
    while (d && d->prop != Z_INDEX) d = d->next;
    if (d && d->important > imp) return 0;
    if (set_declaration(a, first, Z_INDEX, value, imp, NULL)) return -1;
    for (d = *first; d->prop != Z_INDEX; d = d->next) {}
    d->z_kind = kind;
    return 0;
}
/* Image payloads live in the scratch arena and are copied to the winning style. */
static int set_image_declaration(sb_arena *a, decl **first, int inherit, int imp,
                                 const sb_gradient *gradient) {
    decl *d = *first;
    while (d && d->prop != BACKGROUND_IMAGE) d = d->next;
    if (d && d->important > imp) return 0;
    sb_gradient *copy = gradient && d ? d->gradient : NULL;
    if (gradient) {
        if (!copy) {
            copy = sb_alloc(a, sizeof *copy);
            if (!copy) return -1;
        }
    }
    if (set_declaration(a, first, BACKGROUND_IMAGE, inherit ? -1 : 0, imp, NULL)) return -1;
    for (d = *first; d->prop != BACKGROUND_IMAGE; d = d->next) {}
    if (gradient) *copy = *gradient;
    d->gradient = copy;
    return 0;
}
static int parse_image_value(const char *v, sb_gradient *gradient, bool *inherit, bool *has_image) {
    *inherit = false; *has_image = false;
    if (eq_ascii(v, "inherit")) { *inherit = true; return 1; }
    if (eq_ascii(v, "none") || eq_ascii(v, "initial") || eq_ascii(v, "unset")) return 1;
    if (!gradient_value(v, gradient)) return 0;
    *has_image = true; return 1;
}
static int image_declaration(sb_arena *a, decl **first, const char *v, int imp) {
    sb_gradient gradient; bool inherit, has_image;
    if (!parse_image_value(v, &gradient, &inherit, &has_image)) return 0;
    return set_image_declaration(a, first, inherit, imp, has_image ? &gradient : NULL);
}
static int spacing_values(int p, char *tokens[], int count, int values[4]) {
    int first = p == MARGIN_SHORTHAND ? MARGIN_TOP : p == PADDING_SHORTHAND ? PADDING_TOP : INSET_TOP;
    if (!count || count > 4) return 0;
    if (count > 1)
        for (int i = 0; i < count; ++i)
            if (eq_ascii(tokens[i], "inherit") || eq_ascii(tokens[i], "initial") ||
                eq_ascii(tokens[i], "unset")) return 0;
    for (int i = 0; i < count; ++i)
        if (!value(first, tokens[i], &values[i])) return 0;
    if (count == 1) values[1] = values[2] = values[3] = values[0];
    else if (count == 2) { values[2] = values[0]; values[3] = values[1]; }
    else if (count == 3) values[3] = values[1];
    return 1;
}
/* Map logical two-edge shorthands to their physical cascade slots in the
 * supported horizontal LTR model. */
static bool logical_edges(int shorthand, int *start, int *end, uint8_t *axis) {
    int first;
    switch (shorthand) {
    case MARGIN_INLINE_SHORTHAND: case MARGIN_BLOCK_SHORTHAND: first = MARGIN_TOP; break;
    case PADDING_INLINE_SHORTHAND: case PADDING_BLOCK_SHORTHAND: first = PADDING_TOP; break;
    case INSET_INLINE_SHORTHAND: case INSET_BLOCK_SHORTHAND: first = INSET_TOP; break;
    default: return false;
    }
    bool in_line = shorthand == MARGIN_INLINE_SHORTHAND || shorthand == PADDING_INLINE_SHORTHAND ||
                   shorthand == INSET_INLINE_SHORTHAND;
    *start = first + (in_line ? 3 : 0);
    *end = first + (in_line ? 1 : 2);
    *axis = in_line ? PENDING_LOGICAL_INLINE : PENDING_LOGICAL_BLOCK;
    return true;
}
static int logical_edge_values(int property, char *tokens[], int count, int values[2]) {
    if (count < 1 || count > 2) return 0;
    if (count == 2 && (eq_ascii(tokens[0], "inherit") || eq_ascii(tokens[0], "initial") ||
        eq_ascii(tokens[0], "unset") || eq_ascii(tokens[1], "inherit") ||
        eq_ascii(tokens[1], "initial") || eq_ascii(tokens[1], "unset"))) return 0;
    if (!value(property, tokens[0], &values[0])) return 0;
    values[1] = values[0];
    return count == 1 || value(property, tokens[1], &values[1]);
}
static int gap_values(char *tokens[], int count, int values[2]) {
    if (count < 1 || count > 2 || !value(ROW_GAP, tokens[0], &values[0])) return 0;
    if (count == 2 && (eq_ascii(tokens[0], "inherit") || eq_ascii(tokens[0], "initial") ||
        eq_ascii(tokens[0], "unset") || eq_ascii(tokens[1], "inherit") ||
        eq_ascii(tokens[1], "initial") || eq_ascii(tokens[1], "unset"))) return 0;
    values[1] = values[0];
    return count == 1 || value(COLUMN_GAP, tokens[1], &values[1]);
}
static int flex_flow_values(char *tokens[], int count, int values[2]) {
    int direction = 0, wrap = FLOW_NOWRAP, have_direction = 0, have_wrap = 0;
    if (count < 1 || count > 2) return 0;
    if (count == 1 && (eq_ascii(tokens[0], "inherit") || eq_ascii(tokens[0], "initial") ||
                       eq_ascii(tokens[0], "unset"))) {
        if (!value(FLEX_DIRECTION, tokens[0], &direction) || !value(FLEX_WRAP, tokens[0], &wrap)) return 0;
    } else {
        for (int i = 0; i < count; ++i) {
            int n;
            if (eq_ascii(tokens[i], "inherit") || eq_ascii(tokens[i], "initial") ||
                eq_ascii(tokens[i], "unset")) return 0;
            if (!have_direction && value(FLEX_DIRECTION, tokens[i], &n)) {
                direction = n; have_direction = 1;
            } else if (!have_wrap && value(FLEX_WRAP, tokens[i], &n)) {
                wrap = n; have_wrap = 1;
            } else return 0;
        }
    }
    values[0] = direction; values[1] = wrap; return 1;
}
static int flex_values(char *tokens[], int count, int values[3]) {
    int grow = SB_FLEX_ONE, shrink = SB_FLEX_ONE, basis = INT_MIN + 1;
    int factors = 0, have_basis = 0, factors_closed = 0;
    if (count < 1 || count > 3) return 0;
    if (count == 1 && (eq_ascii(tokens[0], "none") || eq_ascii(tokens[0], "auto") ||
                       eq_ascii(tokens[0], "initial") || eq_ascii(tokens[0], "unset") ||
                       eq_ascii(tokens[0], "inherit"))) {
        if (eq_ascii(tokens[0], "inherit")) { grow = shrink = -1; basis = INT_MAX; }
        else if (eq_ascii(tokens[0], "none")) { grow = shrink = 0; basis = 0; }
        else if (eq_ascii(tokens[0], "auto")) { grow = shrink = SB_FLEX_ONE; basis = 0; }
        else { grow = 0; shrink = SB_FLEX_ONE; basis = 0; }
    } else {
        for (int i = 0; i < count; ++i) {
            int n;
            if (flex_factor(tokens[i], &n) && factors < 2) {
                if (factors_closed) return 0;
                if (!factors++) grow = n;
                else shrink = n;
            } else if (!have_basis && flex_basis_value(tokens[i], &n)) {
                basis = n; have_basis = 1;
                if (factors) factors_closed = 1;
            } else return 0;
        }
    }
    values[0] = grow; values[1] = shrink; values[2] = basis; return 1;
}
static void place_properties(int shorthand, int *align, int *justify) {
    *align = shorthand == PLACE_ITEMS ? ALIGN_ITEMS : shorthand == PLACE_SELF ? ALIGN_SELF : ALIGN_CONTENT;
    *justify = shorthand == PLACE_ITEMS ? JUSTIFY_ITEMS : shorthand == PLACE_SELF ? JUSTIFY_SELF : JUSTIFY_CONTENT;
}
static int place_values(int shorthand, char *tokens[], int count, int values[2]) {
    int align, justify;
    place_properties(shorthand, &align, &justify);
    if (count < 1 || count > 2) return 0;
    if (count == 2 && (eq_ascii(tokens[0], "inherit") || eq_ascii(tokens[0], "initial") ||
                       eq_ascii(tokens[0], "unset") || eq_ascii(tokens[1], "inherit") ||
                       eq_ascii(tokens[1], "initial") || eq_ascii(tokens[1], "unset"))) return 0;
    return value(align, tokens[0], &values[0]) && value(justify, tokens[count - 1], &values[1]);
}
enum { OBJECT_HORIZONTAL = 1, OBJECT_VERTICAL, OBJECT_CENTER, OBJECT_PERCENT, OBJECT_LENGTH, OBJECT_CALC };
static int object_position_part(const char *part, int *value) {
    if (eq_ascii(part, "left")) { *value = -5000; return OBJECT_HORIZONTAL; }
    if (eq_ascii(part, "right")) { *value = 5000; return OBJECT_HORIZONTAL; }
    if (eq_ascii(part, "top")) { *value = -5000; return OBJECT_VERTICAL; }
    if (eq_ascii(part, "bottom")) { *value = 5000; return OBJECT_VERTICAL; }
    if (eq_ascii(part, "center")) { *value = 0; return OBJECT_CENTER; }
    int calculation;
    if (calc_size(part, CALC_SIGNED, &calculation)) {
        if (signed_calc(calculation)) { *value = calculation; return OBJECT_CALC; }
        *value = sb_object_length(calculation * 100, false);
        return OBJECT_LENGTH;
    }
    bool negative = *part == '-';
    if (*part == '+' || *part == '-') ++part;
    int n;
    if (percentage_hundredths(part, &n)) {
        *value = (negative ? -n : n) - 5000;
        return OBJECT_PERCENT;
    }
    if (absolute_value(part, 0, 32767, 100, &n)) {
        *value = sb_object_length(negative ? -n : n, false);
        return OBJECT_LENGTH;
    }
    /* Unitless zero is a valid length; reject nonzero unitless numbers. */
    const char *p = part;
    bool digit = false, decimal = false;
    while (*p == '0' || (!decimal && *p == '.')) {
        if (*p == '.') { decimal = true; if (p[1] != '0') return 0; }
        else digit = true;
        ++p;
    }
    if (!digit || *p) return 0;
    *value = sb_object_length(0, false);
    return OBJECT_LENGTH;
}
static int edge_offset(int edge, int offset) {
    if (sb_object_is_length(offset)) {
        int pixels = sb_object_length_pixels(offset);
        return sb_object_length(edge < 0 ? pixels : -pixels, edge > 0);
    }
    return edge < 0 ? offset : -offset;
}

static int object_position_values(char *tokens[], int count, int values[2]) {
    int parts[4], kinds[4];
    if (count != 1 && count != 2 && count != 4) return 0;
    for (int i = 0; i < count; ++i)
        if (!(kinds[i] = object_position_part(tokens[i], &parts[i]))) return 0;
    if (count == 1) {
        values[0] = kinds[0] == OBJECT_VERTICAL ? 0 : parts[0];
        values[1] = kinds[0] == OBJECT_VERTICAL ? parts[0] : 0;
        return 1;
    }
    if (count == 4) {
        if ((kinds[1] != OBJECT_PERCENT && kinds[1] != OBJECT_LENGTH && kinds[1] != OBJECT_CALC) ||
            (kinds[3] != OBJECT_PERCENT && kinds[3] != OBJECT_LENGTH && kinds[3] != OBJECT_CALC) ||
            !((kinds[0] == OBJECT_HORIZONTAL && kinds[2] == OBJECT_VERTICAL) ||
              (kinds[0] == OBJECT_VERTICAL && kinds[2] == OBJECT_HORIZONTAL))) return 0;
        for (int i = 0; i < 4; i += 2)
            values[kinds[i] == OBJECT_VERTICAL] = edge_offset(parts[i], parts[i+1]);
        return 1;
    }
    if (kinds[0] != OBJECT_PERCENT && kinds[1] != OBJECT_PERCENT &&
        kinds[0] != OBJECT_LENGTH && kinds[1] != OBJECT_LENGTH &&
        kinds[0] != OBJECT_CALC && kinds[1] != OBJECT_CALC &&
        (kinds[0] == OBJECT_VERTICAL || kinds[1] == OBJECT_HORIZONTAL)) {
        int temp = kinds[0]; kinds[0] = kinds[1]; kinds[1] = temp;
        temp = parts[0]; parts[0] = parts[1]; parts[1] = temp;
    }
    if (kinds[0] == OBJECT_VERTICAL || kinds[1] == OBJECT_HORIZONTAL) return 0;
    values[0] = parts[0]; values[1] = parts[1];
    return 1;
}
/* Keep functions such as rgb() together while splitting at whitespace. */
/* CSS Backgrounds additionally accepts three components. One edge has
 * an offset, and the other axis is a bare edge or center. */
static int background_position_values(char *tokens[], int count, int values[2]) {
    if (count != 3) return object_position_values(tokens, count, values);
    int parts[3], kinds[3];
    for (int i = 0; i < 3; ++i)
        if (!(kinds[i] = object_position_part(tokens[i], &parts[i]))) return 0;
    int edge = kinds[1] >= OBJECT_PERCENT ? 0 : 1;
    int other = edge ? 0 : 2;
    if ((kinds[edge] != OBJECT_HORIZONTAL && kinds[edge] != OBJECT_VERTICAL) ||
        kinds[edge+1] < OBJECT_PERCENT || kinds[other] > OBJECT_CENTER ||
        kinds[other] == kinds[edge]) return 0;
    int axis = kinds[edge] == OBJECT_VERTICAL;
    values[axis] = edge_offset(parts[edge], parts[edge+1]);
    values[1-axis] = parts[other];
    return 1;
}

static int shorthand_tokens(char *v, char **tokens, int capacity) {
    int count = 0;
    while (*v) {
        while (ws(*v))
            ++v;
        if (!*v)
            break;
        if (count == capacity)
            return 0;
        tokens[count++] = v;
        int depth = 0;
        while (*v && (!ws(*v) || depth)) {
            if (*v == '(') ++depth;
            else if (*v == ')' && depth) --depth;
            ++v;
        }
        if (*v)
            *v++ = 0;
    }
    return count;
}

/* A gradient has no intrinsic dimensions or aspect ratio. In this
 * single-layer subset contain and cover therefore use both auto axes. */
enum { TILE_INITIAL, TILE_INHERIT, TILE_PAIR };
static int tile_size(char *parts[], int count, int32_t pair[2]) {
    if (count < 1 || count > 2) return -1;
    if (count == 1 && (eq_ascii(parts[0], "cover") || eq_ascii(parts[0], "contain"))) return TILE_INITIAL;
    pair[0] = pair[1] = INT_MIN;
    for (int i = 0; i < count; ++i) {
        if (eq_ascii(parts[i], "auto")) continue;
        int kind = object_position_part(parts[i], &pair[i]);
        if (kind == OBJECT_LENGTH && sb_object_length_pixels(pair[i]) >= 0) continue;
        if (kind == OBJECT_PERCENT && pair[i] >= -5000) continue;
        if (kind == OBJECT_CALC) continue;
        return -1;
    }
    return TILE_PAIR;
}

static int tile_value(int p, char *text, int32_t pair[2]) {
    if (eq_ascii(text, "inherit")) return TILE_INHERIT;
    if (eq_ascii(text, "initial") || eq_ascii(text, "unset")) return TILE_INITIAL;
    char *parts[4];
    int count = shorthand_tokens(text, parts, 4);
    if (p == BACKGROUND_POSITION)
        return background_position_values(parts, count, pair) ? TILE_PAIR : -1;
    return tile_size(parts, count, pair);
}

static int set_tile(sb_arena *a, decl **first, int p, int kind, const int32_t pair[2], int imp) {
    if (kind < 0) return 0;
    if (set_declaration(a, first, p, kind, imp, NULL)) return -1;
    if (kind == TILE_PAIR) {
        decl *d = *first;
        while (d->prop != p) d = d->next;
        if (d->important <= imp) memcpy(d->pair, pair, sizeof d->pair);
    }
    return 0;
}

static int tile_declaration(sb_arena *a, decl **first, int p, char *text, int imp) {
    int32_t pair[2];
    int kind = tile_value(p, text, pair);
    return set_tile(a, first, p, kind, pair, imp);
}

static void apply_tile(sb_style *s, const sb_style *parent, int p, int kind, const int32_t pair[2]) {
    bool size = p == BACKGROUND_SIZE;
    int32_t *out = size ? s->background_size : s->background_position;
    if (kind == TILE_INHERIT && parent)
        memcpy(out, size ? parent->background_size : parent->background_position, sizeof s->background_size);
    else if (kind == TILE_PAIR) memcpy(out, pair, sizeof s->background_size);
    else out[0] = out[1] = size ? INT_MIN : -5000;
}

typedef struct {
    int color, clip, origin, repeat;
    int position_kind, size_kind;
    int32_t position[2], size[2];
    color_kind kind;
    bool inherit_image, has_image;
    sb_gradient gradient;
} background_value;
/* Keep slashes in color functions intact. Only a top-level slash
 * separates the position from the optional image size. */
static int background_tokens(const char *v, char storage[4098], char *parts[16]) {
    size_t used = 0;
    int depth = 0;
    bool slash = false;
    if (strlen(v) >= 4096) return 0;
    for (; *v; ++v) {
        if (*v == '(') ++depth;
        if (*v == ')' && --depth < 0) return 0;
        if (!depth && *v == '/') {
            if (slash) return 0;
            slash = true;
            storage[used++] = ' ';
            storage[used++] = '/';
            storage[used++] = ' ';
        } else storage[used++] = *v;
    }
    storage[used] = 0;
    return depth ? 0 : shorthand_tokens(storage, parts, 16);
}

static int parse_background_value(const char *v, background_value *out) {
    *out = (background_value){.color = paint_color_value(0, 255), .clip = SB_BACKGROUND_BORDER,
                               .origin = SB_BACKGROUND_PADDING};
    if (eq_ascii(v, "inherit")) {
        out->position_kind = out->size_kind = TILE_INHERIT;
        out->kind = COLOR_INHERIT; out->clip = out->origin = out->repeat = -1; out->inherit_image = true;
        return 1;
    }
    if (eq_ascii(v, "initial") || eq_ascii(v, "unset")) return 1;
    char storage[4098], *parts[16];
    int count = background_tokens(v, storage, parts);
    bool image_seen = false, color_seen = false, repeated = false, scroll = false;
    int boxes = 0;
    for (int i = 0; i < count; ++i) {
        char *part = parts[i];
        int parsed;
        if (eq_ascii(part, "inherit") || eq_ascii(part, "initial") || eq_ascii(part, "unset")) return 0;
        if (eq_ascii(part, "none")) {
            if (image_seen) return 0;
            image_seen = true;
        } else if (!image_seen && gradient_value(part, &out->gradient)) {
            image_seen = true;
            out->has_image = true;
        } else if (value(BACKGROUND_ORIGIN, part, &parsed)) {
            if (++boxes > 2) return 0;
            if (boxes == 1) out->origin = parsed;
            out->clip = parsed;
        } else if (eq_ascii(part, "scroll")) {
            if (scroll) return 0;
            scroll = true;
        } else if (repeat_style(part, &parsed)) {
            if (repeated) return 0;
            repeated = true;
            out->repeat = parsed;
            if (i+1 < count && !eq_ascii(part, "repeat-x") && !eq_ascii(part, "repeat-y")) {
                const char *next = parts[i+1];
                int y = repeat_axis(&next);
                if (y >= 0 && !*next) {
                    out->repeat = (parsed & 3) | (y << 2);
                    ++i;
                }
            }
        } else if (object_position_part(part, &parsed)) {
            if (out->position_kind) return 0;
            int start = i;
            while (i+1 < count && object_position_part(parts[i+1], &parsed)) ++i;
            if (!background_position_values(parts+start, i-start+1, out->position)) return 0;
            out->position_kind = TILE_PAIR;
            if (i+1 < count && !strcmp(parts[i+1], "/")) {
                i += 2;
                if (i == count) return 0;
                out->size_kind = i+1 < count ? tile_size(parts+i, 2, out->size) : -1;
                if (out->size_kind >= 0) ++i;
                else out->size_kind = tile_size(parts+i, 1, out->size);
                if (out->size_kind < 0) return 0;
            }
        } else {
            if (color_seen) return 0;
            if (eq_ascii(part, "currentcolor")) out->kind = COLOR_CURRENT;
            else if (!value(BACKGROUND, part, &out->color)) return 0;
            color_seen = true;
        }
    }
    return count > 0;
}
static int background_shorthand(sb_arena *a, decl **first, const char *v, int imp) {
    background_value parsed;
    if (!parse_background_value(v, &parsed)) return 0;
    if (set_color_declaration(a, first, BACKGROUND, parsed.color, imp, parsed.kind) ||
        set_image_declaration(a, first, parsed.inherit_image, imp, parsed.has_image ? &parsed.gradient : NULL) ||
        set_declaration(a, first, BACKGROUND_CLIP, parsed.clip, imp, NULL) ||
        set_declaration(a, first, BACKGROUND_ORIGIN, parsed.origin, imp, NULL) ||
        set_declaration(a, first, BACKGROUND_REPEAT, parsed.repeat, imp, NULL) ||
        set_tile(a, first, BACKGROUND_SIZE, parsed.size_kind, parsed.size, imp) ||
        set_tile(a, first, BACKGROUND_POSITION, parsed.position_kind, parsed.position, imp))
        return -1;
    return 0;
}

static int conic_header(const char *text, sb_gradient *gradient) {
    char storage[2048], *parts[7];
    size_t length = strlen(text);
    if (!length || length >= sizeof storage) return 0;
    memcpy(storage, text, length + 1);
    int count = shorthand_tokens(storage, parts, 7);
    if (!count) return 0;
    int offset = 0, angle = 0;
    if (eq_ascii(parts[0], "from")) {
        if (count < 2 || !gradient_angle(parts[1], false, &angle)) return 0;
        offset = 2;
    }
    if (offset < count && (!eq_ascii(parts[offset], "at") ||
        !object_position_values(parts+offset+1, count-offset-1, gradient->center))) return 0;
    gradient->angle = (uint16_t)angle;
    return 1;
}

/* The optional radial prelude is either a shape/size, an at-position,
 * or both. Leave the first color stop intact if it is not a prelude. */
static int radial_header(const char *text, sb_gradient *gradient) {
    char storage[2048], *parts[8];
    size_t length = strlen(text);
    if (!length || length >= sizeof storage) return 0;
    memcpy(storage, text, length + 1);
    int count = shorthand_tokens(storage, parts, 8);
    if (!count) return 0;
    int center[2] = {0}, radii[2] = {SB_FARTHEST_CORNER, 0};
    int shape = 0, sizes = 0;
    bool keyword = false;
    for (int i = 0; i < count; ++i) {
        char *token = parts[i];
        if (eq_ascii(token, "at")) {
            if (!object_position_values(parts + i + 1, count - i - 1, center)) return 0;
            break;
        }
        if (eq_ascii(token, "circle") || eq_ascii(token, "ellipse")) {
            if (shape) return 0;
            shape = eq_ascii(token, "circle") ? 1 : 2;
            continue;
        }
        if (sizes) return 0;
        if (eq_ascii(token, "closest-side")) radii[0] = SB_CLOSEST_SIDE;
        else if (eq_ascii(token, "farthest-side")) radii[0] = SB_FARTHEST_SIDE;
        else if (eq_ascii(token, "closest-corner")) radii[0] = SB_CLOSEST_CORNER;
        else if (eq_ascii(token, "farthest-corner")) radii[0] = SB_FARTHEST_CORNER;
        else {
            for (; sizes < 2 && i < count; ++i) {
                int value;
                int kind = object_position_part(parts[i], &value);
                if (kind != OBJECT_LENGTH && kind != OBJECT_PERCENT) break;
                if (kind == OBJECT_LENGTH ? sb_object_length_pixels(value) < 0 : value < -5000) return 0;
                radii[sizes++] = value;
            }
            if (!sizes) return 0;
            --i;
            continue;
        }
        keyword = true;
        sizes = 1;
    }
    if (!keyword && sizes) {
        if (shape && sizes != shape) return 0;
        if (sizes == 1 && !sb_object_is_length(radii[0])) return 0;
        shape = sizes;
    }
    gradient->circle = shape == 1;
    memcpy(gradient->center, center, sizeof center);
    memcpy(gradient->radius, radii, sizeof radii);
    return 1;
}

/* A pending shorthand retains its grammar even if a later declaration
 * wins only one of the twelve independent longhand cascade slots. */
_Static_assert(BORDER_BLOCK < PENDING_ALL, "border property must fit pending_shorthand");
typedef struct {
    int values[12];
    color_kind colors[4];
} border_values;
static bool border_targets(int p, int prop) {
    if (border_longhand(p)) return prop == p;
    if (p == BORDER_SHORTHAND) return true;
    if (p >= BORDER_INLINE_WIDTH && p <= BORDER_BLOCK_COLOR) {
        int group = (p - BORDER_INLINE_WIDTH) / 2;
        bool in_line = (p - BORDER_INLINE_WIDTH) % 2 == 0;
        int side = (prop - BORDER) % 4;
        return (prop - BORDER) / 4 == group &&
               (in_line ? side == 3 || side == 1 : side == 0 || side == 2);
    }
    if (p == BORDER_INLINE || p == BORDER_BLOCK) {
        int side = (prop - BORDER) % 4;
        return p == BORDER_INLINE ? side == 3 || side == 1 : side == 0 || side == 2;
    }
    if (p >= BORDER_WIDTH_ALL && p <= BORDER_COLOR_ALL)
        return (prop - BORDER) / 4 == p - BORDER_WIDTH_ALL;
    return (prop - BORDER) % 4 == p - BORDER_TOP;
}
static int parse_border(int p, char *text, border_values *out) {
    char *tokens[4];
    int count = shorthand_tokens(text, tokens, 4);
    if (!count) return 0;
    bool logical_pair = p >= BORDER_INLINE_WIDTH && p <= BORDER_BLOCK_COLOR;
    if (border_longhand(p) || (p >= BORDER_WIDTH_ALL && p <= BORDER_COLOR_ALL) || logical_pair) {
        bool all = !border_longhand(p);
        if (!all && count != 1) return 0;
        if (logical_pair && count > 2) return 0;
        int base = logical_pair ? BORDER + 4 * ((p - BORDER_INLINE_WIDTH) / 2) :
                   all ? BORDER + 4 * (p - BORDER_WIDTH_ALL) : BORDER + ((p - BORDER) / 4) * 4;
        int values[4] = {0};
        color_kind kinds[4] = {COLOR_EXPLICIT};
        for (int i = 0; i < count; ++i) {
            const char *v = tokens[i];
            bool inherit = eq_ascii(v, "inherit");
            if (inherit || eq_ascii(v, "initial") || eq_ascii(v, "unset")) {
                if (count != 1) return 0;
                if (base == BORDER_COLOR) kinds[i] = inherit ? COLOR_INHERIT : COLOR_CURRENT;
                else values[i] = inherit ? -1 : base == BORDER ? 3 : 0;
            } else if (base == BORDER_COLOR && eq_ascii(v, "currentcolor")) kinds[i] = COLOR_CURRENT;
            else if (!value(base, v, &values[i])) return 0;
        }
        for (int side = 0; side < 4; ++side) {
            bool in_line = logical_pair && (p - BORDER_INLINE_WIDTH) % 2 == 0;
            int start = in_line ? 3 : 0;
            int i = logical_pair ? (count == 1 || side == start ? 0 : 1) :
                    side < count ? side : count == 1 ? 0 : side == 2 ? 0 : 1;
            out->values[base - BORDER + side] = values[i];
            out->colors[side] = kinds[i];
        }
        return 1;
    }
    int width = 3, style = 0, color = 0, has_width = 0, has_style = 0;
    int has_color = 0, current = 1;
    if (count < 1 || count > 3) return 0;
    bool inherit = count == 1 && eq_ascii(tokens[0], "inherit");
    if (inherit || (count == 1 && (eq_ascii(tokens[0], "initial") || eq_ascii(tokens[0], "unset")))) {
        if (inherit) width = style = -1;
        count = 0;
    }
    for (int i = 0; i < count; ++i) {
        int n;
        if (!has_style && border_style_value(tokens[i], &n)) {
            style = n;
            has_style = 1;
        } else if (!has_width && border_width_value(tokens[i], &n)) {
            width = n;
            has_width = 1;
        } else if (!has_color && eq_ascii(tokens[i], "currentcolor")) {
            has_color = 1;
            current = 1;
        } else if (!has_color && value(BORDER_COLOR, tokens[i], &n)) {
            color = n;
            has_color = 1;
            current = 0;
        } else
            return 0;
    }
    for (int side = 0; side < 4; ++side) {
        out->values[side] = width;
        out->values[BORDER_STYLE - BORDER + side] = style;
        out->values[BORDER_COLOR - BORDER + side] = color;
        out->colors[side] = inherit ? COLOR_INHERIT : current ? COLOR_CURRENT : COLOR_EXPLICIT;
    }
    return 1;
}
static int border_declaration(sb_arena *a, decl **first, int p, char *v, int imp, bool pending) {
    border_values parsed;
    if (!pending && !parse_border(p, v, &parsed)) return 0;
    for (int prop = BORDER; prop <= BORDER_LEFT_COLOR; ++prop) {
        if (!border_targets(p, prop)) continue;
        if (pending) {
            if (set_pending(a, first, prop, imp, v, (uint8_t)p)) return -1;
        } else if (set_declaration_kind(a, first, prop, parsed.values[prop - BORDER], imp, NULL,
                                        prop >= BORDER_COLOR ? parsed.colors[prop - BORDER_COLOR] : COLOR_EXPLICIT))
            return -1;
    }
    return 0;
}
static int decoration_values(char *tokens[], int count, int *line, int *color, color_kind *kind) {
    int bits = 0, none = 0, has_line = 0, line_closed = 0, has_color = 0;
    int solid = 0, automatic = 0;
    *color = 0;
    *kind = COLOR_CURRENT;
    if (!count) return 0;
    for (int i = 0; i < count; ++i) {
        int bit = decoration_piece(tokens[i]);
        if (bit) {
            if (line_closed || (bit < 0 && has_line) ||
                (bit > 0 && (none || (bits & bit)))) return 0;
            if (bit < 0) none = 1;
            else bits |= bit;
            has_line = 1;
        } else if (eq_ascii(tokens[i], "solid") && !solid) {
            if (has_line) line_closed = 1;
            solid = 1;
        } else if (eq_ascii(tokens[i], "auto") && !automatic) {
            if (has_line) line_closed = 1;
            automatic = 1;
        } else if (!has_color && eq_ascii(tokens[i], "currentcolor")) {
            if (has_line) line_closed = 1;
            has_color = 1;
        } else if (!has_color && value(DECORATION_COLOR, tokens[i], color)) {
            if (has_line) line_closed = 1;
            has_color = 1;
            *kind = COLOR_EXPLICIT;
        } else return 0;
    }
    *line = bits & ~DECORATION_BLINK;
    return 1;
}
static int decoration_text_value(char *text, int *line, int *color, color_kind *kind) {
    char *tokens[7];
    int count = 0;
    while (*text) {
        while (ws(*text)) ++text;
        if (!*text) break;
        if (count == 7) return 0;
        tokens[count++] = text;
        int depth = 0;
        while (*text && (!ws(*text) || depth)) {
            if (*text == '(') ++depth;
            else if (*text == ')' && depth) --depth;
            ++text;
        }
        if (*text) *text++ = 0;
    }
    return decoration_values(tokens, count, line, color, kind);
}
static int shorthand(sb_arena *a, decl **first, int p, char *v, int imp) {
    char *tokens[7];
    int count = shorthand_tokens(v, tokens, 7), values[4];
    if (!count) return 0;
    if (p == FLEX_SHORTHAND) {
        if (!flex_values(tokens, count, values)) return 0;
        if (set_declaration(a, first, FLEX_GROW, values[0], imp, NULL) ||
            set_declaration(a, first, FLEX_SHRINK, values[1], imp, NULL) ||
            set_declaration(a, first, FLEX_BASIS, values[2], imp, NULL)) return -1;
        return 0;
    }
    if (p == FLEX_FLOW) {
        if (!flex_flow_values(tokens, count, values)) return 0;
        if (set_declaration(a, first, FLEX_DIRECTION, values[0], imp, NULL) ||
            set_declaration(a, first, FLEX_WRAP, values[1], imp, NULL)) return -1;
        return 0;
    }
    if (p == PLACE_ITEMS || p == PLACE_SELF || p == PLACE_CONTENT) {
        int align, justify;
        place_properties(p, &align, &justify);
        if (!place_values(p, tokens, count, values)) return 0;
        if (set_declaration(a, first, align, values[0], imp, NULL) ||
            set_declaration(a, first, justify, values[1], imp, NULL)) return -1;
        return 0;
    }
    if (p == DECORATION_SHORTHAND) {
        int line, color;
        color_kind kind;
        if (!decoration_values(tokens, count, &line, &color, &kind)) return 0;
        if (set_declaration(a, first, DECORATION_LINE, line, imp, NULL) ||
            set_color_declaration(a, first, DECORATION_COLOR, color, imp, kind))
            return -1;
        return 0;
    }
    if (p == GAP_SHORTHAND) {
        if (!gap_values(tokens, count, values)) return 0;
        if (set_declaration(a, first, ROW_GAP, values[0], imp, NULL) ||
            set_declaration(a, first, COLUMN_GAP, values[1], imp, NULL))
            return -1;
        return 0;
    }
    if (p == OBJECT_POSITION) {
        if (!object_position_values(tokens, count, values)) return 0;
        if (set_declaration(a, first, OBJECT_X, values[0], imp, NULL) ||
            set_declaration(a, first, OBJECT_Y, values[1], imp, NULL))
            return -1;
        return 0;
    }
    int start, end;
    uint8_t axis;
    if (logical_edges(p, &start, &end, &axis)) {
        if (!logical_edge_values(start, tokens, count, values)) return 0;
        if (set_declaration(a, first, start, values[0], imp, NULL) ||
            set_declaration(a, first, end, values[1], imp, NULL)) return -1;
        return 0;
    }
    if (p == MARGIN_SHORTHAND || p == PADDING_SHORTHAND || p == INSET_SHORTHAND) {
        int first_property = p == MARGIN_SHORTHAND ? MARGIN_TOP :
                             p == PADDING_SHORTHAND ? PADDING_TOP : INSET_TOP;
        if (!spacing_values(p, tokens, count, values)) return 0;
        for (int i = 0; i < 4; ++i)
            if (set_declaration(a, first, first_property + i,
                                values[i], imp, NULL))
                return -1;
        return 0;
    }
    return 0;
}
/* Keep em/rem after the largest fr value and below percentage tags until
 * the element's computed font is known. All three use four decimal places. */
enum { GRID_EM = 32768 * SB_FLEX_ONE, GRID_REM = 2 * GRID_EM };
_Static_assert(3 * GRID_EM < SB_GRID_PERCENT, "relative track tags overlap percentages");

static void grid_relative(int32_t *tracks, int count, int font, int root) {
    for (int i = 0; i < count; ++i) {
        int value = tracks[i];
        if (value < GRID_EM || value >= SB_GRID_PERCENT) continue;
        int unit = value >= GRID_REM ? GRID_REM : GRID_EM;
        int64_t length = (int64_t)(value - unit) * (unit == GRID_REM ? root : font);
        if (length > 32767 * SB_FLEX_ONE) length = 32767 * SB_FLEX_ONE;
        if (!length) tracks[i] = SB_GRID_ZERO;
        else if (length % SB_FLEX_ONE == 0) tracks[i] = -(int)(length / SB_FLEX_ONE);
        else tracks[i] = SB_GRID_FRACTION - (int)(length * SB_GRID_SCALE / SB_FLEX_ONE);
    }
}

/* Nonnegative fixed track size, including signed zero. */
static int grid_fixed_track(const char **cursor, int32_t *out) {
    const char *p = *cursor, *end;
    bool negative = *p == '-';
    if (*p == '+' || *p == '-') ++p;
    if (*p == '+' || *p == '-') return 0;
    int percent;
    if (percentage_hundredths_end(p, &end, &percent)) {
        if (negative && percent) return 0;
        *out = SB_GRID_PERCENT + percent;
        p = end;
    } else {
        int64_t num, den;
        if (sb_css_absolute(&p, 32767, &num, &den)) {
            if (negative && num) return 0;
            if (!num) *out = SB_GRID_ZERO;
            else if (num % den == 0) *out = -(int)(num / den);
            else *out = SB_GRID_FRACTION - (int)(num * SB_GRID_SCALE / den);
        } else {
            int length;
            if (!flex_factor_end(p, &end, &length) || (negative && length)) return 0;
            if (css_word(&end, "em")) *out = GRID_EM + length;
            else if (css_word(&end, "rem")) *out = GRID_REM + length;
            else if (!length) *out = SB_GRID_ZERO;
            else return 0;
            p = end;
        }
    }
    *cursor = p;
    return 1;
}
/* Fractional fr weights, negative fixed pixel lengths and tagged percentages. */
static int grid_track(const char **cursor, int32_t *out, int32_t *minimum) {
    const char *start = *cursor, *p = start, *end;
    *minimum = 0;
    if (css_word(&p, "auto") && (!*p || ws(*p) || *p == ')')) {
        *cursor = p;
        *out = SB_GRID_AUTO;
        return 1;
    }
    /* Intrinsic minima floor the maximum, so a zero upper bound
     * makes a standalone content track stay at its contribution. */
    p = start;
    if (css_word(&p, "min-content")) *minimum = SB_GRID_MIN_CONTENT;
    else if (css_word(&p, "max-content")) *minimum = SB_GRID_MAX_CONTENT;
    if (*minimum) {
        if (*p && !ws(*p) && *p != ')') return 0;
        *out = SB_GRID_ZERO;
        *cursor = p;
        return 1;
    }
    p = start;
    if (css_word(&p, "fit-content") && *p == '(') {
        ++p;
        while (ws(*p)) ++p;
        if (!grid_fixed_track(&p, out)) return 0;
        while (ws(*p)) ++p;
        if (*p++ != ')' || (*p && !ws(*p) && *p != ')')) return 0;
        *minimum = SB_GRID_FIT;
        *cursor = p;
        return 1;
    }
    p = start;
    if (css_word(&p, "minmax") && *p == '(') {
        ++p;
        while (ws(*p)) ++p;
        /* An fr track on its own is shorthand for minmax(auto, <flex>).
         * Use the same zero tag for both spellings, distinct from 0px. */
        if (css_word(&p, "auto")) *minimum = 0;
        else if (css_word(&p, "min-content")) *minimum = SB_GRID_MIN_CONTENT;
        else if (css_word(&p, "max-content")) *minimum = SB_GRID_MAX_CONTENT;
        else if (!grid_fixed_track(&p, minimum)) return 0;
        while (ws(*p)) ++p;
        if (*p++ != ',') return 0;
        while (ws(*p)) ++p;
        int factor;
        bool min_content;
        if (flex_factor_end(p, &end, &factor) && css_word(&end, "fr")) {
            *out = factor;
            p = end;
        } else if ((min_content = css_word(&p, "min-content")) || css_word(&p, "max-content")) {
            if (!*minimum || *minimum >= SB_GRID_PERCENT) return 0;
            *out = min_content ? SB_GRID_MIN_CONTENT : SB_GRID_MAX_CONTENT;
        } else {
            if (!grid_fixed_track(&p, out)) return 0;
            /* A fixed track with no minimum has a zero tag. */
            if (!*minimum) *minimum = SB_GRID_AUTO;
        }
        while (ws(*p)) ++p;
        if (*p++ != ')' || (*p && !ws(*p) && *p != ')')) return 0;
        *cursor = p;
        return 1;
    }
    p = start;
    int n;
    if (flex_factor_end(start, &end, &n) && css_word(&end, "fr") &&
        (!*end || ws(*end) || *end == ')')) {
        *cursor = end;
        *out = n;
        return 1;
    }
    p = start;
    if (!grid_fixed_track(&p, out) || (*p && !ws(*p) && *p != ')')) return 0;
    *cursor = p;
    return 1;
}
static int grid_parse(const char *text, int32_t tracks[2 * SB_GRID_COLUMNS], int *out_count) {
    memset(tracks, 0, 2 * SB_GRID_COLUMNS * sizeof(*tracks));
    int32_t *minima = tracks + SB_GRID_COLUMNS;
    int count = 0;
    const char *p = text;
    if (!eq_ascii(p, "none")) {
        while (*p) {
            const char *after_word = p;
            if (css_word(&after_word, "repeat") && *after_word == '(') {
                int32_t group[SB_GRID_COLUMNS], group_min[SB_GRID_COLUMNS];
                int repeats = 0, group_count = 0;
                p = after_word + 1;
                while (ws(*p))
                    ++p;
                if (!isdigit((unsigned char)*p))
                    return 0;
                while (isdigit((unsigned char)*p)) {
                    int digit = *p++ - '0';
                    if (repeats > SB_GRID_COLUMNS)
                        return 0;
                    repeats = repeats * 10 + digit;
                }
                if (!repeats || repeats > SB_GRID_COLUMNS)
                    return 0;
                while (ws(*p))
                    ++p;
                if (*p++ != ',')
                    return 0;
                while (ws(*p))
                    ++p;
                for (;;) {
                    if (group_count == SB_GRID_COLUMNS ||
                        !grid_track(&p, &group[group_count], &group_min[group_count]))
                        return 0;
                    ++group_count;
                    if (*p == ')')
                        break;
                    if (!ws(*p))
                        return 0;
                    while (ws(*p))
                        ++p;
                    if (*p == ')')
                        break;
                }
                ++p;
                if (repeats * group_count > SB_GRID_COLUMNS - count)
                    return 0;
                for (int i = 0; i < repeats; ++i)
                    for (int j = 0; j < group_count; ++j) {
                        tracks[count] = group[j];
                        minima[count++] = group_min[j];
                    }
            } else {
                if (count == SB_GRID_COLUMNS ||
                    !grid_track(&p, &tracks[count], &minima[count]))
                    return 0;
                ++count;
            }
            if (*p && !ws(*p))
                return 0;
            while (ws(*p))
                ++p;
        }
        if (!count)
            return 0;
    }
    *out_count = count;
    return 1;
}
static int grid_template_value(const char *text, int32_t tracks[2 * SB_GRID_COLUMNS], int *count) {
    if (eq_ascii(text, "inherit")) { memset(tracks, 0, 2 * SB_GRID_COLUMNS * sizeof *tracks); *count = -1; }
    else if (eq_ascii(text, "initial") || eq_ascii(text, "unset")) {
        memset(tracks, 0, 2 * SB_GRID_COLUMNS * sizeof *tracks); *count = 0;
    } else if (!grid_parse(text, tracks, count)) return 0;
    return 1;
}
static int grid_value(sb_arena *a, decl **first, int prop, const char *text, int imp) {
    int32_t tracks[2 * SB_GRID_COLUMNS]; int count;
    if (!grid_template_value(text, tracks, &count)) return 0;
    return set_declaration(a, first, prop, count, imp, tracks);
}
/* Implicit patterns store intrinsic keywords directly alongside fixed sizes. */
static int grid_auto_track(const char **cursor, int32_t *out, int32_t *minimum) {
    const char *p = *cursor;
    if (css_word(&p, "min-content")) *out = SB_GRID_MIN_CONTENT;
    else if (css_word(&p, "max-content")) *out = SB_GRID_MAX_CONTENT;
    else if (css_word(&p, "minmax") || css_word(&p, "fit-content")) {
        p = *cursor;
        if (!grid_track(&p, out, minimum) || (*out >= 0 && *out < GRID_EM)) return 0;
    } else if (!grid_fixed_track(&p, out)) return 0;
    if (*p && !ws(*p)) return 0;
    *cursor = p;
    return 1;
}
static int grid_auto_parse(const char *text, int32_t tracks[2 * SB_GRID_COLUMNS], int *out_count) {
    memset(tracks, 0, 2 * SB_GRID_COLUMNS * sizeof *tracks);
    int count = 0;
    if (eq_ascii(text, "inherit")) count = -1;
    else if (!eq_ascii(text, "auto") && !eq_ascii(text, "initial") && !eq_ascii(text, "unset")) {
        const char *p = text;
        while (*p) {
            if (count == SB_GRID_COLUMNS) return 0;
            const char *auto_end = p;
            if (css_word(&auto_end, "auto") &&
                (!*auto_end || ws(*auto_end))) {
                tracks[count] = SB_GRID_AUTO;
                p = auto_end;
            } else if (!grid_auto_track(&p, &tracks[count], &tracks[count + SB_GRID_COLUMNS])) return 0;
            ++count;
            while (ws(*p)) ++p;
        }
        if (!count) return 0;
    }
    *out_count = count; return 1;
}
static int grid_auto_value(sb_arena *a, decl **first, int prop, const char *text, int imp) {
    int32_t tracks[2 * SB_GRID_COLUMNS]; int count;
    if (!grid_auto_parse(text, tracks, &count)) return 0;
    return set_declaration(a, first, prop, count, imp, tracks);
}
static int grid_flow_value(char *text, int *out) {
    if (eq_ascii(text, "inherit")) { *out = -1; return 1; }
    if (eq_ascii(text, "initial") || eq_ascii(text, "unset")) { *out = 0; return 1; }
    int direction = -1, dense = 0, count = 0;
    while (*text) {
        char *word = text;
        while (*text && !ws(*text)) ++text;
        if (*text) *text++ = 0;
        while (ws(*text)) ++text;
        if (eq_ascii(word, "row") || eq_ascii(word, "column")) {
            if (direction >= 0) return 0;
            direction = eq_ascii(word, "column");
        } else if (eq_ascii(word, "dense")) {
            if (dense) return 0;
            dense = 1;
        } else return 0;
        ++count;
    }
    if (!count) return 0;
    *out = (direction < 0 ? 0 : direction) | (dense ? 2 : 0);
    return 1;
}
/* Parse one auto-flow arm without committing declarations. */
static int grid_flow_arm(char *text, int32_t *tracks, int *count, int *dense_out) {
    int flow = 0, dense = 0, have_auto = 0;
    *count = 0;
    while (*text) {
        char *word = text;
        text = delimiter(text, " \t\n\r\f");
        if (*text) *text++ = 0;
        while (ws(*text)) ++text;
        if (eq_ascii(word, "auto-flow")) {
            if (flow || *count || have_auto) return 0;
            flow = 1;
        } else if (eq_ascii(word, "dense")) {
            if (dense || *count || have_auto) return 0;
            dense = 1;
        } else {
            if (!flow || have_auto || *count == SB_GRID_COLUMNS) return 0;
            if (eq_ascii(word, "auto")) {
                if (*count) return 0;
                have_auto = 1;
            } else {
                const char *p = word;
                if (!grid_auto_track(&p, &tracks[*count], &tracks[*count + SB_GRID_COLUMNS]) || *p) return 0;
                ++*count;
            }
        }
    }
    *dense_out = dense;
    return flow;
}
/* The supported grid-template shorthand contains the two explicit axes. */
static int grid_template_pair(char *text, int32_t rows[2 * SB_GRID_COLUMNS], int *row_count,
                              int32_t columns[2 * SB_GRID_COLUMNS], int *column_count) {
    memset(rows, 0, 2 * SB_GRID_COLUMNS * sizeof *rows);
    memset(columns, 0, 2 * SB_GRID_COLUMNS * sizeof *columns);
    if (eq_ascii(text, "inherit")) { *row_count = *column_count = -1; return 1; }
    if (eq_ascii(text, "none") || eq_ascii(text, "initial") || eq_ascii(text, "unset")) {
        *row_count = *column_count = 0; return 1;
    }
    char *slash = delimiter(text, "/");
    if (!*slash) return 0;
    *slash++ = 0;
    return grid_parse(trim(text), rows, row_count) && grid_parse(trim(slash), columns, column_count);
}
static int grid_shorthand(sb_arena *a, decl **first, char *text, int imp, bool reset_auto) {
    int32_t rows[2 * SB_GRID_COLUMNS] = {0}, columns[2 * SB_GRID_COLUMNS] = {0};
    int32_t auto_rows[2 * SB_GRID_COLUMNS] = {0}, auto_columns[2 * SB_GRID_COLUMNS] = {0};
    int row_count, column_count, auto_row_count = 0, auto_column_count = 0, flow = 0;
    if (!reset_auto) {
        if (!grid_template_pair(text, rows, &row_count, columns, &column_count)) return 0;
        if (set_declaration(a, first, GRID_ROWS, row_count, imp, rows) ||
            set_declaration(a, first, GRID_COLUMNS, column_count, imp, columns)) return -1;
        return 0;
    }
    if (eq_ascii(text, "none") || eq_ascii(text, "initial") || eq_ascii(text, "unset") ||
        eq_ascii(text, "inherit")) {
        row_count = column_count = eq_ascii(text, "inherit") ? -1 : 0;
        if (row_count < 0) { auto_row_count = -1; auto_column_count = -1; flow = -1; }
    } else {
        char *slash = delimiter(text, "/");
        if (!*slash) return 0;
        *slash++ = 0;
        char *left = trim(text), *right = trim(slash);
        bool left_ok = grid_parse(left, rows, &row_count);
        bool right_ok = grid_parse(right, columns, &column_count);
        if (!left_ok || !right_ok) {
            if (!reset_auto || left_ok == right_ok) return 0;
            int dense;
            if (!left_ok) {
                if (!grid_flow_arm(left, auto_rows, &auto_row_count, &dense)) return 0;
                flow = dense ? 2 : 0;
                row_count = 0;
                memset(rows, 0, sizeof(rows));
            } else {
                if (!grid_flow_arm(right, auto_columns, &auto_column_count, &dense)) return 0;
                column_count = 0;
                memset(columns, 0, sizeof(columns));
                flow = 1 | (dense ? 2 : 0);
            }
        }
    }
    if (set_declaration(a, first, GRID_ROWS, row_count, imp, rows) ||
        set_declaration(a, first, GRID_COLUMNS, column_count, imp, columns)) return -1;
    if (reset_auto &&
        (set_declaration(a, first, GRID_AUTO_ROWS, auto_row_count, imp, auto_rows) ||
         set_declaration(a, first, GRID_AUTO_COLUMN, auto_column_count, imp, auto_columns) ||
         set_declaration(a, first, GRID_AUTO_FLOW, flow, imp, NULL))) return -1;
    return 0;
}
static int set_grid_line(sb_arena *a, decl **first, int prop, int value, int imp, bool negative) {
    decl **slot = first;
    while (*slot && (*slot)->prop != prop) slot = &(*slot)->next;
    if (*slot && (*slot)->important > imp) return 0;
    if (!*slot) {
        *slot = sb_alloc(a, sizeof(**slot));
        if (!*slot) return -1;
        (*slot)->prop = prop;
    }
    (*slot)->value = value;
    (*slot)->important = imp;
    (*slot)->color_kind = COLOR_EXPLICIT;
    (*slot)->grid_negative = negative;
    (*slot)->pending = NULL; (*slot)->has_pending = false; (*slot)->pending_shorthand = false;
    return 0;
}
/* Negative line numbers and spans share a value and carry different markers. */
static int grid_line_value(char *text, int *out, bool *negative_line, bool wide) {
    *negative_line = false;
    if (eq_ascii(text, "auto")) { *out = 0; return 1; }
    if (wide && eq_ascii(text, "inherit")) { *out = INT_MIN; return 1; }
    if (wide && (eq_ascii(text, "initial") || eq_ascii(text, "unset"))) { *out = 0; return 1; }
    bool span = false, have_number = false, negative = false;
    int number = 0;
    while (*text) {
        char *word = text;
        while (*text && !ws(*text)) ++text;
        if (*text) *text++ = 0;
        while (ws(*text)) ++text;
        if (eq_ascii(word, "span")) {
            if (span) return 0;
            span = true;
        } else {
            if (have_number) return 0;
            negative = *word == '-';
            if (*word == '+' || *word == '-') ++word;
            if (*word < '0' || *word > '9') return 0;
            while (*word >= '0' && *word <= '9') {
                int digit = *word++ - '0';
                if (number > (INT_MAX - digit) / 10) return 0;
                number = number * 10 + digit;
            }
            if (*word || !number) return 0;
            have_number = true;
        }
    }
    if (!have_number || (span && negative)) return 0;
    *negative_line = negative;
    *out = (span || negative) ? -number : number;
    return 1;
}
static int grid_line_parts(char *text, size_t limit, int lines[4], bool negatives[4]) {
    memset(lines, 0, 4 * sizeof *lines);
    memset(negatives, 0, 4 * sizeof *negatives);
    char *slash = delimiter(text, "/");
    if (!*slash) {
        if (!grid_line_value(trim(text), &lines[0], &negatives[0], true)) return 0;
        if (lines[0] == INT_MIN)
            for (size_t i = 1; i < limit; ++i) lines[i] = INT_MIN;
    } else {
        size_t count = 0;
        for (;;) {
            slash = delimiter(text, "/");
            char sep = *slash;
            *slash = 0;
            if (count == limit || !grid_line_value(trim(text), &lines[count], &negatives[count], false)) return 0;
            ++count;
            if (!sep) break;
            text = slash + 1;
        }
    }
    return 1;
}
static int grid_line_shorthand(sb_arena *a, decl **first, int prop, char *text, int imp) {
    int lines[4]; bool negatives[4];
    const int area_props[4] = {GRID_ROW_START, GRID_COLUMN_START, GRID_ROW_END, GRID_COLUMN_END};
    int axis_props[2] = {prop == GRID_ROW_SHORTHAND ? GRID_ROW_START : GRID_COLUMN_START,
                         prop == GRID_ROW_SHORTHAND ? GRID_ROW_END : GRID_COLUMN_END};
    const int *props = prop == GRID_AREA_SHORTHAND ? area_props : axis_props;
    size_t limit = prop == GRID_AREA_SHORTHAND ? 4 : 2;
    if (!grid_line_parts(text, limit, lines, negatives)) return 0;
    for (size_t i = 0; i < limit; ++i)
        if (set_grid_line(a, first, props[i], lines[i], imp, negatives[i])) return -1;
    return 0;
}
static int style_charge(sb_view *view, sb_style_budget *budget);
static int custom_syntax(sb_arena *arena, const char *text);
/* The selector identifier scanner also decodes escaped property names. */
static int selector_name(sb_arena *, const char *, size_t, size_t *, const char **, size_t *);
/* The metrics callback currently receives size only. Validate a family
 * list before publishing either of the two supported font longhands. */
static bool font_families(char *p) {
    static const char *const generic_names[] = {
        "serif", "sans-serif", "system-ui", "cursive", "fantasy", "monospace", "math",
        "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded"
    };
    for (;;) {
        while (ws(*p)) ++p;
        if (*p == '"' || *p == '\'') {
            char quote = *p++;
            while (*p && *p != quote) {
                if (*p == '\n' || *p == '\r' || *p == '\f') return false;
                if (*p == '\\' && p[1]) ++p;
                ++p;
            }
            if (*p != quote) return false;
            ++p;
            while (ws(*p)) ++p;
        } else {
            int words = 0;
            bool generic = false;
            while (*p && *p != ',') {
                char *name = p;
                if (*p == '-') ++p;
                if ((unsigned char)*p < 0x80 && (!ident(*p) || isdigit((unsigned char)*p))) return false;
                while (ident(*p) || (unsigned char)*p >= 0x80) ++p;
                char saved = *p;
                *p = 0;
                bool reserved = eq_ascii(name, "inherit") || eq_ascii(name, "initial") ||
                                eq_ascii(name, "unset") || eq_ascii(name, "revert") ||
                                eq_ascii(name, "revert-layer") || eq_ascii(name, "default");
                for (size_t i = 0; i < sizeof generic_names / sizeof generic_names[0]; ++i)
                    if (eq_ascii(name, generic_names[i])) generic = true;
                *p = saved;
                if (reserved) return false;
                if (++words > 1 && generic) return false;
                if (*p && *p != ',' && !ws(*p)) return false;
                while (ws(*p)) ++p;
            }
            if (!words) return false;
        }
        if (!*p) return true;
        if (*p++ != ',') return false;
    }
}

/* Parse optional face descriptors for the metrics shorthand. Each can
 * occur once. A normal token fills any one of the unused positions. */
enum { FONT_DEFAULT_DESCRIPTOR = 1, FONT_STYLE_DESCRIPTOR = 2, FONT_VARIANT_DESCRIPTOR = 4,
       FONT_WEIGHT_DESCRIPTOR = 8, FONT_WIDTH_DESCRIPTOR = 16 };
static int font_descriptor(const char *word) {
    if (eq_ascii(word, "normal")) return FONT_DEFAULT_DESCRIPTOR;
    if (eq_ascii(word, "italic") || eq_ascii(word, "oblique")) return FONT_STYLE_DESCRIPTOR;
    if (eq_ascii(word, "small-caps")) return FONT_VARIANT_DESCRIPTOR;
    if (eq_ascii(word, "bold") || eq_ascii(word, "bolder") || eq_ascii(word, "lighter")) return FONT_WEIGHT_DESCRIPTOR;
    static const char *const widths[] = {"ultra-condensed", "extra-condensed", "condensed", "semi-condensed",
                                         "semi-expanded", "expanded", "extra-expanded", "ultra-expanded"};
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; ++i)
        if (eq_ascii(word, widths[i])) return FONT_WIDTH_DESCRIPTOR;
    if (*word == '+') ++word;
    int weight = 0;
    while (isdigit((unsigned char)*word)) {
        weight = weight * 10 + (*word++ - '0');
        if (weight > 1000) return 0;
    }
    return weight && !*word ? FONT_WEIGHT_DESCRIPTOR : 0;
}

static bool font_metrics_value(char *text, int *size, int *line) {
    char *p = text;
    *line = LINE_NORMAL;
    int seen = 0;
    for (int i = 0; i < 4; ++i) {
        char *after = p;
        while (*after && !ws(*after) && *after != '/') ++after;
        if (!ws(*after)) break;
        char saved = *after;
        *after = 0;
        int kind = font_descriptor(p);
        *after = saved;
        if (!kind) break;
        if (kind != FONT_DEFAULT_DESCRIPTOR && (kind & seen)) return false;
        seen |= kind;
        p = after;
        while (ws(*p)) ++p;
    }
    for (int part = 0; part < 2; ++part) {
        while (ws(*p)) ++p;
        char *token = p;
        while (*p && !ws(*p) && *p != '/') ++p;
        if (!*p || token == p) return false;
        char separator = *p;
        *p = 0;
        bool valid = part ? (line_value(token, line) && *line != LINE_INHERIT) :
                            value(FONT_SIZE, token, size);
        *p = separator;
        if (!valid) return false;
        while (ws(*p)) ++p;
        if (*p != '/') return font_families(p);
        ++p;
    }
    return false;
}

/* Recognize only a complete CSS identifier; decoding is confined to these
 * two CSS-wide keywords and does not alter arbitrary property tokens. */
static int rollback_name(const char *name, size_t length) {
    const char *const words[] = {"revert-layer", "revert"};
    for (int word = 0; word < 2; ++word) {
        size_t i = 0, n = strlen(words[word]);
        if (n != length) continue;
        while (i < n && tolower((unsigned char)name[i]) == words[word][i]) ++i;
        if (i == n) return word + 1;
    }
    return 0;
}
static int rollback_keyword(sb_arena *arena, const char *text) {
    size_t length = strlen(text), cursor = 0, name_length;
    if (arena->view && arena->view->style_budget && memchr(text, '\\', length))
        for (size_t i = 0; i < length; i += 64)
            if (style_charge(arena->view, arena->view->style_budget)) return -1;
    const char *name;
    selector_trivia(text, length, &cursor, NULL);
    int parsed = selector_name(arena, text, length, &cursor, &name, &name_length);
    if (parsed < 0) return -1;
    if (!parsed) return 0;
    selector_trivia(text, length, &cursor, NULL);
    return cursor == length ? rollback_name(name, name_length) : 0;
}

static decl *declarations(sb_arena *a, char *s, int *failed);

/* Probe the existing pending-shorthand expansion to obtain its actual
 * longhand slots. The temporary declaration is never applied or retained. */
static int revert_declaration(sb_arena *a, decl **first, int p, const char *name, const char *raw, int imp) {
    if (p < 0) return 0;
    if (p == TEXT_ALIGN)
        return set_pending(a, first, TEXT_ALIGN, imp, raw, true) ||
               set_pending(a, first, TEXT_ALIGN_LAST, imp, raw, true) ? -1 : 0;
    if (p < PROPERTIES) return set_pending(a, first, p, imp, raw, false);
    if (p == ALL_SHORTHAND) {
        for (int i = 0; i < PROPERTIES; ++i)
            if (set_pending(a, first, i, imp, raw, false)) return -1;
        return 0;
    }
    if (p == GRID_SHORTHAND) {
        const int slots[] = {GRID_ROWS, GRID_COLUMNS, GRID_AUTO_ROWS, GRID_AUTO_COLUMN, GRID_AUTO_FLOW};
        for (size_t i = 0; i < sizeof slots / sizeof slots[0]; ++i)
            if (set_pending(a, first, slots[i], imp, raw, true)) return -1;
        return 0;
    }
    sb_arena probe = {.view = a->view};
    size_t length = strlen(name);
    const char suffix[] = ":var(--internal-revert-probe)";
    if (length > SIZE_MAX - sizeof suffix) return sb_fail(a->view, "CSS declaration too large");
    char *text = sb_alloc(&probe, length + sizeof suffix);
    if (!text) return -1;
    memcpy(text, name, length);
    memcpy(text + length, suffix, sizeof suffix);
    int failed = 0;
    decl *parsed = declarations(&probe, text, &failed);
    for (decl *d = parsed; d && !failed; d = d->next)
        if (d->prop >= 0 && d->prop < PROPERTIES &&
            set_pending(a, first, d->prop, imp, raw, d->pending_shorthand)) failed = 1;
    sb_release(&probe);
    return failed ? -1 : 0;
}

static decl *declarations(sb_arena *a, char *s, int *failed) {
    decl *first = NULL;
    while (*s) {
        char *end = delimiter_mode(s, ";", 1), *colon, *v, *bang;
        char sep = *end;
        *end = 0;
        colon = delimiter_mode(s, ":", 1);
        if (*colon) {
            *colon = 0;
            char *name = trim(s);
            int p = -1, n, imp = 0;
            if (strchr(name, '\\')) {
                const char *decoded;
                size_t at = 0, length = strlen(name), decoded_length;
                int parsed = selector_name(a, name, length, &at, &decoded, &decoded_length);
                if (parsed < 0) { *failed = 1; return first; }
                if (parsed && at == length) p = property(decoded);
            } else p = property(name);
            v = trim(colon + 1);
            bang = delimiter(v, "!");
            if (*bang) {
                *bang = 0;
                if (eq_ascii(trim(bang + 1), "important"))
                    imp = 1;
                else
                    p = -2;
                v = trim(v);
            }
            int rollback = 0;
            if (p >= 0 && (*v == '\\' || tolower((unsigned char)*v) == 'r')) {
                rollback = rollback_keyword(a, v);
                if (rollback < 0) { *failed = 1; return first; }
            }
            if (name[0] == '-' && name[1] == '-' && name[2]) {
                const char *q = name + 2;
                while (*q && (ident(*q) || (unsigned char)*q >= 0x80)) ++q;
                if ((size_t)(q - name) > 256) {
                    sb_fail(a->view, "CSS custom property name limit exceeded"); *failed = 1; return first;
                }
                int syntax = !*q && p != -2 ? custom_syntax(a, v) : 0;
                if (syntax < 0) { *failed = 1; return first; }
                if (syntax) {
                    decl *d = first;
                    int custom_count = 0;
                    while (d && (d->prop != -1 || strcmp(d->custom->name, name))) {
                        if (a->view->style_budget && style_charge(a->view, a->view->style_budget)) {
                            *failed = 1; return first;
                        }
                        if (d->prop == -1) ++custom_count;
                        d = d->next;
                    }
                    if (!d) {
                        if (custom_count >= CUSTOM_LIMIT) {
                            sb_fail(a->view, "CSS custom property limit exceeded"); *failed = 1; return first;
                        }
                        d = sb_alloc(a, sizeof *d);
                        custom_decl *custom = sb_alloc(a, sizeof *custom);
                        if (!d || !custom) { *failed = 1; return first; }
                        d->prop = -1; d->custom = custom; d->next = first; first = d;
                        custom->name = name;
                    }
                    if (!d->custom->value || d->important <= imp) {
                        d->important = imp; d->custom->value = v;
                    }
                }
            } else if (rollback) {
                if (revert_declaration(a, &first, p, name, v, imp)) *failed = 1;
            } else if (p == ALL_SHORTHAND && (contains_var(v) || eq_ascii(v, "inherit") ||
                                               eq_ascii(v, "initial") || eq_ascii(v, "unset"))) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax) for (int i = 0; i < PROPERTIES; ++i)
                    if (set_pending(a, &first, i, imp, v, PENDING_ALL)) { *failed = 1; break; }
            } else if (p == FONT_SHORTHAND) {
                int size, line;
                if (contains_var(v) || eq_ascii(v, "inherit") || eq_ascii(v, "initial") || eq_ascii(v, "unset")) {
                    int syntax = custom_syntax(a, v);
                    if (syntax < 0 || (syntax && (set_pending(a, &first, FONT_SIZE, imp, v, true) ||
                                                 set_pending(a, &first, LINE_HEIGHT, imp, v, true)))) *failed = 1;
                } else if (font_metrics_value(v, &size, &line) &&
                           (set_declaration(a, &first, FONT_SIZE, size, imp, NULL) ||
                            set_declaration(a, &first, LINE_HEIGHT, line, imp, NULL))) *failed = 1;
            } else if (p == OBJECT_POSITION && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, OBJECT_X, imp, v, true) ||
                                    set_pending(a, &first, OBJECT_Y, imp, v, true))) *failed = 1;
            } else if (border_property(p)) {
                bool pending = contains_var(v);
                int syntax = pending ? custom_syntax(a, v) : 1;
                if (syntax < 0 || (syntax && border_declaration(a, &first, p, v, imp, pending)))
                    *failed = 1;
            } else if (p == FLEX_SHORTHAND && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax)
                    for (int i = 0; i < 3; ++i)
                        if (set_pending(a, &first, FLEX_GROW + i, imp, v, true)) { *failed = 1; break; }
            } else if ((p == PLACE_ITEMS || p == PLACE_SELF || p == PLACE_CONTENT) && contains_var(v)) {
                int syntax = custom_syntax(a, v), align, justify;
                place_properties(p, &align, &justify);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, align, imp, v, true) ||
                                    set_pending(a, &first, justify, imp, v, true))) *failed = 1;
            } else if (p == FLEX_FLOW && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, FLEX_DIRECTION, imp, v, true) ||
                                    set_pending(a, &first, FLEX_WRAP, imp, v, true))) *failed = 1;
            } else if (p == GRID_AREA_SHORTHAND && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax) {
                    for (int i = 0; i < 4; ++i)
                        if (set_pending(a, &first, GRID_ROW_START + i, imp, v, 2)) { *failed = 1; break; }
                }
            } else if ((p == GRID_ROW_SHORTHAND || p == GRID_COLUMN_SHORTHAND) && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                int first_property = p == GRID_ROW_SHORTHAND ? GRID_ROW_START : GRID_COLUMN_START;
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, first_property, imp, v, true) ||
                                    set_pending(a, &first, first_property + 1, imp, v, true))) *failed = 1;
            } else if (p == GRID_TEMPLATE_SHORTHAND && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, GRID_ROWS, imp, v, true) ||
                                    set_pending(a, &first, GRID_COLUMNS, imp, v, true))) *failed = 1;
            } else if (p == BACKGROUND_SHORTHAND && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax) {
                    static const int properties[] = {BACKGROUND, BACKGROUND_IMAGE, BACKGROUND_CLIP, BACKGROUND_ORIGIN,
                                                     BACKGROUND_POSITION, BACKGROUND_SIZE, BACKGROUND_REPEAT};
                    for (size_t i = 0; i < sizeof properties / sizeof properties[0]; ++i)
                        if (set_pending(a, &first, properties[i], imp, v, true)) { *failed = 1; break; }
                }
            } else if ((p == MARGIN_INLINE_SHORTHAND || p == MARGIN_BLOCK_SHORTHAND ||
                        p == PADDING_INLINE_SHORTHAND || p == PADDING_BLOCK_SHORTHAND ||
                        p == INSET_INLINE_SHORTHAND || p == INSET_BLOCK_SHORTHAND) && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                int start, end;
                uint8_t axis;
                (void)logical_edges(p, &start, &end, &axis);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, start, imp, v, axis) ||
                                    set_pending(a, &first, end, imp, v, axis))) *failed = 1;
            } else if ((p == MARGIN_SHORTHAND || p == PADDING_SHORTHAND ||
                        p == INSET_SHORTHAND || p == GAP_SHORTHAND) && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax) {
                    int first_property = p == MARGIN_SHORTHAND ? MARGIN_TOP :
                                         p == PADDING_SHORTHAND ? PADDING_TOP :
                                         p == INSET_SHORTHAND ? INSET_TOP : ROW_GAP;
                    int components = p == GAP_SHORTHAND ? 2 : 4;
                    for (int i = 0; i < components; ++i)
                        if (set_pending(a, &first, first_property + i, imp, v, true)) { *failed = 1; break; }
                }
            } else if (p == DECORATION_SHORTHAND && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, DECORATION_LINE, imp, v, true) ||
                                    set_pending(a, &first, DECORATION_COLOR, imp, v, true))) *failed = 1;
            } else if (p == TEXT_ALIGN && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax && (set_pending(a, &first, TEXT_ALIGN, imp, v, true) ||
                                    set_pending(a, &first, TEXT_ALIGN_LAST, imp, v, true))) *failed = 1;
            } else if (pending_property(p) && contains_var(v)) {
                int syntax = custom_syntax(a, v);
                if (syntax < 0) *failed = 1;
                else if (syntax) {
                    if (set_pending(a, &first, p, imp, v, false)) *failed = 1;
                }
            } else if (p == DECORATION_SHORTHAND &&
                       (eq_ascii(v, "inherit") || eq_ascii(v, "initial") || eq_ascii(v, "unset"))) {
                bool inherit = eq_ascii(v, "inherit");
                if (set_declaration(a, &first, DECORATION_LINE, inherit ? -1 : 0, imp, NULL) ||
                    set_color_declaration(a, &first, DECORATION_COLOR, 0, imp,
                                          inherit ? COLOR_INHERIT : COLOR_CURRENT)) *failed = 1;
            } else if (p == DECORATION_LINE &&
                       (eq_ascii(v, "inherit") || eq_ascii(v, "initial") || eq_ascii(v, "unset"))) {
                if (set_declaration(a, &first, p, eq_ascii(v, "inherit") ? -1 : 0, imp, NULL)) *failed = 1;
            } else if (p == DECORATION_COLOR &&
                       (eq_ascii(v, "inherit") || eq_ascii(v, "initial") || eq_ascii(v, "unset"))) {
                if (set_color_declaration(a, &first, p, 0, imp,
                                          eq_ascii(v, "inherit") ? COLOR_INHERIT : COLOR_CURRENT)) *failed = 1;
            } else if (p == BACKGROUND_SHORTHAND && background_shorthand(a, &first, v, imp))
                *failed = 1;
            else if (p == BACKGROUND_POSITION || p == BACKGROUND_SIZE) {
                if (tile_declaration(a, &first, p, v, imp)) *failed = 1;
            } else if (p == BACKGROUND_IMAGE && image_declaration(a, &first, v, imp))
                *failed = 1;
            else if ((p == MARGIN_SHORTHAND || p == MARGIN_INLINE_SHORTHAND ||
                 p == MARGIN_BLOCK_SHORTHAND || p == PADDING_SHORTHAND ||
                 p == PADDING_INLINE_SHORTHAND || p == PADDING_BLOCK_SHORTHAND || p == INSET_SHORTHAND ||
                 p == INSET_INLINE_SHORTHAND || p == INSET_BLOCK_SHORTHAND ||
                 p == DECORATION_SHORTHAND || p == PLACE_ITEMS || p == PLACE_SELF || p == PLACE_CONTENT ||
                 p == FLEX_FLOW || p == FLEX_SHORTHAND ||
                 p == OBJECT_POSITION ||
                 p == GAP_SHORTHAND) &&
                shorthand(a, &first, p, v, imp))
                *failed = 1;
            else if ((p == GRID_SHORTHAND || p == GRID_TEMPLATE_SHORTHAND) &&
                     grid_shorthand(a, &first, v, imp, p == GRID_SHORTHAND))
                *failed = 1;
            else if ((p == GRID_COLUMNS || p == GRID_ROWS) && grid_value(a, &first, p, v, imp))
                *failed = 1;
            else if ((p == GRID_AUTO_ROWS || p == GRID_AUTO_COLUMN) && grid_auto_value(a, &first, p, v, imp))
                *failed = 1;
            else if ((p == GRID_ROW_SHORTHAND || p == GRID_COLUMN_SHORTHAND || p == GRID_AREA_SHORTHAND) &&
                     grid_line_shorthand(a, &first, p, v, imp)) *failed = 1;
            else if (p >= GRID_ROW_START && p <= GRID_COLUMN_END) {
                bool negative;
                if (grid_line_value(v, &n, &negative, true) && set_grid_line(a, &first, p, n, imp, negative)) *failed = 1;
            }
            else if (p == GRID_AUTO_FLOW) {
                if (grid_flow_value(v, &n) && set_declaration(a, &first, p, n, imp, NULL)) *failed = 1;
            }
            else if (p == ORDER && eq_ascii(v, "inherit")) {
                if (set_order_declaration(a, &first, 0, imp, true)) *failed = 1;
            } else if (p == ORDER && value(p, v, &n)) {
                if (set_order_declaration(a, &first, n, imp, false)) *failed = 1;
            }
            else if (p == Z_INDEX) {
                z_kind kind;
                if (z_index_value(v, &n, &kind) && set_z_declaration(a, &first, n, imp, kind))
                    *failed = 1;
            }
            else if (p == TEXT_ALIGN && value(p, v, &n)) {
                int last = n == ALIGN_INHERIT ? -1 : SB_ALIGN_AUTO;
                if (set_declaration(a, &first, TEXT_ALIGN, n, imp, NULL) ||
                    set_declaration(a, &first, TEXT_ALIGN_LAST, last, imp, NULL))
                    *failed = 1;
            }
            else if ((p == COLOR || p == BACKGROUND || p == DECORATION_COLOR) &&
                     eq_ascii(v, "currentcolor")) {
                if (set_color_declaration(a, &first, p, 0, imp, COLOR_CURRENT))
                    *failed = 1;
            } else if (p == BACKGROUND && eq_ascii(v, "inherit")) {
                if (set_color_declaration(a, &first, p, 0, imp, COLOR_INHERIT))
                    *failed = 1;
            } else if (p >= 0 && p < PROPERTIES && p != GRID_COLUMNS && p != GRID_ROWS &&
                     p != GRID_AUTO_ROWS && p != GRID_AUTO_COLUMN && p != GRID_AUTO_FLOW &&
                     !(p >= GRID_ROW_START && p <= GRID_COLUMN_END) &&
                     p != BACKGROUND_IMAGE && p != ORDER && p != Z_INDEX &&
                     value(p, v, &n) && set_declaration(a, &first, p, n, imp, NULL))
                *failed = 1;
            if (*failed)
                return first;
        }
        if (!sep)
            break;
        s = end + 1;
    }
    return first;
}
/* Attribute selectors share identifier and string escape decoding. */
static unsigned char ascii_lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}
static bool html_attribute_insensitive(const char *name, size_t length) {
    static const char *const names[] = {
        "accept", "accept-charset", "align", "alink", "axis", "bgcolor", "charset", "checked",
        "clear", "codetype", "color", "compact", "declare", "defer", "dir", "direction",
        "disabled", "enctype", "face", "frame", "hreflang", "http-equiv", "lang", "language",
        "link", "media", "method", "multiple", "nohref", "noresize", "noshade", "nowrap",
        "readonly", "rel", "rev", "rules", "scope", "scrolling", "selected", "shape", "target",
        "text", "type", "valign", "valuetype", "vlink"
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        size_t j = 0;
        while (j < length && names[i][j] && ascii_lower((unsigned char)name[j]) == (unsigned char)names[i][j]) ++j;
        if (j == length && !names[i][j]) return true;
    }
    return false;
}
static int style_charge(sb_view *view, sb_style_budget *budget);
/* Decode escapes into arena storage only when the token actually contains one. */
static int selector_decode(sb_arena *arena, const char *s, size_t length, bool string,
                           const char **out, size_t *out_length) {
    if (!memchr(s, '\\', length)) { *out = s; *out_length = length; return 1; }
    if (length > (SIZE_MAX - 1) / 3) return -2;
    char *decoded = sb_alloc(arena, length * 3 + 1);
    if (!decoded) return -2;
    size_t i = 0, used = 0;
    while (i < length) {
        if (s[i] != '\\') { decoded[used++] = s[i++]; continue; }
        ++i;
        unsigned cp = 0;
        if (i == length) cp = 0xfffd;
        else if (s[i] == '\n' || s[i] == '\r' || s[i] == '\f') {
            if (!string) return 0;
            if (s[i++] == '\r' && i < length && s[i] == '\n') ++i;
            continue;
        } else if (hex(s[i]) < 0) { decoded[used++] = s[i++]; continue; }
        else {
            int digits = 0, h;
            while (i < length && digits < 6 && (h = hex(s[i])) >= 0) {
                cp = cp * 16 + (unsigned)h; ++i; ++digits;
            }
            if (i < length && ws(s[i])) {
                if (s[i++] == '\r' && i < length && s[i] == '\n') ++i;
            }
            if (!cp || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
        }
        if (cp < 0x80) decoded[used++] = (char)cp;
        else if (cp < 0x800) { decoded[used++] = (char)(0xc0 | (cp >> 6)); decoded[used++] = (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) { decoded[used++] = (char)(0xe0 | (cp >> 12)); decoded[used++] = (char)(0x80 | ((cp >> 6) & 63)); decoded[used++] = (char)(0x80 | (cp & 63)); }
        else { decoded[used++] = (char)(0xf0 | (cp >> 18)); decoded[used++] = (char)(0x80 | ((cp >> 12) & 63)); decoded[used++] = (char)(0x80 | ((cp >> 6) & 63)); decoded[used++] = (char)(0x80 | (cp & 63)); }
    }
    decoded[used] = 0; *out = decoded; *out_length = used;
    return 1;
}
static int attribute_selector(sb_arena *arena, const char *s, size_t len, size_t *cursor, term *out) {
    size_t i = *cursor + 1;
    selector_trivia(s, len, &i, NULL);
    /* This document model represents no-namespace attributes. Both an
     * explicit empty namespace and a wildcard namespace can select them. */
    size_t after_star = i < len && s[i] == '*' ? selector_comments_end(s, len, i + 1) : i;
    if (after_star > i && after_star < len && s[after_star] == '|') i = after_star + 1;
    else if (i < len && s[i] == '|') ++i;
    i = selector_comments_end(s, len, i);
    const char *name;
    size_t name_length;
    int parsed = selector_name(arena, s, len, &i, &name, &name_length);
    if (parsed <= 0) return parsed;
    selector_trivia(s, len, &i, NULL);
    attr_op op = ATTR_PRESENT;
    if (i < len && s[i] != ']') {
        if (s[i] == '=') { op = ATTR_EQUAL; ++i; }
        else if (i + 1 < len && s[i + 1] == '=') {
            switch (s[i]) {
            case '~': op = ATTR_WORD; break;
            case '|': op = ATTR_DASH; break;
            case '^': op = ATTR_PREFIX; break;
            case '$': op = ATTR_SUFFIX; break;
            case '*': op = ATTR_SUBSTRING; break;
            default: return 0;
            }
            i += 2;
        } else return 0;
    }
    const char *value = NULL;
    size_t value_length = 0;
    unsigned char case_mode = 0;
    if (op != ATTR_PRESENT) {
        selector_trivia(s, len, &i, NULL);
        if (i == len) return 0;
        if (s[i] == '\'' || s[i] == '"') {
            char quote = s[i++];
            size_t start = i;
            while (i < len && s[i] != quote) {
                if (s[i] == '\n' || s[i] == '\r' || s[i] == '\f') return 0;
                if (s[i++] == '\\' && i < len) {
                    if (s[i++] == '\r' && i < len && s[i] == '\n') ++i;
                }
            }
            if (i == len) return 0;
            parsed = selector_decode(arena, s + start, i - start, true, &value, &value_length);
            if (parsed <= 0) return parsed;
            ++i;
        } else {
            parsed = selector_name(arena, s, len, &i, &value, &value_length);
            if (parsed <= 0) return parsed;
        }
        selector_trivia(s, len, &i, NULL);
        if (i < len && (s[i] == 'i' || s[i] == 'I' || s[i] == 's' || s[i] == 'S')) {
            case_mode = s[i] == 'i' || s[i] == 'I' ? 1 : 2;
            ++i;
            selector_trivia(s, len, &i, NULL);
        }
    }
    if (i == len || s[i] != ']') return 0;
    attr_selector *attribute = sb_alloc(arena, sizeof *attribute);
    if (!attribute) return -2;
    *attribute = (attr_selector){.name = name, .length = name_length,
        .value = value, .value_length = value_length, .op = op, .case_mode = case_mode,
        .html_insensitive = html_attribute_insensitive(name, name_length)};
    if (op == ATTR_SUBSTRING && value_length) {
        if (value_length > SIZE_MAX / sizeof(size_t)) return -2;
        sb_style_budget *budget = arena->view ? arena->view->style_budget : NULL;
        for (int folded = 0; folded < 2; ++folded) {
            size_t *failure = sb_alloc(arena, value_length * sizeof *failure);
            if (!failure) return -2;
            attribute->failure[folded] = failure;
            failure[0] = 0;
            for (size_t j = 1, k = 0; j < value_length; ++j) {
                if (budget && style_charge(arena->view, budget)) return -2;
                unsigned char c = (unsigned char)value[j];
                if (folded) c = ascii_lower(c);
                while (k) {
                    if (budget && style_charge(arena->view, budget)) return -2;
                    unsigned char d = (unsigned char)value[k];
                    if (folded) d = ascii_lower(d);
                    if (c == d) break;
                    k = failure[k - 1];
                }
                unsigned char d = (unsigned char)value[k];
                if (folded) d = ascii_lower(d);
                if (c == d) ++k;
                failure[j] = k;
            }
        }
    }
    out->kind = TERM_ATTRIBUTE;
    out->attribute = attribute;
    *cursor = i + 1;
    return 1;
}
static int filtered_kind(unsigned char kind) {
    return kind == TERM_FILTERED_CHILD || kind == TERM_FILTERED_LAST_CHILD;
}
static int list_kind(unsigned char kind) {
    return kind == TERM_IS || kind == TERM_WHERE || kind == TERM_NOT ||
           kind == TERM_HAS || filtered_kind(kind);
}
enum { DEP_CHECKED = 1, DEP_VALIDITY = 2, DEP_PLACEHOLDER = 4 };
static unsigned selector_dependencies(const selector *sel) {
    unsigned dependencies = 0;
    for (int i = 0; i < sel->term_count; ++i) {
        const term *t = &sel->terms[i];
        if (t->kind == TERM_CHECKED) dependencies |= DEP_CHECKED;
        else if (t->kind == TERM_VALID || t->kind == TERM_INVALID) dependencies |= DEP_VALIDITY;
        else if (t->kind == TERM_PLACEHOLDER) dependencies |= DEP_PLACEHOLDER;
        if (list_kind(t->kind))
            for (const logical_branch *b = t->list->branches; b; b = b->next)
                dependencies |= selector_dependencies(&b->sel);
    }
    return dependencies;
}
static relation_kind combinator(char c) {
    return c == '>' ? REL_CHILD : c == '+' ? REL_ADJACENT :
           c == '~' ? REL_SUBSEQUENT : REL_DESCENDANT;
}
/* Consume class and ID identifiers without modifying the shared stylesheet.
 * Hex escapes decode to UTF-8, with CSS replacement for invalid code points. */
static int selector_name(sb_arena *arena, const char *s, size_t len, size_t *cursor,
                         const char **name, size_t *length) {
    size_t i = *cursor, start = i;
    if (i == len || (!(s[i] == '\\') && (unsigned char)s[i] < 0x80 &&
        !ident_start(s + i, len - i))) return 0;
    if (s[i] == '-' && (i + 1 == len ||
        ((unsigned char)s[i + 1] < 0x80 && !ident(s[i + 1]) && s[i + 1] != '\\')))
        return 0;
    size_t end = i;
    while (end < len) {
        if (ident(s[end]) || (unsigned char)s[end] >= 0x80) { ++end; continue; }
        if (s[end] != '\\') break;
        if (++end == len) break; /* An EOF escape decodes to U+FFFD. */
        if (s[end] == '\n' || s[end] == '\r' || s[end] == '\f') return 0;
        if (hex(s[end]) < 0) { ++end; continue; }
        int digits = 0;
        while (end < len && digits < 6 && hex(s[end]) >= 0) { ++end; ++digits; }
        if (end < len && ws(s[end])) {
            if (s[end++] == '\r' && end < len && s[end] == '\n') ++end;
        }
    }
    int parsed = selector_decode(arena, s + start, end - start, false, name, length);
    if (parsed <= 0) return parsed;
    *cursor = end;
    return 1;
}
static int parse_selector(sb_arena *, char *, size_t, selector *, int, int *, bool, bool, bool);

/* Parse each branch independently. Only ordinary syntax failures can be
 * forgiven. Resource limits and cancellation propagate through every list. */
static int parse_selector_list(sb_arena *arena, char *s, size_t len, size_t *cursor,
                               term *t, int depth, int *remaining, int *specificity, bool inside_has,
                               bool query_eof, bool strict_support) {
    bool relative = t->kind == TERM_HAS;
    if (relative && inside_has) return 0;
    if (depth == LOGICAL_DEPTH) return -1;
    t->list = sb_alloc(arena, sizeof *t->list);
    if (!t->list) return -2;
    *t->list = (selector_list){0};
    char *start = s + *cursor;
    logical_branch **tail = &t->list->branches;
    int best = 0;
    for (int count = 0; ; ++count) {
        if (count == SELECTOR_LIST) return -1;
        char *end = delimiter_mode(start, ",)", 1);
        bool implicit_close = end >= s + len;
        if (implicit_close) {
            /* CSS Syntax closes a function at query EOF; stylesheet preludes
             * have their own recovery and must not use this shortcut. */
            if (!query_eof) return 0;
            end = s + len;
        }
        relation_kind anchor = REL_DESCENDANT;
        if (relative) {
            size_t leading = 0;
            selector_trivia(start, (size_t)(end - start), &leading, NULL);
            start += leading;
            if (start < end) anchor = combinator(*start);
            if (anchor != REL_DESCENDANT) ++start;
        }
        selector child;
        int parsed = parse_selector(arena, start, (size_t)(end - start), &child,
                                    depth + 1, remaining, inside_has || relative, query_eof, strict_support);
        if (parsed < 0 || (!parsed && (strict_support || (t->kind != TERM_IS && t->kind != TERM_WHERE))))
            return parsed;
        if (parsed) {
            child.parts[0].relation = anchor;
            logical_branch *branch = sb_alloc(arena, sizeof *branch);
            if (!branch) return -2;
            branch->sel = child;
            branch->next = NULL;
            *tail = branch;
            tail = &branch->next;
            if (child.specificity > best) best = child.specificity;
        }
        if (implicit_close || *end == ')') {
            *cursor = (size_t)(end - s) + (implicit_close ? 0 : 1);
            if (t->kind != TERM_WHERE) *specificity += best;
            return 1;
        }
        start = end + 1;
    }
}

/* The term budget spans all branches, keeping each specificity component
 * below the radix even when multiple logical selectors are chained. */
static int parse_selector(sb_arena *arena, char *s, size_t len, selector *out,
                          int depth, int *remaining, bool inside_has, bool query_eof, bool strict_support) {
    size_t i = 0;
    int ids = 0, classes = 0, types = 0, nested = 0;
    relation_kind relation = REL_DESCENDANT;
    memset(out, 0, sizeof(*out));
    selector_trivia(s, len, &i, NULL);
    while (i < len) {
        if (out->part_count == SELECTOR_PARTS)
            return -1;
        compound *part = &out->parts[out->part_count++];
        part->first = out->term_count;
        part->relation = relation;
        int have_type = 0;
        /* Wildcard and empty namespace prefixes need no binding. The
         * document model contains HTML-namespace elements only. */
        bool empty_namespace = s[i] == '|';
        size_t after_star = s[i] == '*' ? selector_comments_end(s, len, i + 1) : i;
        if (empty_namespace || (after_star > i && after_star < len && s[after_star] == '|')) {
            i = empty_namespace ? i + 1 : after_star + 1;
            i = selector_comments_end(s, len, i);
            if (i == len || (s[i] != '*' && s[i] != '\\' &&
                (unsigned char)s[i] < 0x80 && !ident_start(s + i, len - i))) return 0;
        }
        if (s[i] == '*') {
            ++i;
            have_type = 1;
            if (empty_namespace) {
                if (out->term_count == SELECTOR_TERMS) return -1;
                out->terms[out->term_count++] = (term){.kind = TERM_NO_NAMESPACE};
            }
        } else if (s[i] == '\\' || (unsigned char)s[i] >= 0x80 || ident_start(s + i, len - i)) {
            const char *name;
            size_t length;
            int parsed = selector_name(arena, s, len, &i, &name, &length);
            if (parsed <= 0) return parsed;
            if (out->term_count == SELECTOR_TERMS)
                return -1;
            out->terms[out->term_count++] = (term){.kind = empty_namespace ? TERM_NO_NAMESPACE : TERM_TYPE,
                                                   .name = name, .length = length};
            ++types;
            have_type = 1;
        }
        for (;;) {
            size_t after = selector_comments_end(s, len, i);
            if (after == len || (s[after] != '.' && s[after] != '#' && s[after] != ':' && s[after] != '['))
                break;
            i = after;
            if (s[i] == '[') {
                if (out->term_count == SELECTOR_TERMS) return -1;
                int parsed = attribute_selector(arena, s, len, &i, &out->terms[out->term_count]);
                if (parsed <= 0) return parsed;
                ++out->term_count;
                ++classes;
                continue;
            }
            char prefix = s[i++];
            if (prefix != '#') i = selector_comments_end(s, len, i);
            unsigned char kind = prefix == '#' ? TERM_ID : TERM_CLASS;
            size_t start = i;
            sb_css_anb formula = {0};
            int functional = 0;
            const char *decoded = NULL;
            size_t decoded_length = 0;
            int parsed_name = selector_name(arena, s, len, &i, &decoded, &decoded_length);
            if (parsed_name <= 0) return parsed_name;
            if (prefix == ':') {
                static const struct { const char *name; unsigned char kind; } pseudos[] = {
                    {"link", TERM_LINK}, {"any-link", TERM_LINK}, {"visited", TERM_VISITED}, {"lang", TERM_LANG},
                    {"enabled", TERM_ENABLED}, {"disabled", TERM_DISABLED},
                    {"checked", TERM_CHECKED},
                    {"default", TERM_DEFAULT},
                    {"indeterminate", TERM_INDETERMINATE},
                    {"valid", TERM_VALID}, {"invalid", TERM_INVALID},
                    {"placeholder-shown", TERM_PLACEHOLDER},
                    {"required", TERM_REQUIRED}, {"optional", TERM_OPTIONAL},
                    {"read-only", TERM_READ_ONLY}, {"read-write", TERM_READ_WRITE},
                    {"defined", TERM_DEFINED},
                    {"is", TERM_IS}, {"where", TERM_WHERE}, {"not", TERM_NOT},
                    {"has", TERM_HAS},
                    {"root", TERM_ROOT}, {"scope", TERM_SCOPE},
                    {"first-child", TERM_FIRST_CHILD},
                    {"last-child", TERM_LAST_CHILD}, {"only-child", TERM_ONLY_CHILD},
                    {"empty", TERM_EMPTY}, {"first-of-type", TERM_FIRST_OF_TYPE},
                    {"last-of-type", TERM_LAST_OF_TYPE}, {"only-of-type", TERM_ONLY_OF_TYPE},
                    {"nth-child", TERM_NTH_CHILD}, {"nth-last-child", TERM_NTH_LAST_CHILD},
                    {"nth-of-type", TERM_NTH_OF_TYPE}, {"nth-last-of-type", TERM_NTH_LAST_OF_TYPE}
                };
                kind = 0;
                for (size_t p = 0; p < sizeof pseudos / sizeof pseudos[0]; ++p) {
                    size_t n = strlen(pseudos[p].name), j = 0;
                    if (n != decoded_length) continue;
                    while (j < n && ascii_lower((unsigned char)decoded[j]) == pseudos[p].name[j]) ++j;
                    if (j == n) { kind = pseudos[p].kind; break; }
                }
                if (!kind) return 0;
                if (kind == TERM_LANG) {
                    if (i == len || s[i++] != '(') return 0;
                    selector_trivia(s, len, &i, NULL);
                    int language = selector_name(arena, s, len, &i, &decoded, &decoded_length);
                    if (language <= 0) return language;
                    selector_trivia(s, len, &i, NULL);
                    if (i == len || s[i++] != ')') return 0;
                }
                functional = kind == TERM_NTH_CHILD || kind == TERM_NTH_LAST_CHILD ||
                             kind == TERM_NTH_OF_TYPE || kind == TERM_NTH_LAST_OF_TYPE;
                if (functional || list_kind(kind)) {
                    if (i == len || s[i++] != '(') return 0;
                }
                if (functional) {
                    size_t arg = i;
                    bool has_comment = false;
                    while (i < len && s[i] != ')') {
                        size_t end = selector_comment_end(s, len, i);
                        if (end != i) { has_comment = true; i = end; continue; }
                        if (i > arg && ws(s[i - 1]) && i + 2 < len &&
                            ascii_lower(s[i]) == 'o' && ascii_lower(s[i + 1]) == 'f' &&
                            !ident(s[i + 2])) break;
                        ++i;
                    }
                    if (i == len) return 0;
                    const char *anb = s + arg;
                    if (has_comment) {
                        char *copy = sb_copy(arena, anb, i - arg);
                        if (!copy) return -2;
                        comments(copy);
                        anb = copy;
                    }
                    if (!sb_css_parse_anb(anb, i - arg, &formula)) return 0;
                    if (s[i] == ')') ++i;
                    else {
                        if (kind != TERM_NTH_CHILD && kind != TERM_NTH_LAST_CHILD) return 0;
                        kind = kind == TERM_NTH_CHILD ? TERM_FILTERED_CHILD : TERM_FILTERED_LAST_CHILD;
                        i += 2; /* of */
                        ++classes;
                    }
                }
                if (list_kind(kind)) {
                    if (out->term_count == SELECTOR_TERMS) return -1;
                    term *t = &out->terms[out->term_count++];
                    t->kind = kind;
                    int parsed = parse_selector_list(arena, s, len, &i, t, depth, remaining,
                                                     &nested, inside_has, query_eof, strict_support);
                    if (parsed <= 0) return parsed;
                    t->list->filter = formula;
                    continue;
                }
            }
            if (out->term_count == SELECTOR_TERMS)
                return -1;
            term *t = &out->terms[out->term_count++];
            t->kind = kind;
            if (functional) t->formula = formula;
            else if (decoded) { t->name = decoded; t->length = decoded_length; }
            else { t->name = s + start; t->length = i - start; }
            if (kind == TERM_ID)
                ++ids;
            else
                ++classes;
        }
        part->count = out->term_count - part->first;
        if (!have_type && !part->count)
            return 0;
        int spaced = 0;
        selector_trivia(s, len, &i, &spaced);
        if (i == len)
            break;
        if (s[i] == '>' || s[i] == '+' || s[i] == '~') {
            relation = combinator(s[i]);
            if (relation == REL_ADJACENT || relation == REL_SUBSEQUENT) out->uses_siblings = true;
            ++i;
            selector_trivia(s, len, &i, NULL);
            if (i == len)
                return 0;
        } else if (spaced)
            relation = REL_DESCENDANT;
        else
            return 0;
    }
    if (!out->part_count)
        return 0;
    *remaining -= out->term_count ? out->term_count : 1;
    if (*remaining < 0) return -1;
    out->specificity = ids * 4225 + classes * 65 + types + nested;
    return 1;
}
/* CSS viewport width is compared without rounding, so 600 CSS px at 125%
 * matches a 750 logical pixel viewport exactly. */
static void media_space(const char **p) {
    while (ws(**p))
        ++*p;
}
typedef enum { MEDIA_LT = -2, MEDIA_LE = -1, MEDIA_EQ = 0, MEDIA_GE = 1, MEDIA_GT = 2 } media_op;

/* Font-relative lengths outside an element use the initial font size, not
 * the document's computed root. Keep six decimal places, as absolute media
 * lengths do, and compare the resulting rational value without rounding. */
static int media_font_length(const char **cursor, int64_t *num, int64_t *den) {
    const char *p = *cursor;
    int64_t whole = 0, fraction = 0;
    int places = 0;
    bool digits = false;
    while (isdigit((unsigned char)*p)) {
        int digit = *p++ - '0';
        if (whole > (INT_MAX - digit) / 10) return 0;
        whole = whole * 10 + digit;
        digits = true;
    }
    if (*p == '.') {
        ++p;
        if (!isdigit((unsigned char)*p)) return 0;
        while (isdigit((unsigned char)*p)) {
            int digit = *p++ - '0';
            if (places < 6) { fraction = fraction * 10 + digit; ++places; }
            else if (digit) return 0;
            digits = true;
        }
    }
    if (!digits) return 0;
    if (tolower((unsigned char)p[0]) == 'r' && tolower((unsigned char)p[1]) == 'e' &&
        tolower((unsigned char)p[2]) == 'm') p += 3;
    else if (tolower((unsigned char)p[0]) == 'e' && tolower((unsigned char)p[1]) == 'm') p += 2;
    else return 0;
    while (places < 6) { fraction *= 10; ++places; }
    int64_t raw = whole * 1000000 + fraction;
    if (raw > (int64_t)INT_MAX * 1000000 / INITIAL_FONT_SIZE) return 0;
    *num = raw * INITIAL_FONT_SIZE;
    *den = 1000000;
    *cursor = p;
    return 1;
}

/* Width accepts supported lengths and unitless zero. Negative thresholds
 * remain valid comparisons even though viewport width itself is nonnegative. */
static int media_length(const char **cursor, int64_t *num, int64_t *den) {
    const char *p = *cursor;
    int sign = 1;
    if (*p == '+' || *p == '-') {
        if (*p == '-') sign = -1;
        ++p;
    }
    const char *end = p;
    if (sb_css_absolute(&end, INT_MAX, num, den) || media_font_length(&end, num, den)) {
        *num *= sign;
        *cursor = end;
        return 1;
    }
    /* CSS permits unitless zero, including a decimal fraction of zeroes. */
    bool digits = false;
    while (*p == '0') { digits = true; ++p; }
    if (*p == '.') {
        ++p;
        if (*p != '0') return 0;
        while (*p == '0') { digits = true; ++p; }
    }
    if (!digits) return 0;
    *num = 0;
    *den = 1;
    *cursor = p;
    return 1;
}
static int media_operator(const char **cursor, media_op *op) {
    const char *p = *cursor;
    if (*p == '=') { *op = MEDIA_EQ; ++p; }
    else if (*p == '<' || *p == '>') {
        bool less = *p++ == '<';
        bool inclusive = *p == '=';
        if (inclusive) ++p;
        *op = less ? (inclusive ? MEDIA_LE : MEDIA_LT) : (inclusive ? MEDIA_GE : MEDIA_GT);
    } else return 0;
    *cursor = p;
    return 1;
}
static bool media_compare(int comparison, media_op op) {
    return op == MEDIA_LT ? comparison < 0 : op == MEDIA_LE ? comparison <= 0 :
           op == MEDIA_GT ? comparison > 0 : op == MEDIA_GE ? comparison >= 0 : comparison == 0;
}
static int media_width_comparison(int width, int zoom, int64_t num, int64_t den) {
    if (num < 0) return 1;
    int64_t viewport = (int64_t)width * 100;
    int64_t delta = viewport / zoom - num / den;
    if (!delta) delta = (viewport % zoom) * den - (num % den) * zoom;
    return delta < 0 ? -1 : delta > 0 ? 1 : 0;
}
static int media_feature(const char **cursor, int width, int zoom, int *matched) {
    const char *p = *cursor;
    if (*p++ != '(' || zoom <= 0) return 0;
    media_space(&p);
    bool minimum = css_word(&p, "min-width"), maximum = false, feature = false;
    if (!minimum) maximum = css_word(&p, "max-width");
    if (!minimum && !maximum) feature = css_word(&p, "width");
    int64_t num, den;
    media_op op;
    bool result;
    if (minimum || maximum || feature) {
        media_space(&p);
        if (feature && *p == ')') {
            result = width > 0;
        } else {
            if (*p == ':') {
                ++p;
                op = minimum ? MEDIA_GE : maximum ? MEDIA_LE : MEDIA_EQ;
            } else if (minimum || maximum || !media_operator(&p, &op)) return 0;
            media_space(&p);
            if (!media_length(&p, &num, &den)) return 0;
            result = media_compare(media_width_comparison(width, zoom, num, den), op);
            media_space(&p);
        }
    } else {
        if (!media_length(&p, &num, &den)) return 0;
        media_space(&p);
        if (!media_operator(&p, &op)) return 0;
        media_space(&p);
        if (!css_word(&p, "width")) return 0;
        result = media_compare(-media_width_comparison(width, zoom, num, den), op);
        media_space(&p);
        if (*p != ')') {
            media_op second;
            if (!media_operator(&p, &second) || op == MEDIA_EQ || second == MEDIA_EQ ||
                (op < 0) != (second < 0)) return 0;
            media_space(&p);
            if (!media_length(&p, &num, &den)) return 0;
            result &= media_compare(media_width_comparison(width, zoom, num, den), second);
            media_space(&p);
        }
    }
    if (*p++ != ')') return 0;
    *matched = width > 0 && result;
    *cursor = p;
    return 1;
}
/* Unknown features remain unknown under negation; true OR unknown and
 * false AND unknown are the only combinations that resolve them. */
typedef enum { MEDIA_UNKNOWN = -1, MEDIA_FALSE = 0, MEDIA_TRUE = 1 } media_truth;
enum { MEDIA_CONDITION_DEPTH = 16 };
static media_truth media_not(media_truth value) {
    return value == MEDIA_UNKNOWN ? MEDIA_UNKNOWN : value == MEDIA_TRUE ? MEDIA_FALSE : MEDIA_TRUE;
}
static media_truth media_and(media_truth a, media_truth b) {
    return a == MEDIA_FALSE || b == MEDIA_FALSE ? MEDIA_FALSE :
           a == MEDIA_UNKNOWN || b == MEDIA_UNKNOWN ? MEDIA_UNKNOWN : MEDIA_TRUE;
}
static media_truth media_or(media_truth a, media_truth b) {
    return a == MEDIA_TRUE || b == MEDIA_TRUE ? MEDIA_TRUE :
           a == MEDIA_UNKNOWN || b == MEDIA_UNKNOWN ? MEDIA_UNKNOWN : MEDIA_FALSE;
}
static bool media_function_start(const char *p) {
    if (!*p || !ident_start(p, p[1] ? 2 : 1)) return false;
    while (ident(*p)) ++p;
    return *p == '(';
}
/* A general-enclosed block must be balanced; unmatched closing brackets do
 * not become unknown values that could be rescued by a true OR operand. */
static int media_general_end(const char **cursor) {
    const char *p = *cursor;
    char closes[MEDIA_CONDITION_DEPTH + 1];
    size_t depth = 0;
    if (*p++ != '(') return 0;
    closes[depth++] = ')';
    char quote = 0;
    while (*p) {
        char c = *p++;
        if (c == '\\') {
            if (!*p) return 0;
            ++p;
            continue;
        }
        if (quote) {
            if (c == quote) quote = 0;
            else if (c == '\n' || c == '\r' || c == '\f') return 0;
            continue;
        }
        if (c == '\'' || c == '"') { quote = c; continue; }
        if (c == '(' || c == '[' || c == '{') {
            if (depth == sizeof closes) return -1;
            closes[depth++] = c == '(' ? ')' : c == '[' ? ']' : '}';
        } else if (c == ')' || c == ']' || c == '}') {
            if (!depth || closes[depth - 1] != c) return 0;
            if (!--depth) { *cursor = p; return 1; }
        }
    }
    return 0;
}
static int media_condition(const char **cursor, int width, int zoom, int depth,
                           bool allow_or, media_truth *out);
static int media_operand(const char **cursor, int width, int zoom, int depth, media_truth *out) {
    if (depth > MEDIA_CONDITION_DEPTH) return -1;
    const char *p = *cursor, *next = p;
    int matched;
    if (*p == '(' && media_feature(&next, width, zoom, &matched)) {
        *out = matched ? MEDIA_TRUE : MEDIA_FALSE;
        *cursor = next;
        return 1;
    }
    if (*p == '(') {
        next = p + 1;
        media_truth nested;
        int status = media_condition(&next, width, zoom, depth + 1, true, &nested);
        if (status < 0) return status;
        media_space(&next);
        if (status && *next == ')') {
            *out = nested;
            *cursor = next + 1;
            return 1;
        }
    } else if (media_function_start(p)) {
        while (ident(*p)) ++p;
    } else return 0;
    /* A balanced general-enclosed expression is syntactically valid but
     * unknown to this engine. */
    int status = media_general_end(&p);
    if (status <= 0) return status;
    *out = MEDIA_UNKNOWN;
    *cursor = p;
    return 1;
}
static int media_condition(const char **cursor, int width, int zoom, int depth,
                           bool allow_or, media_truth *out) {
    if (depth > MEDIA_CONDITION_DEPTH) return -1;
    const char *p = *cursor;
    media_space(&p);
    const char *probe = p;
    if (css_word(&probe, "not") && *probe != '(') {
        media_space(&probe);
        media_truth value;
        int status = media_operand(&probe, width, zoom, depth, &value);
        if (status <= 0) return status;
        media_space(&probe);
        *out = media_not(value);
        *cursor = probe;
        return 1;
    }
    media_truth value;
    int status = media_operand(&p, width, zoom, depth, &value);
    if (status <= 0) return status;
    int previous = 0;
    for (;;) {
        media_space(&p);
        probe = p;
        int operation = css_word(&probe, "and") ? 1 : css_word(&probe, "or") ? 2 : 0;
        if (!operation) break;
        if ((operation == 2 && !allow_or) || (previous && previous != operation) || *probe == '(')
            return 0;
        media_space(&probe);
        media_truth right;
        status = media_operand(&probe, width, zoom, depth, &right);
        if (status <= 0) return status;
        value = operation == 1 ? media_and(value, right) : media_or(value, right);
        previous = operation;
        p = probe;
    }
    *out = value;
    *cursor = p;
    return 1;
}
static bool media_type_is(const char *start, const char *end, const char *name) {
    const char *p = start;
    return css_word(&p, name) && p == end;
}
static bool media_type_word(const char **cursor, bool *matched) {
    const char *p = *cursor, *end = p;
    if (!*p || !ident_start(p, p[1] ? 2 : 1)) return false;
    while (ident(*end)) ++end;
    if (media_type_is(p, end, "not") || media_type_is(p, end, "only") ||
        media_type_is(p, end, "and") || media_type_is(p, end, "or") ||
        media_type_is(p, end, "layer")) return false;
    *matched = media_type_is(p, end, "screen") || media_type_is(p, end, "all");
    *cursor = end;
    return true;
}
static int media_alternative(char *text, int width, int zoom) {
    const char *p = text, *probe;
    media_space(&p);
    bool negate_type = false, modifier = false;
    probe = p;
    if (css_word(&probe, "only") && *probe != '(') {
        modifier = true;
        p = probe;
        media_space(&p);
    } else {
        probe = p;
        if (css_word(&probe, "not") && *probe != '(') {
            const char *after = probe;
            media_space(&after);
            if (*after != '(' && !media_function_start(after)) {
                negate_type = modifier = true;
                p = after;
            }
        }
    }
    media_truth value;
    probe = p;
    bool starts_not = css_word(&probe, "not");
    if (!modifier && (*p == '(' || media_function_start(p) || starts_not)) {
        if (media_condition(&p, width, zoom, 0, true, &value) <= 0) return 0;
    } else {
        bool type_matches;
        if (!media_type_word(&p, &type_matches)) return 0;
        value = type_matches ? MEDIA_TRUE : MEDIA_FALSE;
        media_space(&p);
        if (*p) {
            if (!css_word(&p, "and") || *p == '(') return 0;
            media_space(&p);
            media_truth condition;
            if (media_condition(&p, width, zoom, 0, false, &condition) <= 0) return 0;
            value = media_and(value, condition);
        }
        if (negate_type) value = media_not(value);
    }
    media_space(&p);
    return !*p && width > 0 && value == MEDIA_TRUE;
}
static int media_matches(char *text, int width, int zoom) {
    int any = 0;
    char *start = text;
    for (;;) {
        char *end = delimiter(start, ",");
        char saved = *end;
        *end = 0;
        if (media_alternative(start, width, zoom))
            any = 1;
        if (!saved)
            return any;
        *end = saved;
        start = end + 1;
    }
}

/* Probe one declaration through the same parser used by ordinary rules.
 * The temporary arena keeps feature-query declarations out of the cascade. */
static int supports_declaration(sb_arena *arena, const char *begin, const char *end, bool *out) {
    sb_view *view = arena->view;
    sb_style_budget *budget = view->style_budget;
    size_t length = (size_t)(end - begin);
    if (budget)
        for (size_t i = 0; i < length; i += 64)
            if (style_charge(view, budget)) return -1;
    sb_arena scratch = {.view = view};
    char *text = sb_copy(&scratch, begin, length);
    if (!text) return -1;
    char *semicolon = delimiter_mode(text, ";", 1);
    char *colon = delimiter_mode(text, ":", 1);
    if (*semicolon || !*colon) {
        *out = false;
        sb_release(&scratch);
        return 1;
    }
    int failed = 0;
    decl *parsed = declarations(&scratch, text, &failed);
    if (failed) {
        sb_release(&scratch);
        return -1;
    }
    *out = parsed != NULL;
    /* The current overflow parser accepts auto/scroll for viewport clipping,
     * but the engine has no nested scrolling behavior. Do not advertise
     * those values as a usable feature until that behavior exists. */
    if (parsed && parsed->prop == OVERFLOW && !parsed->has_pending) {
        char *value_text = trim(colon + 1);
        if (eq_ascii(value_text, "auto") || eq_ascii(value_text, "scroll")) *out = false;
    }
    sb_release(&scratch);
    return 1;
}
static int supports_condition(sb_arena *arena, const char **cursor, int depth, bool *out);
static int supports_operand(sb_arena *arena, const char **cursor, int depth, bool *out) {
    if (depth > MEDIA_CONDITION_DEPTH) return sb_fail(arena->view, "CSS supports condition depth limit exceeded");
    if (arena->view->style_budget && style_charge(arena->view, arena->view->style_budget)) return -1;
    const char *p = *cursor, *next;
    if (*p == '(') {
        next = p + 1;
        bool nested;
        int status = supports_condition(arena, &next, depth + 1, &nested);
        if (status < 0) return status;
        media_space(&next);
        if (status && *next == ')') {
            *out = nested;
            *cursor = next + 1;
            return 1;
        }
        next = p;
        status = media_general_end(&next);
        if (status < 0) return sb_fail(arena->view, "CSS supports condition depth limit exceeded");
        if (!status) return 0;
        status = supports_declaration(arena, p + 1, next - 1, out);
        if (status < 0) return status;
        *cursor = next;
        return 1;
    }
    if (!media_function_start(p)) return 0;
    const char *name = p;
    while (ident(*p)) ++p;
    const char *probe = name;
    bool selector_function = css_word(&probe, "selector") && probe == p;
    next = p;
    int status = media_general_end(&next);
    if (status < 0) return sb_fail(arena->view, "CSS supports condition depth limit exceeded");
    if (!status) return 0;
    if (arena->view->style_budget)
        for (size_t i = 0, length = (size_t)(next - p); i < length; i += 64)
            if (style_charge(arena->view, arena->view->style_budget)) return -1;
    *out = false;
    if (selector_function) {
        /* Conditional Rules requires every branch to be understood, even
         * inside otherwise forgiving :is() and :where() lists. Parsing one
         * selector directly also rejects a top-level comma-separated list. */
        sb_arena scratch = {.view = arena->view};
        size_t length = (size_t)(next - p - 2);
        char *text = sb_copy(&scratch, p + 1, length);
        if (!text) return -1;
        selector parsed_selector;
        int remaining = SELECTOR_TERMS;
        int parsed = parse_selector(&scratch, text, length, &parsed_selector,
                                    0, &remaining, false, false, true);
        sb_release(&scratch);
        if (parsed == -2) return -1;
        if (parsed < 0) return sb_fail(arena->view, "CSS selector complexity exceeded");
        *out = parsed != 0;
    }
    *cursor = next;
    return 1;
}
static int supports_condition(sb_arena *arena, const char **cursor, int depth, bool *out) {
    if (depth > MEDIA_CONDITION_DEPTH) return sb_fail(arena->view, "CSS supports condition depth limit exceeded");
    const char *p = *cursor;
    media_space(&p);
    const char *probe = p;
    if (css_word(&probe, "not") && *probe != '(') {
        media_space(&probe);
        bool value;
        int status = supports_operand(arena, &probe, depth, &value);
        if (status <= 0) return status;
        media_space(&probe);
        *out = !value;
        *cursor = probe;
        return 1;
    }
    bool value;
    int status = supports_operand(arena, &p, depth, &value);
    if (status <= 0) return status;
    int previous = 0;
    for (;;) {
        media_space(&p);
        probe = p;
        int operation = css_word(&probe, "and") ? 1 : css_word(&probe, "or") ? 2 : 0;
        if (!operation) break;
        if ((previous && previous != operation) || *probe == '(') return 0;
        media_space(&probe);
        bool right;
        status = supports_operand(arena, &probe, depth, &right);
        if (status <= 0) return status;
        value = operation == 1 ? value && right : value || right;
        previous = operation;
        p = probe;
    }
    *out = value;
    *cursor = p;
    return 1;
}
static int supports_matches(sb_arena *arena, const char *text, bool *matched) {
    bool value = false;
    int status = supports_condition(arena, &text, 0, &value);
    if (status < 0) return -1;
    media_space(&text);
    *matched = status && !*text && value;
    return 0;
}
/* Braces cannot appear unquoted in a selector prelude. Do not let an
 * unmatched bracket or parenthesis swallow later stylesheet rules. */
static char *prelude_end(char *s) {
    char quote = 0;
    for (; *s; ++s) {
        if (quote) {
            if (*s == '\\' && s[1]) ++s;
            else if (*s == quote) quote = 0;
        } else if (*s == '/' && s[1] == '*') {
            s += 2;
            while (*s && !(s[0] == '*' && s[1] == '/')) ++s;
            if (!*s) return s;
            ++s;
        } else if (*s == '\\' && s[1] && s[1] != '\n' && s[1] != '\r' && s[1] != '\f') ++s;
        else if (*s == '\'' || *s == '"') quote = *s;
        else if (*s == '{' || *s == ';' || *s == '}') return s;
    }
    return s;
}
/* Unlike selectors, conditional rules can contain nested simple blocks in
 * general-enclosed terms. Keep those braces inside the condition prelude. */
enum { AT_UNKNOWN, AT_MEDIA, AT_SUPPORTS, AT_LAYER };
/* Identify a complete at-keyword using the selector identifier decoder. Scan
 * only the token, not the remainder of the sheet, so many rules stay linear. */
static int at_keyword(sb_arena *arena, const char *s, const char **rest) {
    for (;;) {
        while (ws(*s)) ++s;
        if (s[0] != '/' || s[1] != '*') break;
        s += 2;
        while (*s && !(s[0] == '*' && s[1] == '/')) ++s;
        if (!*s) return AT_UNKNOWN;
        s += 2;
    }
    if (*s++ != '@') return AT_UNKNOWN;
    const char *start = s;
    size_t next_charge = 0;
    while (*s) {
        size_t offset = (size_t)(s - start);
        if (arena->view->style_budget && offset >= next_charge) {
            if (style_charge(arena->view, arena->view->style_budget)) return -1;
            next_charge = offset + 64;
        }
        if (ident(*s) || (unsigned char)*s >= 0x80) { ++s; continue; }
        if (*s != '\\') break;
        ++s;
        if (!*s) break;
        if (*s == '\n' || *s == '\r' || *s == '\f') return AT_UNKNOWN;
        if (hex(*s) < 0) { ++s; continue; }
        int digits = 0;
        while (digits < 6 && hex(*s) >= 0) { ++s; ++digits; }
        if (ws(*s)) {
            if (*s++ == '\r' && *s == '\n') ++s;
        }
    }
    size_t length = (size_t)(s - start), cursor = 0, decoded_length;
    const char *decoded;
    int parsed = selector_name(arena, start, length, &cursor, &decoded, &decoded_length);
    if (parsed == -2) return -1;
    if (parsed <= 0 || cursor != length) return AT_UNKNOWN;
    static const struct { const char *name; int kind; } keywords[] = {
        {"media", AT_MEDIA}, {"supports", AT_SUPPORTS}, {"layer", AT_LAYER}
    };
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; ++i) {
        size_t n = strlen(keywords[i].name), j = 0;
        if (n != decoded_length) continue;
        while (j < n && ascii_lower((unsigned char)decoded[j]) == keywords[i].name[j]) ++j;
        if (j == n) { *rest = s; return keywords[i].kind; }
    }
    return AT_UNKNOWN;
}
static char *conditional_prelude_end(char *s) {
    int parens = 0, brackets = 0, braces = 0;
    char quote = 0;
    for (; *s; ++s) {
        if (quote) {
            if (*s == '\\' && s[1]) ++s;
            else if (*s == quote) quote = 0;
        } else if (*s == '/' && s[1] == '*') {
            s += 2;
            while (*s && !(s[0] == '*' && s[1] == '/')) ++s;
            if (!*s) return s;
            ++s;
        } else if (*s == '\\' && s[1]) ++s;
        else if (*s == '\'' || *s == '"') quote = *s;
        else if (*s == '(') ++parens;
        else if (*s == ')' && parens) --parens;
        else if (*s == '[') ++brackets;
        else if (*s == ']' && brackets) --brackets;
        else if (*s == '{') {
            if (!parens && !brackets && !braces) return s;
            ++braces;
        } else if (*s == '}') {
            if (!braces) return s;
            --braces;
        } else if (*s == ';' && !parens && !brackets && !braces) return s;
    }
    return s;
}
/* Ordinary selector lists are unforgiving in both stylesheets and DOM calls. */
static int parse_group(sb_arena *a, char *prelude, selector selectors[SELECTOR_LIST], bool query_eof) {
    int selector_count = 0, valid = 1;
    char *start = prelude;
    for (;;) {
        char *end = delimiter_mode(start, ",", 1);
        if (selector_count == SELECTOR_LIST)
            return sb_fail(a->view, "CSS selector limit exceeded");
        int remaining = SELECTOR_TERMS;
        int parsed = parse_selector(a, start, (size_t)(end - start), &selectors[selector_count],
                                    0, &remaining, false, query_eof, false);
        if (parsed == -2) return -1;
        if (parsed < 0)
            return sb_fail(a->view, "CSS selector complexity exceeded");
        if (!parsed)
            valid = 0;
        ++selector_count;
        if (!*end)
            break;
        start = end + 1;
    }
    return valid ? selector_count : 0;
}

enum { LAYER_LIMIT = 64, LAYER_DEPTH = 16, LAYER_INLINE = -1 };
typedef struct { const char *name; size_t length; int parent, depth; } layer_name;
typedef struct { layer_name names[LAYER_LIMIT]; int count; } layer_registry;
typedef struct { layer_name parts[LAYER_LIMIT]; int ends[LAYER_LIMIT], count, part_count; } layer_paths;

/* Validate all names before registering any, so malformed statements do not
 * change order. Comments disappear between tokens; whitespace around a dot
 * is invalid in a layer name. */
static int layer_names(sb_arena *arena, char *text, bool list, layer_paths *paths) {
    size_t length = strlen(text), cursor = 0;
    if (arena->view->style_budget)
        for (size_t i = 0; i < length; i += 64)
            if (style_charge(arena->view, arena->view->style_budget)) return -1;
    memset(paths, 0, sizeof *paths);
    for (;;) {
        selector_trivia(text, length, &cursor, NULL);
        int depth = 0;
        for (;;) {
            if (paths->part_count == LAYER_LIMIT) return sb_fail(arena->view, "CSS layer limit exceeded");
            if (++depth > LAYER_DEPTH) return sb_fail(arena->view, "CSS layer depth limit exceeded");
            layer_name *name = &paths->parts[paths->part_count++];
            int parsed = selector_name(arena, text, length, &cursor, &name->name, &name->length);
            if (parsed == -2) return -1;
            if (parsed <= 0) return 0;
            static const char *const reserved[] = {"initial", "inherit", "unset", "revert", "revert-layer"};
            for (size_t i = 0; i < sizeof reserved / sizeof reserved[0]; ++i) {
                size_t n = strlen(reserved[i]), j = 0;
                if (n != name->length) continue;
                while (j < n && ascii_lower((unsigned char)name->name[j]) == reserved[i][j]) ++j;
                if (j == n) return 0;
            }
            cursor = selector_comments_end(text, length, cursor);
            if (cursor == length || text[cursor] != '.') break;
            cursor = selector_comments_end(text, length, cursor + 1);
        }
        paths->ends[paths->count++] = paths->part_count;
        selector_trivia(text, length, &cursor, NULL);
        if (cursor == length) return 1;
        if (!list || text[cursor++] != ',') return 0;
    }
}

static int layer_register(sb_arena *arena, layer_registry *layers, int parent, layer_name name) {
    int depth = parent ? layers->names[parent - 1].depth + 1 : 1;
    if (depth > LAYER_DEPTH) return sb_fail(arena->view, "CSS layer depth limit exceeded");
    for (int i = 0; i < layers->count; ++i) {
        if (arena->view->style_budget && style_charge(arena->view, arena->view->style_budget)) return -1;
        if (layers->names[i].parent == parent && layers->names[i].length == name.length) {
            if (arena->view->style_budget)
                for (size_t j = 0; j < name.length; j += 64)
                    if (style_charge(arena->view, arena->view->style_budget)) return -1;
            if (!memcmp(layers->names[i].name, name.name, name.length)) return i + 1;
        }
    }
    if (layers->count == LAYER_LIMIT) return sb_fail(arena->view, "CSS layer limit exceeded");
    name.parent = parent;
    name.depth = depth;
    layers->names[layers->count++] = name;
    return layers->count;
}

/* Anonymous declarations always create a fresh layer, even when their
 * parent or their named children are shared with another declaration. */
static int layer_anonymous(sb_arena *arena, layer_registry *layers, int parent) {
    int depth = parent ? layers->names[parent - 1].depth + 1 : 1;
    if (depth > LAYER_DEPTH) return sb_fail(arena->view, "CSS layer depth limit exceeded");
    if (arena->view->style_budget && style_charge(arena->view, arena->view->style_budget)) return -1;
    if (layers->count == LAYER_LIMIT) return sb_fail(arena->view, "CSS layer limit exceeded");
    layers->names[layers->count++] = (layer_name){.parent = parent, .depth = depth};
    return layers->count;
}

static int layer_path_register(sb_arena *arena, layer_registry *layers, int parent,
                               const layer_paths *paths, int first, int end) {
    for (int i = first; i < end; ++i) {
        parent = layer_register(arena, layers, parent, paths->parts[i]);
        if (parent < 0) return -1;
    }
    return parent;
}

/* The path's first unequal siblings determine order. A layer's own rules
 * belong to its implicit final sublayer; importance reverses this order. */
static int layer_compare(const layer_registry *layers, int left, int right, bool important) {
    if (left == right) return 0;
    if (left == LAYER_INLINE) return 1;
    if (right == LAYER_INLINE) return -1;
    int left_path[LAYER_DEPTH], right_path[LAYER_DEPTH], ln = 0, rn = 0;
    while (left) { left_path[ln++] = left; left = layers->names[left - 1].parent; }
    while (right) { right_path[rn++] = right; right = layers->names[right - 1].parent; }
    while (ln && rn && left_path[ln - 1] == right_path[rn - 1]) { --ln; --rn; }
    int a = ln ? left_path[ln - 1] : INT_MAX;
    int b = rn ? right_path[rn - 1] : INT_MAX;
    return (a > b) != important ? 1 : -1;
}

static int parse_sheet(sb_document *doc, sb_arena *a, char *s, rule ***tail, size_t *count,
                       layer_registry *layers, int width, int zoom) {
    enum { MEDIA_DEPTH = 16 };
    struct {
        char *next;
        int active, layer;
    } stack[MEDIA_DEPTH];
    int depth = 0, active = 1, layer = 0;
    if (!s) return -1;
    for (;;) {
        const char *at_rest = NULL;
        int at = at_keyword(a, s, &at_rest);
        if (at < 0) return -1;
        char *open = at == AT_MEDIA || at == AT_SUPPORTS ? conditional_prelude_end(s) : prelude_end(s);
        char *close;
        int failed = 0;
        rule *r;
        if (!*open) {
            if (!depth)
                break;
            --depth;
            s = stack[depth].next;
            active = stack[depth].active;
            layer = stack[depth].layer;
            continue;
        }
        if (*open != '{') {
            if (*open == ';' && active) {
                *open = 0;
                if (at == AT_LAYER) {
                    layer_paths paths;
                    int parsed = layer_names(a, (char *)at_rest, true, &paths);
                    if (parsed < 0) return -1;
                    if (parsed) for (int i = 0, first = 0; i < paths.count; ++i) {
                        int end = paths.ends[i];
                        if (layer_path_register(a, layers, layer, &paths, first, end) < 0) return -1;
                        first = end;
                    }
                }
            }
            s = open + 1;
            continue;
        }
        if (*count >= doc->arena.view->limits.rules)
            return sb_fail(doc->arena.view, "CSS rule limit exceeded");
        ++*count;
        *open = 0;
        close = delimiter(open + 1, "}");
        if (!*close)
            break;
        char *prelude = s;
        size_t offset = 0;
        selector_trivia(prelude, strlen(prelude), &offset, NULL);
        prelude += offset;
        if (*prelude == '@') {
            if (at != AT_LAYER) comments(prelude);
            const char *rest = at_rest;
            bool media = at == AT_MEDIA, supports = at == AT_SUPPORTS, layer_rule = at == AT_LAYER;
            bool condition = false;
            int next_layer = layer;
            if (layer_rule) {
                size_t offset = 0, rest_length = strlen(rest);
                selector_trivia(rest, rest_length, &offset, NULL);
                if (offset == rest_length) {
                    if (active) next_layer = layer_anonymous(a, layers, layer);
                } else {
                    layer_paths paths;
                    int parsed = layer_names(a, (char *)rest, false, &paths);
                    if (parsed < 0) return -1;
                    if (!parsed) { s = close + 1; continue; }
                    if (active) next_layer = layer_path_register(a, layers, layer, &paths, 0, paths.ends[0]);
                }
                if (next_layer < 0) return -1;
                condition = true;
            }
            if (media || supports || layer_rule) {
                if (media) {
                    doc->has_media = 1;
                    condition = media_matches((char *)rest, width, zoom);
                } else if (supports && active && supports_matches(a, rest, &condition)) return -1;
                if (depth == MEDIA_DEPTH)
                    return sb_fail(doc->arena.view, media ? "CSS media depth limit exceeded" :
                                   supports ? "CSS supports depth limit exceeded" :
                                   "CSS layer depth limit exceeded");
                *close = 0;
                stack[depth].next = close + 1;
                stack[depth].active = active;
                stack[depth].layer = layer;
                ++depth;
                layer = next_layer;
                active = active && condition;
                s = open + 1;
            } else
                s = close + 1;
            continue;
        }
        /* Nested rules inside ordinary declarations are outside this subset. */
        char *nested = delimiter(open + 1, "{}");
        if (nested != close || !active) {
            s = close + 1;
            continue;
        }
        *close = 0;
        selector selectors[SELECTOR_LIST];
        int selector_count = parse_group(a, prelude, selectors, false);
        if (selector_count < 0) return -1;
        if (selector_count) {
            for (int j = 0; j < selector_count; ++j) {
                unsigned dependencies = selector_dependencies(&selectors[j]);
                if (dependencies & DEP_CHECKED) doc->has_checked = 1;
                if (dependencies & DEP_VALIDITY) doc->has_validity = 1;
                if (dependencies & DEP_PLACEHOLDER) doc->has_placeholder = 1;
            }
            comments(open + 1);
            decl *ds = declarations(a, open + 1, &failed);
            if (failed)
                return -1;
            for (int j = 0; j < selector_count; ++j) {
                r = sb_alloc(a, sizeof(*r));
                if (!r)
                    return -1;
                r->selector = selectors[j];
                r->decls = ds;
                r->layer = layer;
                r->sibling_matches = NULL;
                r->next = NULL;
                **tail = r;
                *tail = &r->next;
            }
        }
        s = close + 1;
    }
    return 0;
}
/* A NULL budget is the existing, unlimited styling path. */
static int style_charge(sb_view *view, sb_style_budget *budget) {
    if (!budget->remaining)
        return sb_fail(view, "CSS work limit exceeded");
    --budget->remaining;
    if (!budget->until_poll)
        budget->until_poll = SB_STYLE_POLL;
    if (--budget->until_poll == 0) {
        budget->until_poll = SB_STYLE_POLL;
        if (budget->cancelled && budget->cancelled(budget->context))
            return sb_fail(view, "CSS matching cancelled");
    }
    return 0;
}

/* Count each started 64-byte comparison before reading that chunk. */
static int term_equal(sb_view *view, sb_style_budget *budget, const char *actual,
                      const term *expected, bool fold_case) {
    if (!budget && !fold_case)
        return !strncmp(actual, expected->name, expected->length) &&
               actual[expected->length] == '\0';
    size_t i = 0;
    while (i < expected->length) {
        if (budget && (i % 64) == 0 && style_charge(view, budget))
            return -1;
        unsigned char a = (unsigned char)actual[i];
        unsigned char b = (unsigned char)expected->name[i];
        if (!a || (fold_case ? ascii_lower(a) != ascii_lower(b) : a != b))
            return 0;
        ++i;
    }
    if (budget && (i % 64) == 0 && style_charge(view, budget))
        return -1;
    return actual[i] == '\0';
}

/* Class-list scanning and candidate comparisons have separate charges. */
static int class_matches(sb_view *view, sb_style_budget *budget, const char *classes,
                         const term *expected) {
    const char *p = classes;
    size_t scanned = 0;
    int found = 0;
    for (;;) {
        if (budget && (scanned % 64) == 0 && style_charge(view, budget))
            return -1;
        if (!*p)
            break;
        if (ws(*p)) {
            ++p;
            ++scanned;
            continue;
        }
        const char *start = p;
        do {
            ++p;
            ++scanned;
            if (budget && (scanned % 64) == 0 && style_charge(view, budget))
                return -1;
        } while (*p && !ws(*p));
        size_t length = (size_t)(p - start);
        if (length == expected->length) {
            if (!budget) {
                if (!strncmp(start, expected->name, length))
                    found = 1;
            } else {
                size_t i = 0;
                while (i < length) {
                    if (style_charge(view, budget))
                        return -1;
                    size_t chunk = length - i < 64 ? length - i : 64;
                    if (memcmp(start + i, expected->name + i, chunk))
                        break;
                    i += chunk;
                }
                if (i == length)
                    found = 1;
            }
        }
        if (!*p)
            break;
        /* This delimiter was already read; consume it without charging twice. */
        ++p;
        ++scanned;
    }
    return found;
}

/* Check every started 64-byte chunk, including candidate scans, so costly
 * substring searches remain cancellable and subject to the work budget. */
static int attr_segment(sb_view *view, sb_style_budget *budget, const char *actual,
                        const char *wanted, size_t length, bool insensitive) {
    for (size_t i = 0; i < length; ++i) {
        if (budget && !(i % 64) && style_charge(view, budget)) return -1;
        unsigned char a = (unsigned char)actual[i], b = (unsigned char)wanted[i];
        if (insensitive) { a = ascii_lower(a); b = ascii_lower(b); }
        if (a != b) return 0;
    }
    return 1;
}
static int attribute_matches(sb_view *view, sb_style_budget *budget, const sb_node *node, const term *t) {
    const attr_selector *attr = t->attribute;
    term name = {.name = attr->name, .length = attr->length};
    const char *actual = NULL;
    bool fold_name = !node->xml_attributes;
    if (node->mutation_classes) {
        int class_name = term_equal(view, budget, "class", &name, fold_name);
        if (class_name < 0) return -1;
        if (class_name && node->classes_removed) return 0;
        if (class_name) actual = node->classes;
    }
    if (!actual) {
        for (const sb_attr *a = node->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            int equal = term_equal(view, budget, a->name, &name, fold_name);
            if (equal < 0) return -1;
            if (equal) { actual = a->value; break; }
        }
    }
    if (!actual) return 0;
    attr_op op = attr->op;
    if (op == ATTR_PRESENT) return 1;
    size_t length = 0, wanted = attr->value_length;
    while (actual[length]) {
        if (budget && !(length % 64) && style_charge(view, budget)) return -1;
        ++length;
    }
    bool fold = attr->case_mode == 1 ||
        (!attr->case_mode && !node->xml_attributes && attr->html_insensitive);
    const char *value = attr->value;
    if ((op == ATTR_PREFIX || op == ATTR_SUFFIX || op == ATTR_SUBSTRING || op == ATTR_WORD) && !wanted)
        return 0;
    if (wanted > length) return 0;
    if (op == ATTR_EQUAL && length != wanted) return 0;
    if (op == ATTR_DASH && length != wanted && actual[wanted] != '-') return 0;
    if (op == ATTR_EQUAL || op == ATTR_DASH || op == ATTR_PREFIX)
        return attr_segment(view, budget, actual, value, wanted, fold);
    if (op == ATTR_SUFFIX)
        return attr_segment(view, budget, actual + length - wanted, value, wanted, fold);
    if (op == ATTR_WORD) {
        for (size_t j = 0; j < wanted; ++j) {
            if (budget && !(j % 64) && style_charge(view, budget)) return -1;
            if (ws(value[j])) return 0;
        }
        size_t i = 0;
        while (i < length) {
            if (budget && style_charge(view, budget)) return -1;
            while (i < length && ws(actual[i])) {
                if (budget && !(i % 64) && style_charge(view, budget)) return -1;
                ++i;
            }
            size_t start = i;
            while (i < length && !ws(actual[i])) {
                if (budget && !((i - start) % 64) && style_charge(view, budget)) return -1;
                ++i;
            }
            if (i - start == wanted) {
                int match = attr_segment(view, budget, actual + start, value, wanted, fold);
                if (match) return match;
            }
        }
        return 0;
    }
    const size_t *failure = attr->failure[fold ? 1 : 0];
    size_t matched = 0;
    for (size_t i = 0; i < length; ++i) {
        if (budget && style_charge(view, budget)) return -1;
        unsigned char c = (unsigned char)actual[i];
        if (fold) c = ascii_lower(c);
        while (matched) {
            if (budget && style_charge(view, budget)) return -1;
            unsigned char d = (unsigned char)value[matched];
            if (fold) d = ascii_lower(d);
            if (c == d) break;
            matched = failure[matched - 1];
        }
        unsigned char d = (unsigned char)value[matched];
        if (fold) d = ascii_lower(d);
        if (c == d && ++matched == wanted) return 1;
    }
    return 0;
}
/* Staged writes do not change element sibling positions. */
typedef struct {
    const unsigned char *structure;
    const unsigned char *defaults;
    const unsigned char *indeterminate;
    const unsigned char *validity; /* 0 excluded, 1 valid, 2 invalid */
    const sb_css_position *positions;
    const sb_document *doc;
    size_t scope, count;
    const sb_document_change *changes;
} selector_state;

/* The supported identifier language ranges use ASCII alphabetic primary
 * subtags, followed by alphanumeric subtags, each one to eight bytes. */
static int language_well_formed(sb_view *view, sb_style_budget *budget,
                                const char *text, size_t length, bool terminated) {
    size_t part = 0;
    bool primary = true;
    for (size_t i = 0; terminated ? text[i] != 0 : i < length; ++i) {
        if (budget && !(i % 64) && style_charge(view, budget)) return -1;
        unsigned char c = (unsigned char)text[i];
        if (c == '-') {
            if (!part) return 0;
            part = 0;
            primary = false;
        } else {
            bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            if (!alpha && (primary || c < '0' || c > '9')) return 0;
            if (++part > 8) return 0;
        }
    }
    return part != 0;
}

/* Language is inherited independently of CSS properties. HTML's literal
 * xml:lang attribute has no such meaning. Charge each ancestor and scan. */
static int language_matches(sb_view *view, sb_style_budget *budget, const selector_state *state,
                            size_t index, const term *t) {
    int valid = language_well_formed(view, budget, t->name, t->length, false);
    if (valid <= 0) return valid;
    for (;;) {
        if (budget && style_charge(view, budget)) return -1;
        const sb_node *node = &state->doc->nodes[index];
        const char *actual = NULL;
        for (const sb_attr *a = node->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            if (!strcmp(a->name, "lang")) { actual = a->value; break; }
        }
        if (actual) {
            valid = language_well_formed(view, budget, actual, 0, true);
            if (valid <= 0) return valid;
            for (size_t i = 0; i < t->length; ++i) {
                if (budget && !(i % 64) && style_charge(view, budget)) return -1;
                if (!actual[i] || ascii_lower((unsigned char)actual[i]) != ascii_lower((unsigned char)t->name[i]))
                    return 0;
            }
            if (budget && !(t->length % 64) && style_charge(view, budget)) return -1;
            return actual[t->length] == 0 || actual[t->length] == '-';
        }
        if (!index) return 0;
        index = node->parent;
    }
}

/* The host's single-select model owns a bounded list of direct option
 * children. Consult its live selected index rather than the source attribute. */
static int checked_state(sb_view *view, sb_style_budget *budget, const selector_state *state,
                         size_t index) {
    const sb_node *node = &state->doc->nodes[index];
    if (node->checkbox) return node->checked;
    if (strcmp(node->tag, "option") || node->parent >= state->doc->count) return 0;
    const sb_node *select = &state->doc->nodes[node->parent];
    if (!select->tag || strcmp(select->tag, "select") || !select->choice ||
        select->choice->selected >= select->choice->count) return 0;
    size_t ordinal = 0;
    for (size_t child = select->first; child; child = state->doc->nodes[child].next) {
        if (budget && style_charge(view, budget)) return -1;
        const sb_node *candidate = &state->doc->nodes[child];
        if (!candidate->tag || strcmp(candidate->tag, "option")) continue;
        if (ordinal++ == select->choice->selected) return child == index;
    }
    return 0;
}

/* The host edits text inputs, while other HTML input types and textarea have
 * only their parsed initial values. Placeholder matching does not depend on
 * disabled or readonly, and an empty placeholder attribute still counts. */
static int placeholder_state(sb_view *view, sb_style_budget *budget, const selector_state *state,
                             size_t index) {
    const sb_document *doc = state->doc;
    const sb_node *node = &doc->nodes[index];
    bool input = !strcmp(node->tag, "input"), textarea = !strcmp(node->tag, "textarea");
    if (!input && !textarea) return 0;
    if (input && node->type) {
        static const char *const unsupported[] = {"hidden", "date", "month", "week", "time", "datetime-local",
            "range", "color", "file", "checkbox", "radio", "submit", "image", "reset", "button"};
        for (size_t i = 0; i < sizeof unsupported / sizeof unsupported[0]; ++i)
            if (eq_ascii(node->type, unsupported[i])) return 0;
    }
    bool placeholder = false;
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (budget && style_charge(view, budget)) return -1;
        if (!strcmp(a->name, "placeholder")) { placeholder = true; break; }
    }
    if (!placeholder) return 0;
    if (node->field) return !node->field->data[0];
    if (input) return !node->value || !node->value[0];
    for (size_t child = node->first; child; child = doc->nodes[child].next) {
        if (budget && style_charge(view, budget)) return -1;
        const sb_node *text = &doc->nodes[child];
        if (!text->tag && text->text && *text->text) return 0;
    }
    return 1;
}

/* Source attributes remain stable when a checkbox or single-select changes. */
static int default_state(sb_view *view, sb_style_budget *budget, const selector_state *state,
                         size_t index) {
    const sb_node *node = &state->doc->nodes[index];
    if (state->defaults && (state->defaults[index] & 1)) return 1;
    if (!strcmp(node->tag, "option")) return node->selected;
    if (strcmp(node->tag, "input") || !node->type ||
        (!eq_ascii(node->type, "checkbox") && !eq_ascii(node->type, "radio"))) return 0;
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (budget && style_charge(view, budget)) return -1;
        if (!strcmp(a->name, "checked")) return 1;
    }
    return 0;
}

static bool default_submit(const sb_node *node) {
    if (!node->tag) return false;
    const char *type = node->type;
    if (!strcmp(node->tag, "button"))
        return !type || (!eq_ascii(type, "button") && !eq_ascii(type, "reset"));
    return !strcmp(node->tag, "input") && type &&
           (eq_ascii(type, "submit") || eq_ascii(type, "image"));
}

typedef struct { const char *id; size_t node; } default_id;

static int default_id_compare(sb_view *view, sb_style_budget *budget,
                              const char *a, const char *b, int *out) {
    size_t i = 0;
    for (;;) {
        if (budget && !(i % 64) && style_charge(view, budget)) return -1;
        unsigned char x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x != y || !x) { *out = (int)x - (int)y; return 0; }
        ++i;
    }
}

/* Stable order keeps the first element for duplicate IDs. Construct this
 * index only when a submit button has an explicit form owner. */
static int default_ids(sb_document *doc, sb_arena *scratch, sb_view *view, sb_style_budget *budget,
                       default_id **out, size_t *out_count) {
    if (doc->count > SIZE_MAX / sizeof(default_id)) return sb_fail(view, "default selector limit exceeded");
    default_id *ids = sb_alloc(scratch, doc->count * sizeof(*ids));
    default_id *work = sb_alloc(scratch, doc->count * sizeof(*work));
    if (!ids || !work) return -1;
    size_t count = 0, node = 0;
    do {
        if (budget && style_charge(view, budget)) return -1;
        const sb_node *n = &doc->nodes[node];
        if (n->tag && n->id && *n->id) ids[count++] = (default_id){n->id, node};
        node = sb_next_node(doc, 0, node);
    } while (node);
    for (size_t width = 1; width < count;) {
        for (size_t lo = 0; lo < count;) {
            size_t mid = lo + (width < count - lo ? width : count - lo);
            size_t hi = mid + (width < count - mid ? width : count - mid);
            size_t left = lo, right = mid, target = lo;
            while (left < mid || right < hi) {
                int cmp = 0;
                if (left < mid && right < hi &&
                    default_id_compare(view, budget, ids[left].id, ids[right].id, &cmp)) return -1;
                if (right == hi || (left < mid && cmp <= 0)) work[target++] = ids[left++];
                else work[target++] = ids[right++];
            }
            lo = hi;
        }
        memcpy(ids, work, count * sizeof(*ids));
        if (width > count / 2) break;
        width *= 2;
    }
    *out = ids;
    *out_count = count;
    return 0;
}

static int default_explicit_owner(sb_document *doc, sb_view *view, sb_style_budget *budget,
                                  const default_id *ids, size_t count, const char *id, size_t *form) {
    size_t lo = 0, hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp;
        if (default_id_compare(view, budget, ids[mid].id, id, &cmp)) return -1;
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    if (lo < count) {
        int cmp;
        if (default_id_compare(view, budget, ids[lo].id, id, &cmp)) return -1;
        const sb_node *n = &doc->nodes[ids[lo].node];
        if (!cmp && n->tag && !strcmp(n->tag, "form")) *form = ids[lo].node;
    }
    return 0;
}

static int selector_form_owner(sb_document *doc, const sb_node *n, sb_arena *scratch,
                               sb_view *view, sb_style_budget *budget, default_id **ids,
                               size_t *id_count, size_t *form) {
    const char *explicit_owner = NULL;
    if (n->form_override || (n->tag && !strcmp(n->tag, "textarea"))) {
        for (const sb_attr *a = n->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            if (!strcmp(a->name, "form")) { explicit_owner = a->value; break; }
        }
    }
    *form = explicit_owner ? 0 : n->form;
    if (explicit_owner && *explicit_owner) {
        if (!*ids && default_ids(doc, scratch, view, budget, ids, id_count)) return -1;
        return default_explicit_owner(doc, view, budget, *ids, *id_count, explicit_owner, form);
    }
    if (!explicit_owner && !*form) {
        size_t ancestor = n->parent;
        while (ancestor && ancestor < doc->count) {
            if (budget && style_charge(view, budget)) return -1;
            if (doc->nodes[ancestor].tag && !strcmp(doc->nodes[ancestor].tag, "form")) {
                *form = ancestor;
                break;
            }
            ancestor = doc->nodes[ancestor].parent;
        }
    }
    return 0;
}

typedef struct { const char *name; size_t node, form; bool checked, required; } radio_entry;

static int radio_compare(sb_view *view, sb_style_budget *budget,
                         const radio_entry *a, const radio_entry *b, int *out) {
    if (budget && style_charge(view, budget)) return -1;
    if (a->form != b->form) { *out = a->form < b->form ? -1 : 1; return 0; }
    return default_id_compare(view, budget, a->name, b->name, out);
}

static int indeterminate_state(sb_view *view, sb_style_budget *budget, const selector_state *state,
                               size_t index) {
    const sb_node *node = &state->doc->nodes[index];
    if (!strcmp(node->tag, "progress")) {
        for (const sb_attr *a = node->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            if (!strcmp(a->name, "value")) return 0;
        }
        return 1;
    }
    return state->indeterminate && state->indeterminate[index];
}

static int disabled_attribute(sb_view *view, sb_style_budget *budget, const sb_node *node) {
    if (node->disabled) return 1;
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (budget && style_charge(view, budget)) return -1;
        if (!strcmp(a->name, "disabled")) return 1;
    }
    return 0;
}
/* Fieldsets disable descendants except those in their first legend. Options
 * and optgroups also follow disabled select/optgroup ancestors. The scans
 * are charged, including searches for a fieldset's first legend. */
static int disabled_state(sb_view *view, sb_style_budget *budget, const selector_state *state,
                          size_t index) {
    const sb_node *node = &state->doc->nodes[index];
    const char *tag = node->tag;
    bool option = !strcmp(tag, "option") || !strcmp(tag, "optgroup");
    if (!option && strcmp(tag, "input") && strcmp(tag, "select") && strcmp(tag, "textarea") &&
        strcmp(tag, "button") && strcmp(tag, "fieldset")) return 2; /* Neither state applies. */
    int own = disabled_attribute(view, budget, node);
    if (own) return own;
    size_t branch = index;
    while (branch) {
        if (budget && style_charge(view, budget)) return -1;
        size_t parent = state->doc->nodes[branch].parent;
        const sb_node *ancestor = &state->doc->nodes[parent];
        const char *ancestor_tag = ancestor->tag;
        if (ancestor_tag && option && (!strcmp(ancestor_tag, "select") || !strcmp(ancestor_tag, "optgroup"))) {
            int disabled = disabled_attribute(view, budget, ancestor);
            if (disabled) return disabled;
        }
        if (ancestor_tag && !strcmp(ancestor_tag, "fieldset")) {
            int disabled = disabled_attribute(view, budget, ancestor);
            if (disabled < 0) return -1;
            if (disabled) {
                size_t first_legend = 0;
                for (size_t child = ancestor->first; child; child = state->doc->nodes[child].next) {
                    if (budget && style_charge(view, budget)) return -1;
                    const char *child_tag = state->doc->nodes[child].tag;
                    if (child_tag && !strcmp(child_tag, "legend")) { first_legend = child; break; }
                }
                if (branch != first_legend) return 1;
            }
        }
        branch = parent;
    }
    return 0;
}

/* Return 0 for a barred/non-control element, 1 for valid and 2 for invalid.
 * The radio group result is prepared once for the whole selector evaluation. */
static int validity_control(sb_view *view, sb_style_budget *budget, const selector_state *state,
                            const unsigned char *radio_missing, size_t index) {
    const sb_document *doc = state->doc;
    const sb_node *node = &doc->nodes[index];
    const char *tag = node->tag;
    if (!tag || (strcmp(tag, "input") && strcmp(tag, "button") &&
                 strcmp(tag, "select") && strcmp(tag, "textarea"))) return 0;
    int disabled = disabled_state(view, budget, state, index);
    if (disabled < 0) return -1;
    if (disabled) return 0;
    for (size_t ancestor = node->parent; ancestor; ancestor = doc->nodes[ancestor].parent) {
        if (budget && style_charge(view, budget)) return -1;
        const char *parent_tag = doc->nodes[ancestor].tag;
        if (parent_tag && !strcmp(parent_tag, "datalist")) return 0;
    }
    bool input = !strcmp(tag, "input"), textarea = !strcmp(tag, "textarea");
    const char *type = node->type;
    if (input && type && (eq_ascii(type, "hidden") || eq_ascii(type, "button") ||
                          eq_ascii(type, "reset") || eq_ascii(type, "image"))) return 0;
    if (!strcmp(tag, "button") && type && (eq_ascii(type, "button") || eq_ascii(type, "reset"))) return 0;
    bool required = node->required, readonly = node->readonly;
    if (textarea) {
        for (const sb_attr *a = node->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            if (!strcmp(a->name, "required")) required = true;
            if (!strcmp(a->name, "readonly")) readonly = true;
        }
    }
    if ((input || textarea) && readonly) return 0;
    if (input && type && eq_ascii(type, "radio"))
        return radio_missing && radio_missing[index] ? 2 : 1;
    if (textarea && required) {
        for (size_t child = node->first; child; child = doc->nodes[child].next) {
            if (budget && style_charge(view, budget)) return -1;
            const sb_node *text = &doc->nodes[child];
            if (!text->tag && text->text && *text->text) return 1;
        }
        return 2;
    }
    if (node->choice && required) {
        const sb_choice *choice = node->choice;
        if (choice->selected >= choice->count) return 2;
        bool single = !node->multiple && (!node->select_size || strtol(node->select_size, NULL, 10) <= 1);
        if (single && choice->selected == 0 && choice->options[0].value && !choice->options[0].value[0]) return 2;
        return 1;
    }
    if (node->field && budget)
        for (size_t i = 0; node->field->data[i]; ++i)
            if (!(i % 64) && style_charge(view, budget)) return -1;
    if (sb_document_value_invalid(doc, index)) return 2;
    /* Other input types retain their initial value even when the host does
     * not yet provide an editing model. */
    if (input && !node->field && !node->checkbox && required &&
        (!type || (!eq_ascii(type, "range") && !eq_ascii(type, "color") &&
                   !eq_ascii(type, "submit"))) &&
        (!node->value || !*node->value)) return 2;
    return 1;
}

/* Buttons and input types for which HTML ignores required still match
 * :optional. A textarea retains its attributes even though it is not yet an
 * editable host control. */
static int required_state(sb_view *view, sb_style_budget *budget, const sb_node *node) {
    const char *tag = node->tag;
    if (!strcmp(tag, "button")) return 0;
    if (!strcmp(tag, "input")) {
        const char *type = node->type;
        if (type && (eq_ascii(type, "hidden") || eq_ascii(type, "button") || eq_ascii(type, "submit") ||
                     eq_ascii(type, "reset") || eq_ascii(type, "image") || eq_ascii(type, "range") ||
                     eq_ascii(type, "color"))) return 0;
        return node->required ? 1 : 0;
    }
    if (!strcmp(tag, "select")) return node->required ? 1 : 0;
    if (strcmp(tag, "textarea")) return 2; /* Neither state applies. */
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (budget && style_charge(view, budget)) return -1;
        if (!strcmp(a->name, "required")) return 1;
    }
    return 0;
}

/* Input and textarea mutability follows their own type/attributes. Other
 * elements inherit the nearest valid contenteditable state. The host may
 * not implement editing for every element that HTML marks as editable. */
static int read_write_state(sb_view *view, sb_style_budget *budget, const selector_state *state, size_t index) {
    const sb_node *node = &state->doc->nodes[index];
    if (!strcmp(node->tag, "input")) {
        const char *type = node->type;
        if (type && (eq_ascii(type, "hidden") || eq_ascii(type, "checkbox") || eq_ascii(type, "radio") ||
                     eq_ascii(type, "file") || eq_ascii(type, "button") || eq_ascii(type, "submit") ||
                     eq_ascii(type, "reset") || eq_ascii(type, "image") || eq_ascii(type, "range") ||
                     eq_ascii(type, "color"))) return 0;
        if (node->readonly) return 0;
        int disabled = disabled_state(view, budget, state, index);
        return disabled < 0 ? -1 : !disabled;
    }
    if (!strcmp(node->tag, "textarea")) {
        for (const sb_attr *a = node->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            if (!strcmp(a->name, "readonly")) return 0;
        }
        int disabled = disabled_state(view, budget, state, index);
        return disabled < 0 ? -1 : !disabled;
    }
    for (;;) {
        if (budget && style_charge(view, budget)) return -1;
        node = &state->doc->nodes[index];
        for (const sb_attr *a = node->attributes; a; a = a->next) {
            if (budget && style_charge(view, budget)) return -1;
            if (strcmp(a->name, "contenteditable")) continue;
            if (!*a->value || eq_ascii(a->value, "true") || eq_ascii(a->value, "plaintext-only")) return 1;
            if (eq_ascii(a->value, "false")) return 0;
            break; /* An invalid first value inherits, including duplicate attributes. */
        }
        if (!index) return 0;
        index = node->parent;
    }
}

/* The host has no custom-element registry. Ordinary HTML elements are
 * defined; hyphenated custom candidates and parser-time `is` candidates
 * remain undefined. Reserved SVG names are ordinary HTML elements here. */
static int defined_state(sb_view *view, sb_style_budget *budget, const sb_node *node) {
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (budget && style_charge(view, budget)) return -1;
        if (!strcmp(a->name, "is")) return 0;
    }
    size_t length = 0;
    bool hyphen = false;
    while (node->tag[length]) {
        if (budget && !(length % 64) && style_charge(view, budget)) return -1;
        if (node->tag[length] == '-') hyphen = true;
        ++length;
    }
    if (budget && !(length % 64) && style_charge(view, budget)) return -1;
    if (!hyphen) return 1;
    static const char *const reserved[] = {"annotation-xml", "color-profile", "font-face", "font-face-src",
                                           "font-face-uri", "font-face-format", "font-face-name", "missing-glyph"};
    for (size_t i = 0; i < sizeof reserved / sizeof reserved[0]; ++i)
        if (strlen(reserved[i]) == length && !memcmp(node->tag, reserved[i], length)) return 1;
    return 0;
}

static int compound_matches(sb_view *view, sb_style_budget *budget, const sb_node *node,
                            size_t index, const selector_state *state, const selector *sel, int part) {
    sb_node staged;
    const char *text = NULL;
    for (size_t i = 0; i < state->count; ++i) if (state->changes[i].element == index) {
        const sb_document_change *change = &state->changes[i];
        text = change->text;
        if (change->classes || change->classes_removed) {
            staged = *node;
            staged.mutation_classes = true;
            staged.classes_removed = change->classes_removed;
            staged.classes = change->classes_removed ? "" : change->classes;
            node = &staged;
        }
        break;
    }
    if (!node->tag)
        return 0;
    compound c = sel->parts[part];
    for (int i = c.first; i < c.first + c.count; ++i) {
        if (budget && style_charge(view, budget))
            return -1;
        const term *t = &sel->terms[i];
        unsigned flags = state->structure ? state->structure[index] : 0;
        const sb_css_position *position = state->positions ? &state->positions[index] : NULL;
        int matched;
        switch (t->kind) {
        case TERM_TYPE: matched = term_equal(view, budget, node->tag, t, !node->xml_attributes); break;
        case TERM_NO_NAMESPACE: matched = 0; break;
        case TERM_ID: matched = term_equal(view, budget, node->id, t, false); break;
        case TERM_CLASS: matched = class_matches(view, budget, node->classes, t); break;
        case TERM_ATTRIBUTE: matched = attribute_matches(view, budget, node, t); break;
        case TERM_LANG: matched = language_matches(view, budget, state, index, t); break;
        case TERM_CHECKED: matched = checked_state(view, budget, state, index); break;
        case TERM_PLACEHOLDER: matched = placeholder_state(view, budget, state, index); break;
        case TERM_DEFAULT: matched = default_state(view, budget, state, index); break;
        case TERM_INDETERMINATE: matched = indeterminate_state(view, budget, state, index); break;
        case TERM_VALID: case TERM_INVALID:
            matched = state->validity && state->validity[index] == (t->kind == TERM_VALID ? 1 : 2);
            break;
        case TERM_ENABLED: case TERM_DISABLED: {
            int disabled = disabled_state(view, budget, state, index);
            if (disabled < 0) return -1;
            matched = disabled != 2 && (t->kind == TERM_DISABLED ? disabled : !disabled);
            break;
        }
        case TERM_REQUIRED: case TERM_OPTIONAL: {
            int required = required_state(view, budget, node);
            if (required < 0) return -1;
            matched = required != 2 && (t->kind == TERM_REQUIRED ? required : !required);
            break;
        }
        case TERM_READ_ONLY: case TERM_READ_WRITE: {
            int writable = read_write_state(view, budget, state, index);
            if (writable < 0) return -1;
            matched = t->kind == TERM_READ_WRITE ? writable : !writable;
            break;
        }
        case TERM_DEFINED: matched = defined_state(view, budget, node); break;
        /* Treat all hyperlinks as unvisited, independent of host history. */
        case TERM_VISITED: matched = 0; break;
        case TERM_LINK: {
            attr_selector href = {.name = "href", .length = 4, .op = ATTR_PRESENT};
            term present = {.kind = TERM_ATTRIBUTE, .attribute = &href};
            matched = (!strcmp(node->tag, "a") || !strcmp(node->tag, "area"))
                ? attribute_matches(view, budget, node, &present) : 0;
            break;
        }
        case TERM_FILTERED_CHILD: case TERM_FILTERED_LAST_CHILD:
        case TERM_IS: case TERM_WHERE: case TERM_NOT: case TERM_HAS:
            matched = !!(t->list->bits[index / 8] & (1u << (index % 8)));
            if (t->kind == TERM_NOT) matched = !matched;
            break;
        case TERM_ROOT: matched = index == 0; break;
        case TERM_SCOPE: matched = index == state->scope; break;
        case TERM_FIRST_CHILD: matched = !!(flags & STRUCT_FIRST); break;
        case TERM_LAST_CHILD: matched = !!(flags & STRUCT_LAST); break;
        case TERM_ONLY_CHILD:
            matched = (flags & (STRUCT_FIRST | STRUCT_LAST)) == (STRUCT_FIRST | STRUCT_LAST);
            break;
        case TERM_EMPTY:
            matched = text ? !*text : !!(flags & STRUCT_EMPTY);
            break;
        case TERM_FIRST_OF_TYPE: matched = position && position->type_forward == 1; break;
        case TERM_LAST_OF_TYPE: matched = position && position->type_reverse == 1; break;
        case TERM_ONLY_OF_TYPE:
            matched = position && position->type_forward == 1 && position->type_reverse == 1;
            break;
        case TERM_NTH_CHILD:
            matched = position && sb_css_anb_matches(t->formula, position->forward); break;
        case TERM_NTH_LAST_CHILD:
            matched = position && sb_css_anb_matches(t->formula, position->reverse); break;
        case TERM_NTH_OF_TYPE:
            matched = position && sb_css_anb_matches(t->formula, position->type_forward); break;
        case TERM_NTH_LAST_OF_TYPE:
            matched = position && sb_css_anb_matches(t->formula, position->type_reverse); break;
        default: matched = 0; break;
        }
        if (matched <= 0)
            return matched;
    }
    return 1;
}
/* Track all possible ancestor paths at once, avoiding exponential backtracking. */
static int matches(const sb_document *doc, size_t node, const rule *r, sb_view *view,
                   sb_style_budget *budget, const selector_state *state) {
    if (r->sibling_matches)
        return !!(r->sibling_matches[node / 8] & (1u << (node % 8)));
    const selector *sel = &r->selector;
    uint32_t states = UINT32_C(1) << (sel->part_count - 1);
    for (;;) {
        uint32_t next = 0;
        for (int i = 0; i < sel->part_count; ++i) {
            if (budget && style_charge(view, budget))
                return -1;
            uint32_t bit = UINT32_C(1) << i;
            if (!(states & bit))
                continue;
            int matched = compound_matches(view, budget, &doc->nodes[node], node, state, sel, i);
            if (matched < 0)
                return -1;
            if (matched) {
                if (!i)
                    return 1;
                next |= UINT32_C(1) << (i - 1);
            }
            /* A descendant relationship allows skipping this ancestor. */
            if (i < sel->part_count - 1 && sel->parts[i + 1].relation == REL_DESCENDANT)
                next |= bit;
        }
        if (!node || !next)
            return 0;
        node = doc->nodes[node].parent;
        states = next;
    }
}
/* Evaluate a sibling selector or logical branch once, merging into result. Prefix bits represent
 * complete matches ending at each node; ancestor and sibling unions make
 * arbitrary combinations of descendant, child, + and ~ linear in nodes. */
static int forward_selector(sb_document *doc, const selector *sel, unsigned char *result,
                            uint32_t *prefix, uint32_t *ancestors,
                            sb_view *view, sb_style_budget *budget, const selector_state *state) {
    memset(prefix, 0, doc->count * sizeof *prefix);
    memset(ancestors, 0, doc->count * sizeof *ancestors);
    int root = compound_matches(view, budget, &doc->nodes[0], 0, state, sel, 0);
    if (root < 0) return -1;
    prefix[0] = ancestors[0] = (uint32_t)root;
    if (root && sel->part_count == 1) result[0] |= 1;
    for (size_t parent = 0; parent < doc->count; ++parent) {
        if (budget && style_charge(view, budget)) return -1;
        uint32_t previous = 0, preceding = 0;
        for (size_t node = doc->nodes[parent].first; node; node = doc->nodes[node].next) {
            if (budget && style_charge(view, budget)) return -1;
            if (!doc->nodes[node].tag) continue;
            uint32_t bits = 0;
            for (int i = 0; i < sel->part_count; ++i) {
                if (budget && style_charge(view, budget)) return -1;
                if (i) {
                    uint32_t needed = UINT32_C(1) << (i - 1), candidates = 0;
                    switch (sel->parts[i].relation) {
                    case REL_CHILD: candidates = prefix[parent]; break;
                    case REL_DESCENDANT: candidates = ancestors[parent]; break;
                    case REL_ADJACENT: candidates = previous; break;
                    case REL_SUBSEQUENT: candidates = preceding; break;
                    }
                    if (!(candidates & needed)) continue;
                }
                int match = compound_matches(view, budget, &doc->nodes[node], node,
                                             state, sel, i);
                if (match < 0) return -1;
                if (match) bits |= UINT32_C(1) << i;
            }
            prefix[node] = bits;
            ancestors[node] = bits | ancestors[parent];
            previous = bits;
            preceding |= bits;
            if (bits & (UINT32_C(1) << (sel->part_count - 1)))
                result[node / 8] |= (unsigned char)(1u << (node % 8));
        }
    }
    return 0;
}
/* Match :has() from right to left. Bit i at an anchor means that the
 * relation before compound i can reach a match for the entire suffix i..end.
 * The relation decides whether a bit travels up the tree or to the left.
 * Only descendant and general-sibling bits travel more than one step. */
static int relative_selector(sb_document *doc, const selector *sel, unsigned char *result,
                             uint32_t *order, uint32_t *below,
                             sb_view *view, sb_style_budget *budget, const selector_state *state) {
    memset(below, 0, doc->count * sizeof *below);
    uint32_t vertical = 0, descendants = 0, subsequent = 0;
    for (int i = 0; i < sel->part_count; ++i) {
        uint32_t bit = UINT32_C(1) << i;
        switch (sel->parts[i].relation) {
        case REL_CHILD: vertical |= bit; break;
        case REL_DESCENDANT: vertical |= bit; descendants |= bit; break;
        case REL_ADJACENT: break;
        case REL_SUBSEQUENT: subsequent |= bit; break;
        }
    }
    /* Parents precede their children in the node array. Use the actual
     * sibling links for order, skipping text even between adjacent boxes. */
    for (size_t parent = doc->count; parent-- > 0;) {
        if (budget && style_charge(view, budget)) return -1;
        size_t count = 0;
        for (size_t node = doc->nodes[parent].first; node; node = doc->nodes[node].next) {
            if (budget && style_charge(view, budget)) return -1;
            if (doc->nodes[node].tag) order[count++] = (uint32_t)node;
        }
        uint32_t following = 0;
        while (count) {
            size_t node = order[--count];
            uint32_t reachable = below[node] | following;
            if (reachable & 1) result[node / 8] |= (unsigned char)(1u << (node % 8));
            uint32_t bits = 0;
            for (int i = sel->part_count - 1; i >= 0; --i) {
                if (budget && style_charge(view, budget)) return -1;
                uint32_t bit = UINT32_C(1) << i;
                if (i != sel->part_count - 1 && !(reachable & (bit << 1))) continue;
                int match = compound_matches(view, budget, &doc->nodes[node], node,
                                             state, sel, i);
                if (match < 0) return -1;
                if (match) bits |= bit;
            }
            below[parent] |= (bits & vertical) | (below[node] & descendants);
            following = (bits & ~vertical) | (following & subsequent);
        }
    }
    if (below[0] & 1) result[0] |= 1;
    return 0;
}

enum { NEED_STRUCTURE = 1, NEED_POSITIONS = 2, NEED_TYPES = 4, NEED_FORWARD = 8,
       NEED_DEFAULT = 16, NEED_INDETERMINATE = 32, NEED_VALIDITY = 64 };
static int selector_needs(const selector *sel) {
    int needs = sel->uses_siblings ? NEED_FORWARD : 0;
    for (int j = 0; j < sel->term_count; ++j) {
        const term *t = &sel->terms[j];
        unsigned char kind = t->kind;
        if (list_kind(kind)) {
            needs |= NEED_FORWARD;
            for (logical_branch *b = t->list->branches; b; b = b->next)
                needs |= selector_needs(&b->sel);
        } else if (kind == TERM_FIRST_CHILD || kind == TERM_LAST_CHILD ||
                   kind == TERM_ONLY_CHILD || kind == TERM_EMPTY)
            needs |= NEED_STRUCTURE;
        else if (kind == TERM_DEFAULT)
            needs |= NEED_DEFAULT;
        else if (kind == TERM_INDETERMINATE)
            needs |= NEED_INDETERMINATE;
        else if (kind == TERM_VALID || kind == TERM_INVALID)
            needs |= NEED_VALIDITY;
        else if (kind == TERM_FIRST_OF_TYPE || kind == TERM_LAST_OF_TYPE ||
                 kind == TERM_ONLY_OF_TYPE || kind == TERM_NTH_OF_TYPE || kind == TERM_NTH_LAST_OF_TYPE)
            needs |= NEED_TYPES | NEED_POSITIONS;
        else if (kind == TERM_NTH_CHILD || kind == TERM_NTH_LAST_CHILD)
            needs |= NEED_POSITIONS;
    }
    return needs;
}

static unsigned char *match_bits(sb_arena *arena, size_t count) {
    size_t bytes = count / 8 + (count % 8 != 0);
    unsigned char *bits = sb_alloc(arena, bytes);
    if (bits) memset(bits, 0, bytes);
    return bits;
}

/* Narrow the union of the "of" selectors in place. Count each element
 * once even when multiple branches match it. Text does not take a slot. */
static int filter_positions(const sb_document *doc, term *t, uint32_t *order,
                            sb_view *view, sb_style_budget *budget) {
    unsigned char *bits = t->list->bits;
    if (!sb_css_anb_matches(t->list->filter, 1)) bits[0] &= (unsigned char)~1u;
    for (size_t parent = 0; parent < doc->count; ++parent) {
        if (budget && style_charge(view, budget)) return -1;
        size_t count = 0;
        for (size_t i = doc->nodes[parent].first; i; i = doc->nodes[i].next) {
            if (budget && style_charge(view, budget)) return -1;
            if (bits[i / 8] & (1u << (i % 8))) order[count++] = (uint32_t)i;
        }
        for (size_t j = 0; j < count; ++j) {
            if (budget && style_charge(view, budget)) return -1;
            size_t position = t->kind == TERM_FILTERED_CHILD ? j + 1 : count - j;
            if (!sb_css_anb_matches(t->list->filter, position)) {
                size_t i = order[j];
                bits[i / 8] &= (unsigned char)~(1u << (i % 8));
            }
        }
    }
    return 0;
}

/* Resolve inner lists before outer ones. Each list owns one union bitmap
 * for this style pass. All branches reuse the same two traversal arrays. */
static int prepare_lists(sb_document *doc, selector *sel, sb_arena *scratch,
                         uint32_t *prefix, uint32_t *ancestors,
                         sb_view *view, sb_style_budget *budget, const selector_state *state) {
    for (int i = 0; i < sel->term_count; ++i) {
        term *t = &sel->terms[i];
        if (!list_kind(t->kind)) continue;
        t->list->bits = match_bits(scratch, doc->count);
        if (!t->list->bits) return -1;
        for (logical_branch *b = t->list->branches; b; b = b->next) {
            if (prepare_lists(doc, &b->sel, scratch, prefix, ancestors,
                              view, budget, state)) return -1;
            if (t->kind == TERM_HAS) {
                if (relative_selector(doc, &b->sel, t->list->bits, prefix, ancestors,
                                      view, budget, state)) return -1;
            } else if (forward_selector(doc, &b->sel, t->list->bits, prefix, ancestors,
                                        view, budget, state)) return -1;
        }
        if (filtered_kind(t->kind) && filter_positions(doc, t, prefix, view, budget)) return -1;
    }
    return 0;
}

/* Custom properties are computed per element and live only in this restyle's
 * scratch arena. The supported color, background, size, spacing, gap, inset
 * font and grid-template longhands use this bounded substitution path. */
typedef struct { bool active, inline_only, origin; int layer; } revert_cutoff;
static bool revert_allows(const layer_registry *layers, revert_cutoff cutoff, int layer, int important) {
    if (!cutoff.active) return true;
    if (cutoff.origin) return false;
    if (cutoff.inline_only) return layer != LAYER_INLINE;
    if (important || layer == LAYER_INLINE) return false;
    return layer_compare(layers, layer, cutoff.layer, false) < 0;
}
static void revert_advance(revert_cutoff *cutoff, int layer) {
    cutoff->active = true;
    cutoff->inline_only = layer == LAYER_INLINE;
    cutoff->origin = false;
    cutoff->layer = layer;
}
static void revert_origin(revert_cutoff *cutoff) {
    cutoff->active = true;
    cutoff->origin = true;
}
static int revert_rank_better(const layer_registry *layers, const rank *old,
                              int important, int specificity, int layer, size_t order) {
    if (!old->set) return 1;
    if (important != old->important) return important > old->important;
    int comparison = layer_compare(layers, layer, old->layer, important);
    return comparison ? comparison > 0 : specificity != old->specificity ?
           specificity > old->specificity : order >= old->order;
}

typedef struct custom_value {
    const char *name, *raw, *computed;
    int important, specificity, resolving, layer;
    size_t order;
    bool cyclic;
    struct custom_value *next;
} custom_value;
typedef struct custom_candidate {
    decl *declaration;
    int layer, specificity;
    size_t order;
    struct custom_candidate *next;
} custom_candidate;
typedef struct {
    custom_value *entry;
    custom_candidate *candidates, *winner;
    rank selected;
    revert_cutoff cutoff;
} custom_roll;
typedef struct {
    sb_arena *arena;
    sb_view *view;
    sb_style_budget *budget;
    const layer_registry *layers;
    custom_roll *rolls;
    sb_arena *candidate_arena;
    int roll_count;
    custom_value *head, *parent;
    custom_value *stack[CUSTOM_DEPTH];
    int stack_depth;
    bool failed, retry;
} custom_context;
static custom_value *custom_find(custom_context *ctx, custom_value *entry, const char *name, size_t len) {
    int count = 0;
    for (; entry; entry = entry->next) {
        if (++count > CUSTOM_CHAIN || (ctx->budget && style_charge(ctx->view, ctx->budget))) {
            if (count > CUSTOM_CHAIN) sb_fail(ctx->view, "CSS variable lookup limit exceeded");
            ctx->failed = true; return NULL;
        }
        if (strlen(entry->name) == len && !memcmp(entry->name, name, len)) return entry;
    }
    return NULL;
}
static int custom_collect(custom_context *ctx, decl *d, int specificity, int layer, size_t *order) {
    for (; d; d = d->next) {
        if (d->prop != -1) continue;
        if (ctx->budget && style_charge(ctx->view, ctx->budget)) return -1;
        size_t o = (*order)++;
        custom_value *entry = custom_find(ctx, ctx->head, d->custom->name, strlen(d->custom->name));
        if (ctx->failed) return -1;
        bool local = false;
        for (custom_value *p = ctx->head; p != ctx->parent; p = p->next)
            if (p == entry) { local = true; break; }
        if (!local) {
            int count = 0;
            for (custom_value *p = ctx->head; p != ctx->parent; p = p->next) ++count;
            if (count == CUSTOM_LIMIT) return sb_fail(ctx->view, "CSS custom property limit exceeded");
            entry = sb_alloc(ctx->arena, sizeof *entry);
            if (!entry) return -1;
            entry->name = d->custom->name; entry->next = ctx->head; ctx->head = entry;
            entry->specificity = -1;
        }
        if (ctx->rolls) {
            int index = 0;
            while (index < ctx->roll_count && ctx->rolls[index].entry != entry) {
                if (ctx->budget && style_charge(ctx->view, ctx->budget)) return -1;
                ++index;
            }
            if (index == ctx->roll_count) {
                if (ctx->roll_count == CUSTOM_LIMIT) return sb_fail(ctx->view, "CSS custom property limit exceeded");
                ctx->rolls[ctx->roll_count++].entry = entry;
            }
            custom_candidate *candidate = sb_alloc(ctx->candidate_arena, sizeof *candidate);
            if (!candidate) return -1;
            *candidate = (custom_candidate){.declaration = d, .layer = layer, .specificity = specificity,
                                             .order = o, .next = ctx->rolls[index].candidates};
            ctx->rolls[index].candidates = candidate;
            continue;
        }
        if (entry->specificity >= 0 && (entry->important > d->important ||
            (entry->important == d->important &&
             (layer_compare(ctx->layers, entry->layer, layer, d->important) > 0 ||
              (entry->layer == layer && (entry->specificity > specificity ||
               (entry->specificity == specificity && entry->order > o))))))) continue;
        entry->raw = d->custom->value; entry->important = d->important;
        entry->specificity = specificity; entry->layer = layer; entry->order = o;
    }
    return 0;
}
/* Parse a var() call and locate its matching close without interpreting the
 * fallback. The name is an unescaped custom-property identifier. */
static int custom_call(sb_view *view, const char *p, const char *end, const char **name, size_t *len,
                       const char **fallback, const char **close) {
    const char *q = p + 4;
    while (q < end && ws(*q)) ++q;
    *name = q;
    if (end - q < 3 || q[0] != '-' || q[1] != '-') return 0;
    q += 2;
    while (q < end && (ident(*q) || (unsigned char)*q >= 0x80)) ++q;
    *len = (size_t)(q - *name);
    if (*len == 2) return 0;
    while (q < end && ws(*q)) ++q;
    *fallback = NULL;
    if (q < end && *q == ',') *fallback = ++q;
    else if (q >= end || *q != ')') return 0;
    int nesting = 0; char quote = 0;
    for (; q < end; ++q) {
        if (view->style_budget && !((size_t)(q - p) % 64) && style_charge(view, view->style_budget)) return -1;
        if (quote) {
            if (*q == '\\' && q + 1 < end) ++q;
            else if (*q == quote) quote = 0;
        } else if (*q == '\'' || *q == '"') quote = *q;
        else if (*q == '(') ++nesting;
        else if (*q == ')') {
            if (!nesting) { *close = q; return 1; }
            --nesting;
        }
    }
    return 0;
}
static int custom_var_at(const char *start, const char *p, const char *end) {
    return end - p >= 4 && tolower((unsigned char)p[0]) == 'v' &&
           tolower((unsigned char)p[1]) == 'a' && tolower((unsigned char)p[2]) == 'r' && p[3] == '(' &&
           (p == start || (!ident(p[-1]) && (unsigned char)p[-1] < 0x80));
}
static int custom_syntax(sb_arena *arena, const char *text) {
    const char *end = text + strlen(text); char quote = 0;
    if ((size_t)(end - text) > CUSTOM_TEXT) return sb_fail(arena->view, "CSS variable size limit exceeded");
    for (const char *p = text; p < end; ++p) {
        if (arena->view->style_budget && !((size_t)(p - text) % 64) &&
            style_charge(arena->view, arena->view->style_budget)) return -1;
        if (*p == '\\' && p + 1 < end) { ++p; continue; }
        if (quote) { if (*p == quote) quote = 0; continue; }
        if (*p == '\'' || *p == '"') { quote = *p; continue; }
        if (custom_var_at(text, p, end)) {
            const char *name, *fallback, *close; size_t len;
            int parsed = custom_call(arena->view, p, end, &name, &len, &fallback, &close);
            if (parsed <= 0) return parsed;
        }
    }
    return 1;
}
static int custom_append(char *out, size_t *used, const char *text, size_t len) {
    if (len > CUSTOM_TEXT - *used) return 0;
    memcpy(out + *used, text, len); *used += len; return 1;
}
static int custom_expand(custom_context *, const char *, const char *, char *, size_t *, int);
static int custom_resolve(custom_context *ctx, custom_value *entry, int depth) {
    if (entry->computed || entry->cyclic) return 1;
    if (depth >= CUSTOM_DEPTH) return sb_fail(ctx->view, "CSS variable depth limit exceeded");
    if (entry->resolving) {
        int first = ctx->stack_depth - 1;
        while (first >= 0 && ctx->stack[first] != entry) --first;
        for (int i = first; i >= 0 && i < ctx->stack_depth; ++i) ctx->stack[i]->cyclic = true;
        return 1;
    }
    if (eq_ascii(entry->raw, "initial")) { entry->cyclic = true; return 1; }
    if (eq_ascii(entry->raw, "inherit") || eq_ascii(entry->raw, "unset")) {
        custom_value *parent = custom_find(ctx, ctx->parent, entry->name, strlen(entry->name));
        if (ctx->failed) return -1;
        if (parent && parent->computed) entry->computed = parent->computed;
        else entry->cyclic = true;
        return 1;
    }
    if (ctx->stack_depth == CUSTOM_DEPTH) return sb_fail(ctx->view, "CSS variable depth limit exceeded");
    entry->resolving = 1; ctx->stack[ctx->stack_depth++] = entry;
    char buffer[CUSTOM_TEXT + 1]; size_t used = 0;
    int ok = custom_expand(ctx, entry->raw, entry->raw + strlen(entry->raw), buffer, &used, depth + 1);
    --ctx->stack_depth; entry->resolving = 0;
    if (ok < 0) return -1;
    if (!ok || entry->cyclic) { entry->cyclic = true; return 1; }
    if (ctx->rolls) {
        char keyword[CUSTOM_TEXT + 1];
        memcpy(keyword, buffer, used);
        keyword[used] = 0;
        int rollback = rollback_keyword(ctx->arena, keyword);
        if (rollback < 0) return -1;
        if (rollback) {
            for (int i = 0; i < ctx->roll_count; ++i) if (ctx->rolls[i].entry == entry && ctx->rolls[i].winner) {
                if (rollback == 2) revert_origin(&ctx->rolls[i].cutoff);
                else revert_advance(&ctx->rolls[i].cutoff, ctx->rolls[i].selected.layer);
                ctx->retry = true;
                return -1;
            }
        }
    }
    entry->computed = sb_copy(ctx->arena, buffer, used);
    return entry->computed ? 1 : -1;
}
static int custom_expand(custom_context *ctx, const char *start, const char *end,
                         char *out, size_t *used, int depth) {
    if (depth >= CUSTOM_DEPTH) return sb_fail(ctx->view, "CSS variable depth limit exceeded");
    if ((size_t)(end - start) > CUSTOM_TEXT) return sb_fail(ctx->view, "CSS variable size limit exceeded");
    const char *chunk = start; char quote = 0;
    for (const char *p = start; p < end; ++p) {
        if (ctx->budget && !((size_t)(p - start) % 64) && style_charge(ctx->view, ctx->budget)) return -1;
        if (*p == '\\' && p + 1 < end) { ++p; continue; }
        if (quote) {
            if (*p == '\\' && p + 1 < end) ++p;
            else if (*p == quote) quote = 0;
            continue;
        }
        if (*p == '\'' || *p == '"') { quote = *p; continue; }
        if (!custom_var_at(start, p, end)) continue;
        if (ctx->budget && style_charge(ctx->view, ctx->budget)) return -1;
        const char *name, *fallback, *close; size_t len;
        int parsed = custom_call(ctx->view, p, end, &name, &len, &fallback, &close);
        if (parsed < 0) return -1;
        if (!parsed || !custom_append(out, used, chunk, (size_t)(p - chunk)) ||
            !custom_append(out, used, " ", 1)) return 0;
        custom_value *entry = custom_find(ctx, ctx->head, name, len);
        if (ctx->failed) return -1;
        if (entry && custom_resolve(ctx, entry, depth + 1) < 0) return -1;
        if (ctx->stack_depth && ctx->stack[ctx->stack_depth - 1]->cyclic) return 0;
        if (entry && entry->computed) {
            if (!custom_append(out, used, entry->computed, strlen(entry->computed))) return 0;
        } else if (fallback) {
            int result = custom_expand(ctx, fallback, close, out, used, depth + 1);
            if (result <= 0) return result;
        } else return 0;
        if (!custom_append(out, used, " ", 1)) return 0;
        p = close; chunk = close + 1;
    }
    return custom_append(out, used, chunk, (size_t)(end - chunk));
}
static int custom_compute(custom_context *ctx) {
    for (custom_value *entry = ctx->head; entry != ctx->parent; entry = entry->next)
        if (custom_resolve(ctx, entry, 0) < 0) return -1;
    return 0;
}
/* Candidate cutoffs only move toward lower-priority layers. Recompute the
 * complete local environment after each change so dependencies and cycles
 * never retain values from an obsolete winner. */
static int custom_revert_compute(custom_context *ctx) {
    sb_arena values = {.view = ctx->view};
    sb_arena *saved = ctx->arena;
    int result = -1;
    for (int pass = 0; pass <= CUSTOM_LIMIT * (LAYER_LIMIT + 2); ++pass) {
        sb_release(&values);
        ctx->arena = &values;
        bool changed = false;
        for (int i = 0; i < ctx->roll_count; ++i) {
            custom_roll *roll = &ctx->rolls[i];
            roll->winner = NULL;
            roll->selected = (rank){0};
            for (custom_candidate *c = roll->candidates; c; c = c->next) {
                if (ctx->budget && style_charge(ctx->view, ctx->budget)) goto done;
                decl *d = c->declaration;
                if (!revert_allows(ctx->layers, roll->cutoff, c->layer, d->important) ||
                    !revert_rank_better(ctx->layers, &roll->selected, d->important,
                                        c->specificity, c->layer, c->order)) continue;
                roll->selected = (rank){.set = 1, .important = d->important, .specificity = c->specificity,
                                        .layer = c->layer, .order = c->order};
                roll->winner = c;
            }
            roll->entry->raw = roll->winner ? roll->winner->declaration->custom->value : "inherit";
            roll->entry->computed = NULL;
            roll->entry->cyclic = false;
            roll->entry->resolving = 0;
            if (roll->winner) {
                int rollback = rollback_keyword(&values, roll->entry->raw);
                if (rollback < 0) goto done;
                if (rollback) {
                    if (rollback == 2) revert_origin(&roll->cutoff);
                    else revert_advance(&roll->cutoff, roll->selected.layer);
                    changed = true;
                }
            }
        }
        if (changed) continue;
        ctx->retry = false;
        if (custom_compute(ctx)) {
            if (ctx->retry) continue;
            goto done;
        }
        for (int i = 0; i < ctx->roll_count; ++i) {
            custom_value *entry = ctx->rolls[i].entry;
            if (entry->computed) {
                entry->computed = sb_copy(saved, entry->computed, strlen(entry->computed));
                if (!entry->computed) goto done;
            }
        }
        result = 0;
        goto done;
    }
    sb_fail(ctx->view, "CSS revert-layer work limit exceeded");
done:
    ctx->arena = saved;
    sb_release(&values);
    return result;
}

static int custom_revert_for_node(custom_context *ctx, sb_document *doc, size_t node,
                                  rule *rules, decl *inline_decls, const selector_state *state) {
    sb_arena candidates = {.view = ctx->view};
    custom_roll rolls[CUSTOM_LIMIT] = {{0}};
    size_t order = 0;
    int result = -1;
    ctx->rolls = rolls;
    ctx->candidate_arena = &candidates;
    for (rule *r = rules; r; r = r->next) {
        int matched = matches(doc, node, r, ctx->view, ctx->budget, state);
        if (matched < 0 || (matched && custom_collect(ctx, r->decls, r->selector.specificity, r->layer, &order)))
            goto done;
    }
    if (custom_collect(ctx, inline_decls, INT_MAX, LAYER_INLINE, &order) || custom_revert_compute(ctx)) goto done;
    result = 0;
done:
    sb_release(&candidates);
    ctx->rolls = NULL;
    ctx->candidate_arena = NULL;
    return result;
}

static int pending_spacing_value(int property, char *text, uint8_t shorthand, int *out) {
    char *tokens[4];
    int count = shorthand_tokens(text, tokens, 4), values[4];
    if (!count) return 0;
    if (shorthand == PENDING_LOGICAL_INLINE || shorthand == PENDING_LOGICAL_BLOCK) {
        if (!logical_edge_values(property, tokens, count, values)) return 0;
        int first = property >= MARGIN_TOP && property <= MARGIN_LEFT ? MARGIN_TOP :
                    inset_property(property) ? INSET_TOP : PADDING_TOP;
        int start = first + (shorthand == PENDING_LOGICAL_INLINE ? 3 : 0);
        *out = values[property == start ? 0 : 1];
        return 1;
    }
    if (property == ROW_GAP || property == COLUMN_GAP) {
        if (!gap_values(tokens, count, values)) return 0;
        *out = values[property - ROW_GAP]; return 1;
    }
    if (property == OBJECT_X || property == OBJECT_Y) {
        if (!object_position_values(tokens, count, values)) return 0;
        *out = values[property - OBJECT_X]; return 1;
    }
    if (flex_flow_property(property)) {
        if (!flex_flow_values(tokens, count, values)) return 0;
        *out = values[property == FLEX_WRAP]; return 1;
    }
    if (flex_size_property(property)) {
        if (!flex_values(tokens, count, values)) return 0;
        *out = values[property - FLEX_GROW]; return 1;
    }
    if (alignment_property(property)) {
        int shorthand = property == ALIGN_ITEMS || property == JUSTIFY_ITEMS ? PLACE_ITEMS :
                        property == ALIGN_SELF || property == JUSTIFY_SELF ? PLACE_SELF : PLACE_CONTENT;
        int align, justify;
        place_properties(shorthand, &align, &justify);
        if (!place_values(shorthand, tokens, count, values)) return 0;
        *out = values[property == justify]; return 1;
    }
    int margin = property >= MARGIN_TOP && property <= MARGIN_LEFT;
    int inset = inset_property(property);
    int first = margin ? MARGIN_TOP : inset ? INSET_TOP : PADDING_TOP;
    int spacing = margin ? MARGIN_SHORTHAND : inset ? INSET_SHORTHAND : PADDING_SHORTHAND;
    if (!spacing_values(spacing, tokens, count, values)) return 0;
    *out = values[property - first]; return 1;
}

static int revert_consider(decl *d, int specificity, int layer, size_t *order,
                           const layer_registry *layers, const revert_cutoff cutoffs[],
                           rank ranks[], const decl *winners[], sb_view *view, sb_style_budget *budget) {
    for (; d; d = d->next) {
        if (d->prop < 0) continue;
        if (d->prop >= PROPERTIES) return sb_fail(view, "CSS declaration property out of range");
        if (budget && style_charge(view, budget)) return -1;
        int p = d->prop;
        size_t position = (*order)++;
        if (!revert_allows(layers, cutoffs[p], layer, d->important) ||
            !revert_rank_better(layers, &ranks[p], d->important, specificity, layer, position)) continue;
        ranks[p] = (rank){.set = 1, .important = d->important, .specificity = specificity,
                          .layer = layer, .order = position};
        winners[p] = d;
    }
    return 0;
}

/* Re-select only on pages containing the rollback keyword. A cutoff moves
 * strictly down the cascade on every iteration; the loop is also work-charged. */
static int revert_winners(sb_document *doc, size_t node, rule *rules, decl *inline_decls,
                          sb_view *view, sb_style_budget *budget, const selector_state *state,
                          custom_context *custom, const decl *winners[]) {
    revert_cutoff cutoffs[PROPERTIES] = {{0}};
    for (int pass = 0; pass <= LAYER_LIMIT + 2; ++pass) {
        rank selected[PROPERTIES] = {{0}};
        memset(winners, 0, PROPERTIES * sizeof *winners);
        size_t order = 0;
        for (rule *r = rules; r; r = r->next) {
            int matched = matches(doc, node, r, view, budget, state);
            if (matched < 0) return -1;
            if (matched && revert_consider(r->decls, r->selector.specificity, r->layer, &order,
                                           custom->layers, cutoffs, selected, winners, view, budget)) return -1;
        }
        if (revert_consider(inline_decls, INT_MAX, LAYER_INLINE, &order, custom->layers,
                            cutoffs, selected, winners, view, budget)) return -1;
        bool changed = false;
        for (int p = 0; p < PROPERTIES; ++p) {
            const decl *d = winners[p];
            if (!d || !d->has_pending) continue;
            char buffer[CUSTOM_TEXT + 1];
            size_t used = 0;
            int expanded = custom_expand(custom, d->pending, d->pending + strlen(d->pending), buffer, &used, 0);
            if (expanded < 0) return -1;
            buffer[used] = 0;
            if (expanded) {
                sb_arena probe = {.view = view};
                int rollback = rollback_keyword(&probe, buffer);
                sb_release(&probe);
                if (rollback < 0) return -1;
                if (rollback) {
                    if (rollback == 2) revert_origin(&cutoffs[p]);
                    else revert_advance(&cutoffs[p], selected[p].layer);
                    changed = true;
                }
            }
        }
        if (!changed) return 0;
    }
    return sb_fail(view, "CSS revert-layer work limit exceeded");
}
static int revert_hint(sb_view *view, sb_style_budget *budget, const char *text) {
    size_t length = strlen(text), next_charge = 0;
    char quote = 0;
    bool comment = false;
    for (size_t i = 0; i < length; ++i) {
        if (budget && i >= next_charge) {
            if (style_charge(view, budget)) return -1;
            next_charge = i + 64;
        }
        if (comment) {
            if (text[i] == '*' && i + 1 < length && text[i + 1] == '/') { ++i; comment = false; }
            continue;
        }
        if (quote) {
            if (text[i] == '\\' && i + 1 < length) ++i;
            else if (text[i] == quote) quote = 0;
            continue;
        }
        if (text[i] == '\'' || text[i] == '"') { quote = text[i]; continue; }
        if (text[i] == '/' && i + 1 < length && text[i + 1] == '*') { ++i; comment = true; continue; }
        if (i && (ident(text[i - 1]) || (unsigned char)text[i - 1] >= 0x80)) continue;
        if (text[i] != '\\' && (unsigned char)text[i] < 0x80 && !ident_start(text + i, length - i)) continue;
        sb_arena probe = {.view = view};
        const char *name;
        size_t cursor = i, name_length = 0;
        int parsed = selector_name(&probe, text, length, &cursor, &name, &name_length);
        int found = parsed > 0 ? rollback_name(name, name_length) : 0;
        if (budget && cursor > i) {
            while (next_charge < cursor) {
                if (style_charge(view, budget)) { sb_release(&probe); return -1; }
                next_charge += 64;
            }
        }
        sb_release(&probe);
        if (parsed < 0) return -1;
        if (found) return 1;
        if (cursor > i) i = cursor - 1;
    }
    return 0;
}

static int apply(sb_style *s, rank ranks[], decl *d, int specificity, int layer, size_t *order,
                 int parent_font, int root_font, uint32_t parent_color, int parent_space, bool parent_wrap,
                 const sb_style *parent,
                 int *line_raw, int *indent_raw, int *border_width, int *border_solid, sb_view *view,
                 sb_style_budget *budget, custom_context *custom, const decl *const winners[]) {
    for (; d; d = d->next) {
        if (d->prop < 0) continue;
        if (d->prop >= PROPERTIES) return sb_fail(view, "CSS declaration property out of range");
        if (winners && winners[d->prop] != d) continue;
        if (budget && style_charge(view, budget))
            return -1;
        rank *r = &ranks[d->prop];
        size_t o = (*order)++;
        if (r->set &&
            (r->important > d->important ||
             (r->important == d->important &&
              (layer_compare(custom->layers, r->layer, layer, d->important) > 0 ||
               (r->layer == layer &&
                (r->specificity > specificity || (r->specificity == specificity && r->order > o)))))))
            continue;
        r->set = 1;
        r->important = d->important;
        r->specificity = specificity;
        r->layer = layer;
        r->order = o;
        r->color_kind = d->color_kind;
        uint8_t pending_shorthand = d->pending_shorthand == PENDING_ALL ?
                                    (border_longhand(d->prop) ? (uint8_t)d->prop : 0) : d->pending_shorthand;
        int resolved_value = d->value;
        bool resolved_negative = d->grid_negative;
        bool resolved_order_inherit = d->order_inherit;
        z_kind resolved_z_kind = d->z_kind;
        int32_t pending_tracks[2 * SB_GRID_COLUMNS] = {0};
        if (d->has_pending) {
            char buffer[CUSTOM_TEXT + 1]; size_t used = 0;
            int expanded = custom_expand(custom, d->pending, d->pending + strlen(d->pending), buffer, &used, 0);
            if (expanded < 0) return -1;
            buffer[used] = 0;
            char *text = trim(buffer);
            if (d->pending_shorthand == PENDING_ALL &&
                (!expanded || (!eq_ascii(text, "inherit") && !eq_ascii(text, "initial") && !eq_ascii(text, "unset")))) {
                memcpy(buffer, "unset", sizeof "unset");
                text = buffer;
                expanded = 1;
            }
            int color;
            if (pending_shorthand && (d->prop == BACKGROUND || d->prop == BACKGROUND_IMAGE ||
                                         d->prop == BACKGROUND_CLIP || d->prop == BACKGROUND_ORIGIN ||
                                         d->prop == BACKGROUND_SIZE ||
                                         d->prop == BACKGROUND_POSITION || d->prop == BACKGROUND_REPEAT)) {
                background_value parsed;
                if (!expanded || !parse_background_value(text, &parsed))
                    (void)parse_background_value("initial", &parsed);
                if (d->prop == BACKGROUND) {
                    r->color_kind = parsed.kind;
                    s->background = (uint32_t)parsed.color & UINT32_C(0xffffff);
                    s->background_transparency = (uint8_t)((uint32_t)parsed.color >> 24);
                    s->has_background = s->background_transparency != 255;
                } else if (d->prop == BACKGROUND_IMAGE) {
                    if (parsed.inherit_image && parent) s->gradient = parent->gradient;
                    else if (parsed.has_image) s->gradient = parsed.gradient;
                    else memset(&s->gradient, 0, sizeof s->gradient);
                } else if (d->prop == BACKGROUND_POSITION)
                    apply_tile(s, parent, d->prop, parsed.position_kind, parsed.position);
                else if (d->prop == BACKGROUND_SIZE)
                    apply_tile(s, parent, d->prop, parsed.size_kind, parsed.size);
                else if (d->prop == BACKGROUND_REPEAT)
                    s->background_repeat = parsed.repeat < 0 ? (parent ? parent->background_repeat : 0)
                                                             : (unsigned)parsed.repeat;
                else if (d->prop == BACKGROUND_ORIGIN)
                    s->background_origin = parsed.origin < 0 ? (parent ? parent->background_origin : SB_BACKGROUND_PADDING)
                                                             : (sb_background_clip)parsed.origin;
                else
                    s->background_clip = parsed.clip < 0 ? (parent ? parent->background_clip : SB_BACKGROUND_BORDER)
                                                         : (sb_background_clip)parsed.clip;
                continue;
            }
            if (d->prop == COLOR) {
                if (!expanded || eq_ascii(text, "inherit") || eq_ascii(text, "unset") || eq_ascii(text, "currentcolor"))
                    s->color = parent_color;
                else if (eq_ascii(text, "initial")) s->color = 0;
                else if (value(COLOR, text, &color)) s->color = (uint32_t)color;
                else s->color = parent_color;
            } else if (d->prop == BACKGROUND) {
                r->color_kind = COLOR_EXPLICIT;
                if (expanded && eq_ascii(text, "inherit")) r->color_kind = COLOR_INHERIT;
                else if (expanded && eq_ascii(text, "currentcolor")) r->color_kind = COLOR_CURRENT;
                else if (!expanded || eq_ascii(text, "initial") || eq_ascii(text, "unset") ||
                         !value(BACKGROUND, text, &color)) color = paint_color_value(0, 255);
                if (r->color_kind == COLOR_EXPLICIT) {
                    s->background = (uint32_t)color & UINT32_C(0xffffff);
                    s->background_transparency = (uint8_t)((uint32_t)color >> 24);
                    s->has_background = s->background_transparency != 255;
                }
            } else if (d->prop == BACKGROUND_IMAGE) {
                sb_gradient gradient; bool inherit = false, has_image = false;
                if (expanded) (void)parse_image_value(text, &gradient, &inherit, &has_image);
                if (inherit && parent) s->gradient = parent->gradient;
                else if (has_image) s->gradient = gradient;
                else memset(&s->gradient, 0, sizeof s->gradient);
            } else if (d->prop == BACKGROUND_POSITION || d->prop == BACKGROUND_SIZE) {
                int32_t pair[2];
                int kind = expanded ? tile_value(d->prop, text, pair) : TILE_INITIAL;
                apply_tile(s, parent, d->prop, kind, pair);
            } else if (d->prop == BACKGROUND_REPEAT) {
                if (!expanded || !value(BACKGROUND_REPEAT, text, &resolved_value)) resolved_value = 0;
                s->background_repeat = resolved_value < 0 ? (parent ? parent->background_repeat : 0)
                                                          : (unsigned)resolved_value;
            } else if (d->prop == BACKGROUND_ORIGIN) {
                if (!expanded || !value(BACKGROUND_ORIGIN, text, &resolved_value))
                    resolved_value = SB_BACKGROUND_PADDING;
                s->background_origin = resolved_value < 0 ? (parent ? parent->background_origin : SB_BACKGROUND_PADDING)
                                                          : (sb_background_clip)resolved_value;
            } else if (d->prop == BACKGROUND_CLIP) {
                if (!expanded || !value(BACKGROUND_CLIP, text, &resolved_value))
                    resolved_value = SB_BACKGROUND_BORDER;
                s->background_clip = resolved_value < 0 ? (parent ? parent->background_clip : SB_BACKGROUND_BORDER)
                                                        : (sb_background_clip)resolved_value;
            } else if (d->prop == DECORATION_LINE || d->prop == DECORATION_COLOR) {
                int line = 0, decoration_color = 0;
                color_kind kind = COLOR_CURRENT;
                bool inherit = expanded && eq_ascii(text, "inherit");
                if (inherit) {
                    line = -1;
                    kind = COLOR_INHERIT;
                } else if (pending_shorthand) {
                    if (expanded && !eq_ascii(text, "initial") && !eq_ascii(text, "unset") &&
                        !decoration_text_value(text, &line, &decoration_color, &kind)) {
                        line = 0; decoration_color = 0; kind = COLOR_CURRENT;
                    }
                } else if (d->prop == DECORATION_LINE) {
                    if (expanded && !eq_ascii(text, "initial") && !eq_ascii(text, "unset"))
                        (void)decoration_line_value(text, &line);
                } else if (expanded && !eq_ascii(text, "initial") && !eq_ascii(text, "unset") &&
                           !eq_ascii(text, "currentcolor") && value(DECORATION_COLOR, text, &decoration_color))
                    kind = COLOR_EXPLICIT;
                if (d->prop == DECORATION_LINE) resolved_value = line;
                else { resolved_value = decoration_color; r->color_kind = kind; }
            } else if (d->prop == POSITION) {
                if (expanded && eq_ascii(text, "inherit"))
                    resolved_value = parent ? parent->position : SB_STATIC;
                else if (!expanded || eq_ascii(text, "initial") || eq_ascii(text, "unset") ||
                         !value(POSITION, text, &resolved_value))
                    resolved_value = SB_STATIC;
            } else if (d->prop == VISIBILITY) {
                if (!expanded || !value(VISIBILITY, text, &resolved_value)) resolved_value = -1;
            } else if (d->prop == DISPLAY) {
                if (!expanded || !display_value(text, &resolved_value)) resolved_value = SB_INLINE;
            } else if (d->prop == GRID_AUTO_FLOW) {
                if (!expanded || !grid_flow_value(text, &resolved_value)) resolved_value = 0;
            } else if (grid_line_property(d->prop)) {
                int lines[4]; bool negatives[4];
                size_t limit = pending_shorthand == 2 ? 4 : 2;
                if (expanded && pending_shorthand && grid_line_parts(text, limit, lines, negatives)) {
                    int side = pending_shorthand == 2 ?
                        (d->prop == GRID_ROW_START ? 0 : d->prop == GRID_COLUMN_START ? 1 :
                         d->prop == GRID_ROW_END ? 2 : 3) :
                        (d->prop == GRID_ROW_END || d->prop == GRID_COLUMN_END);
                    resolved_value = lines[side]; resolved_negative = negatives[side];
                } else if (!expanded || pending_shorthand ||
                           !grid_line_value(text, &resolved_value, &resolved_negative, true)) {
                    resolved_value = 0; resolved_negative = false;
                }
            } else if (grid_template_property(d->prop) && pending_shorthand) {
                int32_t rows[2 * SB_GRID_COLUMNS], columns[2 * SB_GRID_COLUMNS];
                int row_count, column_count;
                if (!expanded || !grid_template_pair(text, rows, &row_count, columns, &column_count)) {
                    memset(pending_tracks, 0, sizeof pending_tracks);
                    resolved_value = 0;
                } else {
                    resolved_value = d->prop == GRID_ROWS ? row_count : column_count;
                    memcpy(pending_tracks, d->prop == GRID_ROWS ? rows : columns, sizeof pending_tracks);
                }
            } else if (grid_track_property(d->prop)) {
                if (!expanded || !(grid_template_property(d->prop)
                                  ? grid_template_value(text, pending_tracks, &resolved_value)
                                  : grid_auto_parse(text, pending_tracks, &resolved_value))) {
                    memset(pending_tracks, 0, sizeof pending_tracks);
                    resolved_value = 0;
                }
            } else if (d->prop == TEXT_INDENT) {
                if (!expanded || !indent_value(text, &resolved_value)) resolved_value = INDENT_INHERIT;
            } else if (typography_property(d->prop)) {
                if (!expanded || eq_ascii(text, "inherit") || eq_ascii(text, "unset"))
                    resolved_value = d->prop == FONT_SIZE ? parent_font : LINE_INHERIT;
                else if (eq_ascii(text, "initial"))
                    resolved_value = d->prop == FONT_SIZE ? INITIAL_FONT_SIZE : LINE_NORMAL;
                else if (pending_shorthand) {
                    int size, line;
                    if (!font_metrics_value(text, &size, &line))
                        resolved_value = d->prop == FONT_SIZE ? parent_font : LINE_INHERIT;
                    else resolved_value = d->prop == FONT_SIZE ? size : line;
                } else if (!value(d->prop, text, &resolved_value))
                    resolved_value = d->prop == FONT_SIZE ? parent_font : LINE_INHERIT;
            } else if (object_style_property(d->prop)) {
                if (expanded && eq_ascii(text, "inherit"))
                    resolved_value = d->prop == OBJECT_FIT ? (parent ? parent->object_fit : SB_FIT_FILL) :
                                     d->prop == OBJECT_X ? (parent ? parent->object_x : 0) :
                                                          (parent ? parent->object_y : 0);
                else if (!expanded || !(d->prop == OBJECT_FIT ? value(OBJECT_FIT, text, &resolved_value) :
                                                               pending_spacing_value(d->prop, text, pending_shorthand, &resolved_value)))
                    resolved_value = 0;
            } else if (border_longhand(d->prop)) {
                border_values parsed;
                if (expanded && parse_border(pending_shorthand, text, &parsed)) {
                    resolved_value = parsed.values[d->prop - BORDER];
                    if (d->prop >= BORDER_COLOR) r->color_kind = parsed.colors[d->prop - BORDER_COLOR];
                } else {
                    /* Invalid at computed-value time resets just the winning longhands. */
                    resolved_value = d->prop < BORDER_STYLE ? 3 : 0;
                    if (d->prop >= BORDER_COLOR) r->color_kind = COLOR_CURRENT;
                }
            } else if (box_style_property(d->prop)) {
                if (d->prop == BOX_SIZING && expanded && eq_ascii(text, "inherit"))
                    resolved_value = -1;
                else if (!expanded || !value(d->prop, text, &resolved_value))
                    resolved_value = 0;
            } else if (text_style_property(d->prop)) {
                if (d->prop == TEXT_ALIGN_LAST && pending_shorthand) {
                    int align;
                    if (!expanded || !value(TEXT_ALIGN, text, &align) || align == ALIGN_INHERIT)
                        resolved_value = -1;
                    else resolved_value = SB_ALIGN_AUTO;
                } else if (d->prop == OVERFLOW_WRAP && expanded && eq_ascii(text, "initial"))
                    resolved_value = 0;
                else if (d->prop == OVERFLOW_WRAP && expanded && eq_ascii(text, "unset"))
                    resolved_value = 2;
                else if (!expanded || !value(d->prop, text, &resolved_value))
                    resolved_value = d->prop == VERTICAL_ALIGN ? SB_VALIGN_BASELINE :
                                     d->prop == WHITESPACE ? SPACE_INHERIT :
                                     d->prop == OVERFLOW_WRAP ? 2 :
                                     d->prop == TEXT_ALIGN ? ALIGN_INHERIT : -1;
            } else if (d->prop == Z_INDEX) {
                if (!expanded || !z_index_value(text, &resolved_value, &resolved_z_kind)) {
                    resolved_value = 0;
                    resolved_z_kind = Z_AUTO;
                }
            } else if (d->prop == ORDER) {
                resolved_order_inherit = expanded && eq_ascii(text, "inherit");
                if (!resolved_order_inherit && (!expanded || !value(ORDER, text, &resolved_value)))
                    resolved_value = 0;
            } else if (alignment_property(d->prop) || flex_size_property(d->prop)) {
                if (!expanded || !(pending_shorthand
                                   ? pending_spacing_value(d->prop, text, pending_shorthand, &resolved_value)
                                   : value(d->prop, text, &resolved_value)))
                    (void)value(d->prop, "initial", &resolved_value);
            } else if (!expanded || !(pending_shorthand
                                      ? pending_spacing_value(d->prop, text, pending_shorthand, &resolved_value)
                                      : value(d->prop, text, &resolved_value)))
                resolved_value = inset_property(d->prop) ? INT_MIN : 0;
            if (!border_longhand(d->prop) && !sizing_property(d->prop) && !spacing_property(d->prop) &&
                !inset_property(d->prop) && !typography_property(d->prop) && !text_style_property(d->prop) && !box_style_property(d->prop) && !object_style_property(d->prop) && !grid_track_property(d->prop) &&
                !grid_line_property(d->prop) && !flex_flow_property(d->prop) && !flex_size_property(d->prop) && !alignment_property(d->prop) &&
                d->prop != DECORATION_LINE && d->prop != DECORATION_COLOR &&
                d->prop != DISPLAY && d->prop != POSITION && d->prop != VISIBILITY && d->prop != GRID_AUTO_FLOW && d->prop != ORDER && d->prop != Z_INDEX &&
                d->prop != ROW_GAP && d->prop != COLUMN_GAP) continue;
        }
        if (d->prop >= GRID_ROW_START && d->prop <= GRID_COLUMN_END) {
            unsigned bit = 1u << (d->prop - GRID_ROW_START);
            bool negative = resolved_value == INT_MIN ? parent && (parent->grid_negative & bit) : resolved_negative;
            if (negative) s->grid_negative |= bit;
            else s->grid_negative &= (uint8_t)~bit;
        }
        switch (d->prop) {
        case COLOR:
            s->color = d->color_kind == COLOR_CURRENT ? parent_color : (uint32_t)d->value;
            break;
        case BACKGROUND:
            s->background = (uint32_t)d->value & UINT32_C(0xffffff);
            s->background_transparency = (uint8_t)((uint32_t)d->value >> 24);
            s->has_background = s->background_transparency != 255;
            break;
        case BACKGROUND_IMAGE:
            if (d->value < 0 && parent) s->gradient = parent->gradient;
            else if (d->gradient) s->gradient = *d->gradient;
            else memset(&s->gradient, 0, sizeof s->gradient);
            break;
        case BACKGROUND_SIZE:
        case BACKGROUND_POSITION:
            apply_tile(s, parent, d->prop, d->value, d->pair);
            break;
        case BACKGROUND_REPEAT:
            s->background_repeat = d->value < 0 ? (parent ? parent->background_repeat : 0) : (unsigned)d->value;
            break;
        case BACKGROUND_ORIGIN:
            s->background_origin = d->value < 0 ? (parent ? parent->background_origin : SB_BACKGROUND_PADDING)
                                                 : (sb_background_clip)d->value;
            break;
        case BACKGROUND_CLIP:
            s->background_clip = d->value < 0 ? (parent ? parent->background_clip : SB_BACKGROUND_BORDER)
                                               : (sb_background_clip)d->value;
            break;
        case DISPLAY:
            if (resolved_value == DISPLAY_INHERIT) {
                if (!parent) resolved_value = SB_INLINE;
                else if (parent->grid)
                    resolved_value = parent->display == SB_INLINE_BLOCK ? DISPLAY_INLINE_GRID : DISPLAY_GRID;
                else if (parent->flex_row)
                    resolved_value = parent->display == SB_INLINE_BLOCK ? DISPLAY_INLINE_FLEX : DISPLAY_FLEX;
                else resolved_value = parent->flow_root ? DISPLAY_FLOW_ROOT : parent->display;
            }
            s->flex_row = resolved_value == DISPLAY_FLEX || resolved_value == DISPLAY_INLINE_FLEX;
            s->grid = resolved_value == DISPLAY_GRID || resolved_value == DISPLAY_INLINE_GRID;
            s->flow_root = resolved_value == DISPLAY_FLOW_ROOT;
            s->display = resolved_value == DISPLAY_INLINE_FLEX || resolved_value == DISPLAY_INLINE_GRID ?
                         SB_INLINE_BLOCK : s->flex_row || s->grid || s->flow_root ? SB_BLOCK : (sb_display)resolved_value;
            break;
        case ROW_GAP:
            s->row_gap_percent = box_percent(resolved_value) ||
                (resolved_value <= -SB_CALC_BASE && resolved_value != INT_MIN);
            s->row_gap = box_percent(resolved_value) ? resolved_value - BOX_PERCENT - BOX_PERCENT_OFFSET : resolved_value;
            break;
        case COLUMN_GAP:
            s->gap_percent = box_percent(resolved_value) ||
                (resolved_value <= -SB_CALC_BASE && resolved_value != INT_MIN);
            s->gap = box_percent(resolved_value) ? resolved_value - BOX_PERCENT - BOX_PERCENT_OFFSET : resolved_value;
            break;
        case GRID_COLUMNS:
            s->grid_count = resolved_value < 0 ? (parent ? parent->grid_count : 0) : (uint8_t)resolved_value;
            memcpy(s->grid_columns, resolved_value < 0 && parent ? parent->grid_columns :
                   d->has_pending ? pending_tracks : d->tracks, sizeof(s->grid_columns));
            memcpy(s->grid_column_min, resolved_value < 0 && parent ? parent->grid_column_min :
                   d->has_pending ? pending_tracks + SB_GRID_COLUMNS : d->tracks + SB_GRID_COLUMNS, sizeof(s->grid_column_min));
            break;
        case GRID_ROWS:
            s->grid_row_count = resolved_value < 0 ? (parent ? parent->grid_row_count : 0) : (uint8_t)resolved_value;
            memcpy(s->grid_rows, resolved_value < 0 && parent ? parent->grid_rows :
                   d->has_pending ? pending_tracks : d->tracks, sizeof(s->grid_rows));
            memcpy(s->grid_row_min, resolved_value < 0 && parent ? parent->grid_row_min :
                   d->has_pending ? pending_tracks + SB_GRID_COLUMNS : d->tracks + SB_GRID_COLUMNS, sizeof(s->grid_row_min));
            break;
        case GRID_AUTO_ROWS:
            s->grid_auto_row_count = resolved_value < 0 ? (parent ? parent->grid_auto_row_count : 0) : (uint8_t)resolved_value;
            memcpy(s->grid_auto_rows, resolved_value < 0 && parent ? parent->grid_auto_rows :
                   d->has_pending ? pending_tracks : d->tracks,
                   sizeof(s->grid_auto_rows));
            break;
        case GRID_AUTO_COLUMN:
            s->grid_auto_column_count = resolved_value < 0 ? (parent ? parent->grid_auto_column_count : 0) : (uint8_t)resolved_value;
            memcpy(s->grid_auto_columns, resolved_value < 0 && parent ? parent->grid_auto_columns :
                   d->has_pending ? pending_tracks : d->tracks,
                   sizeof(s->grid_auto_columns));
            break;
        case GRID_AUTO_FLOW:
            s->grid_column_flow = resolved_value < 0 ? (parent && parent->grid_column_flow) : (resolved_value & 1) != 0;
            s->grid_dense = resolved_value < 0 ? (parent && parent->grid_dense) : (resolved_value & 2) != 0;
            break;
        case GRID_ROW_START:
            s->grid_row_start = resolved_value == INT_MIN ? (parent ? parent->grid_row_start : 0) : resolved_value;
            break;
        case GRID_ROW_END:
            s->grid_row_end = resolved_value == INT_MIN ? (parent ? parent->grid_row_end : 0) : resolved_value;
            break;
        case GRID_COLUMN_START:
            s->grid_column_start = resolved_value == INT_MIN ? (parent ? parent->grid_column_start : 0) : resolved_value;
            break;
        case GRID_COLUMN_END:
            s->grid_column_end = resolved_value == INT_MIN ? (parent ? parent->grid_column_end : 0) : resolved_value;
            break;
        case FLEX_GROW:
            s->flex = resolved_value < 0 ? (parent ? parent->flex : 0) : resolved_value;
            break;
        case FLEX_SHRINK:
            s->flex_shrink = resolved_value < 0 ? (parent ? parent->flex_shrink : SB_FLEX_ONE) : resolved_value;
            break;
        case FLEX_BASIS:
            s->flex_basis = resolved_value == INT_MAX ? (parent ? parent->flex_basis : 0) : resolved_value;
            break;
        case ORDER:
            s->order = resolved_order_inherit ? (parent ? parent->order : 0) : resolved_value;
            break;
        case FLEX_DIRECTION: {
            int direction = resolved_value < 0 ? (parent ? (parent->flex_column ? 2 : 0) +
                                                        (parent->flex_reverse ? 1 : 0) : 0)
                                         : resolved_value;
            s->flex_column = direction >= 2;
            s->flex_reverse = (direction & 1) != 0;
            break;
        }
        case FLEX_WRAP: {
            int wrap = resolved_value < 0 ? (parent && parent->flex_wrap
                                           ? (parent->wrap_reverse ? FLOW_WRAP_REVERSE : FLOW_WRAP)
                                           : FLOW_NOWRAP) : resolved_value;
            s->flex_wrap = wrap != FLOW_NOWRAP;
            s->wrap_reverse = wrap == FLOW_WRAP_REVERSE;
            break;
        }
        case JUSTIFY_CONTENT:
            s->justify_content = resolved_value < 0 ? (parent ? parent->justify_content : SB_JUSTIFY_STRETCH)
                                                    : (sb_justify)resolved_value;
            break;
        case ALIGN_CONTENT:
            s->align_content = resolved_value < 0 ? (parent ? parent->align_content : SB_JUSTIFY_STRETCH)
                                                  : (sb_justify)resolved_value;
            break;
        case ALIGN_ITEMS:
            s->stretch_items = resolved_value < 0 ? parent && parent->stretch_items :
                                resolved_value == EXPLICIT_STRETCH;
            if (resolved_value == EXPLICIT_STRETCH) resolved_value = SB_ITEM_STRETCH;
            s->align_items = resolved_value < 0 ? (parent ? parent->align_items : SB_ITEM_STRETCH)
                                                : (sb_item_align)resolved_value;
            break;
        case ALIGN_SELF:
            s->stretch_self = resolved_value < 0 ? parent && parent->stretch_self :
                                resolved_value == EXPLICIT_STRETCH;
            if (resolved_value == EXPLICIT_STRETCH) resolved_value = SB_ITEM_STRETCH;
            s->align_self = resolved_value < 0 ? (parent ? parent->align_self : SB_ITEM_AUTO)
                                               : (sb_item_align)resolved_value;
            break;
        case JUSTIFY_ITEMS:
            s->stretch_columns = resolved_value < 0 ? parent && parent->stretch_columns :
                                   resolved_value == EXPLICIT_STRETCH;
            if (resolved_value == EXPLICIT_STRETCH) resolved_value = SB_ITEM_STRETCH;
            s->justify_items = resolved_value < 0 ? (parent ? parent->justify_items : SB_ITEM_STRETCH)
                                                  : (sb_item_align)resolved_value;
            break;
        case JUSTIFY_SELF:
            s->stretch_column_self = resolved_value < 0 ? parent && parent->stretch_column_self :
                                   resolved_value == EXPLICIT_STRETCH;
            if (resolved_value == EXPLICIT_STRETCH) resolved_value = SB_ITEM_STRETCH;
            s->justify_self = resolved_value < 0 ? (parent ? parent->justify_self : SB_ITEM_AUTO)
                                                 : (sb_item_align)resolved_value;
            break;
        case PADDING_TOP:
        case PADDING_RIGHT:
        case PADDING_BOTTOM:
        case PADDING_LEFT:
            s->padding[d->prop - PADDING_TOP] = resolved_value == SIZE_INHERIT
                ? (parent ? parent->padding[d->prop - PADDING_TOP] : 0) : resolved_value;
            break;
        case FONT_SIZE:
            s->font_size = computed_font(resolved_value, parent_font, root_font);
            break;
        case LINE_HEIGHT:
            *line_raw = resolved_value;
            break;
        case VISIBILITY:
            s->invisible = resolved_value < 0 ? (parent && parent->invisible) : resolved_value != 0;
            break;
        case WHITESPACE: {
            int space = resolved_value == SPACE_INHERIT ? parent_space : resolved_value;
            s->pre = space == SPACE_PRE;
            s->nowrap = space == SPACE_NOWRAP;
            s->pre_line = space == SPACE_PRE_LINE;
            break;
        }
        case OVERFLOW_WRAP:
            s->overflow_wrap = resolved_value == 2 ? parent_wrap : resolved_value != 0;
            break;
        case TEXT_ALIGN:
            s->text_align = resolved_value == ALIGN_INHERIT ? (parent ? parent->text_align : SB_ALIGN_LEFT)
                                                    : (sb_text_align)resolved_value;
            break;
        case VERTICAL_ALIGN: {
            int magnitude = resolved_value < 0 ? -resolved_value : resolved_value;
            if (resolved_value == -1) {
                unsigned inherited = parent ? parent->vertical_align : SB_VALIGN_BASELINE;
                s->vertical_align = inherited < SB_VALIGN_PX ? inherited : SB_VALIGN_INHERIT;
            } else if (magnitude >= LINE_PX) {
                int unit = magnitude & LINE_UNIT_MASK;
                s->vertical_align = unit == LINE_PX ? SB_VALIGN_PX : unit == LINE_PERCENT ? SB_VALIGN_PERCENT :
                                    unit == LINE_EM ? SB_VALIGN_EM : SB_VALIGN_REM;
                int hundredths = ((magnitude & LINE_VALUE_MASK) + 5) / 10;
                s->vertical_shift = resolved_value < 0 ? -hundredths : hundredths;
            } else s->vertical_align = (unsigned)resolved_value;
            break;
        }
        case TEXT_ALIGN_LAST:
            s->text_align_last = resolved_value < 0 ? (parent ? parent->text_align_last : SB_ALIGN_AUTO)
                                             : (sb_text_align)resolved_value;
            break;
        case TEXT_INDENT:
            *indent_raw = resolved_value;
            break;
        case WIDTH:
            s->fit_content_width = resolved_value == WIDTH_INHERIT ? parent && parent->fit_content_width : resolved_value == WIDTH_FIT_CONTENT;
            s->max_content_width = resolved_value == WIDTH_INHERIT ? parent && parent->max_content_width : resolved_value == WIDTH_MAX_CONTENT;
            s->min_content_width = resolved_value == WIDTH_INHERIT ? parent && parent->min_content_width : resolved_value == WIDTH_MIN_CONTENT;
            s->width = resolved_value == WIDTH_INHERIT ? (parent ? parent->width : 0) :
                       s->fit_content_width || s->max_content_width || s->min_content_width ? 0 : resolved_value;
            s->width_font = 0;
            if (resolved_value == WIDTH_INHERIT && parent && parent->width >= SB_WIDTH_CH &&
                parent->width < SB_WIDTH_CH + 0x10000000)
                s->width_font = parent->width_font ? parent->width_font : parent->font_size;
            break;
        case MIN_WIDTH:
            s->min_width = resolved_value == SIZE_INHERIT ? (parent ? parent->min_width : 0) : resolved_value;
            s->min_width_font = 0;
            if (resolved_value == SIZE_INHERIT && parent && parent->min_width >= SB_WIDTH_CH &&
                parent->min_width < SB_WIDTH_CH + 0x10000000)
                s->min_width_font = parent->min_width_font ? parent->min_width_font : parent->font_size;
            break;
        case MAX_WIDTH:
            s->max_width = resolved_value == SIZE_INHERIT ? (parent ? parent->max_width : 0) : resolved_value;
            break;
        case HEIGHT:
            s->height = resolved_value;
            break;
        case MIN_HEIGHT:
            s->min_height = resolved_value;
            break;
        case MAX_HEIGHT:
            s->max_height = resolved_value;
            break;
        case OVERFLOW:
            s->clip_overflow = resolved_value < 0 ? (parent && parent->clip_overflow) : resolved_value != 0;
            s->overflow_clip_only = resolved_value < 0 ? (parent && parent->overflow_clip_only) : resolved_value == 2;
            s->visible_overflow = !s->clip_overflow;
            break;
        case OBJECT_FIT:
            s->object_fit = (sb_fit)resolved_value;
            break;
        case OBJECT_X:
            s->object_x = resolved_value;
            break;
        case OBJECT_Y:
            s->object_y = resolved_value;
            break;
        case POSITION:
            s->position = (sb_position)resolved_value;
            break;
        case FLOAT:
            s->float_side = resolved_value < 0 ? (parent ? parent->float_side : SB_FLOAT_NONE) : (sb_float)resolved_value;
            break;
        case CLEAR:
            s->clear_side = resolved_value < 0 ? (parent ? parent->clear_side : SB_FLOAT_NONE) : (sb_float)resolved_value;
            break;
        case INSET_TOP:
        case INSET_RIGHT:
        case INSET_BOTTOM:
        case INSET_LEFT: {
            unsigned side = (unsigned)(d->prop - INSET_TOP);
            unsigned bit = 1u << side;
            s->inset_percent &= ~bit;
            if (resolved_value == INT_MIN) {
                s->inset_mask &= ~bit;
                s->inset[side] = 0;
            } else {
                s->inset_mask |= bit;
                if (signed_calc(resolved_value)) {
                    s->inset_percent |= bit;
                    s->inset[side] = resolved_value;
                } else if (inset_percent_tagged(resolved_value)) {
                    s->inset_percent |= bit;
                    s->inset[side] = resolved_value - INSET_PERCENT_TAG - INSET_PERCENT_OFFSET;
                } else s->inset[side] = resolved_value;
            }
            break;
        }
        case Z_INDEX:
            if (resolved_z_kind == Z_INHERIT) {
                s->z_index_set = parent && parent->z_index_set;
                s->z_index = s->z_index_set ? parent->z_index : 0;
            } else {
                s->z_index_set = resolved_z_kind == Z_NUMBER;
                s->z_index = s->z_index_set ? resolved_value : 0;
            }
            break;
        case MARGIN_TOP:
        case MARGIN_RIGHT:
        case MARGIN_BOTTOM:
        case MARGIN_LEFT: {
            int side = d->prop - MARGIN_TOP;
            unsigned bit = 1u << side;
            if (signed_calc(resolved_value)) {
                s->margin_percent |= bit;
                s->margin[side] = resolved_value;
            } else if (box_percent(resolved_value)) {
                s->margin_percent |= bit;
                s->margin[side] = resolved_value - BOX_PERCENT - BOX_PERCENT_OFFSET;
            } else {
                s->margin_percent &= ~bit;
                s->margin[side] = resolved_value;
            }
            break;
        }
        case ASPECT_RATIO:
            if (resolved_value == -1) {
                s->ratio_width = parent ? parent->ratio_width : 0;
                s->ratio_height = parent ? parent->ratio_height : 0;
                s->ratio_auto = parent && parent->ratio_auto;
            } else {
                s->ratio_auto = resolved_value < 0;
                int pair = s->ratio_auto ? -resolved_value : resolved_value;
                s->ratio_width = (uint16_t)(pair >> 16);
                s->ratio_height = (uint16_t)pair;
            }
            break;
        case BOX_SIZING:
            s->border_box = resolved_value < 0 ? (parent && parent->border_box) : resolved_value != 0;
            break;
        case BORDER: case BORDER_RIGHT_WIDTH: case BORDER_BOTTOM_WIDTH: case BORDER_LEFT_WIDTH: {
            unsigned side = (unsigned)(d->prop - BORDER);
            border_width[side] = resolved_value < 0 ? (parent ? sb_border_width(parent, side) : 3) : resolved_value;
            break;
        }
        case BORDER_STYLE: case BORDER_RIGHT_STYLE: case BORDER_BOTTOM_STYLE: case BORDER_LEFT_STYLE: {
            unsigned side = (unsigned)(d->prop - BORDER_STYLE);
            border_solid[side] = resolved_value < 0 ? (parent && (parent->border_solid & (1u << side))) : resolved_value;
            break;
        }
        case BORDER_COLOR: case BORDER_RIGHT_COLOR: case BORDER_BOTTOM_COLOR: case BORDER_LEFT_COLOR: {
            unsigned side = (unsigned)(d->prop - BORDER_COLOR);
            if (r->color_kind == COLOR_INHERIT) {
                if (!parent || (parent->border_current & (1u << side))) r->color_kind = COLOR_CURRENT;
                else s->border_colors[side] = sb_border_paint(parent, side);
            } else s->border_colors[side] = (uint32_t)resolved_value;
            break;
        }
        case DECORATION_LINE:
            s->decoration_line = resolved_value < 0 ? (parent ? parent->decoration_line : 0) : (uint8_t)resolved_value;
            break;
        case DECORATION_COLOR:
            if (r->color_kind == COLOR_INHERIT) {
                if (!parent || parent->decoration_current) r->color_kind = COLOR_CURRENT;
                else { s->decoration_color = parent->decoration_color; r->color_kind = COLOR_EXPLICIT; }
            } else s->decoration_color = (uint32_t)resolved_value;
            break;
        }
    }
    return 0;
}
/* Resolve only tagged relative box lengths, after font-size has cascaded. */
static int box_relative(int raw, int font, int root, int size) {
    if (raw < 0) return raw;
    int unit = raw & FONT_UNIT_MASK;
    if (unit != FONT_EM && unit != FONT_REM) return raw;
    int64_t result = ((int64_t)(raw & FONT_VALUE_MASK) *
                      (unit == FONT_REM ? root : font) + 50) / 100;
    if (result > INT_MAX) result = INT_MAX;
    return !result && size ? INT_MIN : (int)result;
}
static void computed_indent(sb_style *s, int raw, int root_font) {
    s->text_indent_calc = signed_calc(raw);
    if (s->text_indent_calc) {
        s->text_indent_percent = false;
        s->text_indent = raw;
        return;
    }
    int sign = raw < 0 ? -1 : 1;
    int magnitude = raw < 0 ? -raw : raw;
    s->text_indent_percent = (magnitude & INDENT_PERCENT) != 0;
    if (s->text_indent_percent) {
        s->text_indent = sign * (magnitude & ~INDENT_PERCENT);
        return;
    }
    int unit = magnitude & FONT_UNIT_MASK;
    if (unit == FONT_EM || unit == FONT_REM) {
        int64_t px = ((int64_t)(magnitude & FONT_VALUE_MASK) *
                      (unit == FONT_REM ? root_font : s->font_size) + 50) / 100;
        s->text_indent = sign * (int)px;
    } else
        s->text_indent = raw;
}

/* XML comments and CDATA boundaries can split even a single CSS token.
 * Collect the child text into one mutable stylesheet for this cascade. */
static char *style_text(sb_arena *a, const sb_document *doc, size_t first) {
    const sb_node *nodes = doc->nodes;
    if (!nodes[first].next && !nodes[first].tag)
        return sb_copy(a, nodes[first].text, strlen(nodes[first].text));
    size_t total = 0;
    for (size_t i = first; i; i = nodes[i].next) {
        if (nodes[i].tag) continue;
        size_t len = strlen(nodes[i].text);
        if (len >= SIZE_MAX - total) return NULL;
        total += len;
    }
    char *sheet = sb_alloc(a, total + 1);
    if (!sheet) return NULL;
    size_t offset = 0;
    for (size_t i = first; i; i = nodes[i].next) {
        if (nodes[i].tag) continue;
        size_t len = strlen(nodes[i].text);
        memcpy(sheet + offset, nodes[i].text, len);
        offset += len;
    }
    sheet[offset] = 0;
    return sheet;
}

static int prepare_selectors(sb_document *doc, rule *rules, sb_arena *scratch,
                             selector_state *state) {
    state->doc = doc;
    sb_view *view = scratch->view;
    sb_style_budget *budget = view->style_budget;
    rule *r;
    size_t i;
    unsigned char *structure = NULL;
    unsigned char *radio_missing = NULL;
    sb_css_position *positions = NULL;
    default_id *ids = NULL;
    size_t id_count = 0;
    int needs = 0;
    for (r = rules; r; r = r->next) needs |= selector_needs(&r->selector);
    if ((needs & NEED_DEFAULT) && doc->count) {
        unsigned char *defaults = sb_alloc(scratch, doc->count);
        if (!defaults) return -1;
        memset(defaults, 0, doc->count);
        size_t node = 0;
        do {
            if (budget && style_charge(view, budget)) return -1;
            const sb_node *n = &doc->nodes[node];
            if (default_submit(n)) {
                size_t form = 0;
                if (selector_form_owner(doc, n, scratch, view, budget, &ids, &id_count, &form)) return -1;
                if (form && form < doc->count && !(defaults[form] & 2)) {
                    defaults[node] |= 1;
                    defaults[form] |= 2;
                }
            }
            node = sb_next_node(doc, 0, node);
        } while (node);
        state->defaults = defaults;
    }
    if ((needs & (NEED_INDETERMINATE | NEED_VALIDITY)) && doc->count) {
        size_t radio_count = 0;
        for (size_t node = 0; node < doc->count; ++node) {
            if (budget && style_charge(view, budget)) return -1;
            const sb_node *n = &doc->nodes[node];
            if (n->tag && !strcmp(n->tag, "input") && n->type && eq_ascii(n->type, "radio")) ++radio_count;
        }
        if (radio_count > SIZE_MAX / sizeof(radio_entry))
            return sb_fail(view, "radio selector limit exceeded");
        if (radio_count) {
            unsigned char *indeterminate = sb_alloc(scratch, doc->count);
            if (needs & NEED_VALIDITY) radio_missing = sb_alloc(scratch, doc->count);
            radio_entry *radios = sb_alloc(scratch, radio_count * sizeof(*radios));
            radio_entry *work = sb_alloc(scratch, radio_count * sizeof(*work));
            if (!indeterminate || ((needs & NEED_VALIDITY) && !radio_missing) || !radios || !work) return -1;
            memset(indeterminate, 0, doc->count);
            if (radio_missing) memset(radio_missing, 0, doc->count);
            size_t count = 0;
            for (size_t node = 0; node < doc->count; ++node) {
                if (budget && style_charge(view, budget)) return -1;
                const sb_node *n = &doc->nodes[node];
                if (!n->tag || strcmp(n->tag, "input") || !n->type || !eq_ascii(n->type, "radio")) continue;
                const char *name = NULL;
                for (const sb_attr *a = n->attributes; a; a = a->next) {
                    if (budget && style_charge(view, budget)) return -1;
                    if (!strcmp(a->name, "name")) { name = a->value; break; }
                }
                if (!name || !*name) {
                    indeterminate[node] = !n->checked;
                    if (radio_missing) radio_missing[node] = n->required && !n->checked;
                    continue;
                }
                size_t form = 0;
                if (selector_form_owner(doc, n, scratch, view, budget, &ids, &id_count, &form)) return -1;
                radios[count++] = (radio_entry){name, node, form, n->checked, n->required};
            }
            for (size_t width = 1; width < count;) {
                for (size_t lo = 0; lo < count;) {
                    size_t mid = lo + (width < count - lo ? width : count - lo);
                    size_t hi = mid + (width < count - mid ? width : count - mid);
                    size_t left = lo, right = mid, target = lo;
                    while (left < mid || right < hi) {
                        int cmp = 0;
                        if (left < mid && right < hi &&
                            radio_compare(view, budget, &radios[left], &radios[right], &cmp)) return -1;
                        if (right == hi || (left < mid && cmp <= 0)) work[target++] = radios[left++];
                        else work[target++] = radios[right++];
                    }
                    lo = hi;
                }
                memcpy(radios, work, count * sizeof(*radios));
                if (width > count / 2) break;
                width *= 2;
            }
            for (size_t start = 0; start < count;) {
                size_t end = start + 1;
                bool checked = radios[start].checked;
                bool required = radios[start].required;
                while (end < count) {
                    int cmp;
                    if (radio_compare(view, budget, &radios[start], &radios[end], &cmp)) return -1;
                    if (cmp) break;
                    checked |= radios[end].checked;
                    required |= radios[end++].required;
                }
                if (!checked)
                    for (size_t i = start; i < end; ++i) {
                        indeterminate[radios[i].node] = 1;
                        if (radio_missing && required) radio_missing[radios[i].node] = 1;
                    }
                start = end;
            }
            state->indeterminate = indeterminate;
        }
    }
    if ((needs & NEED_VALIDITY) && doc->count) {
        unsigned char *validity = sb_alloc(scratch, doc->count);
        if (!validity) return -1;
        memset(validity, 0, doc->count);
        for (size_t node = 1; node < doc->count; ++node) {
            if (budget && style_charge(view, budget)) return -1;
            const char *tag = doc->nodes[node].tag;
            if (tag && (!strcmp(tag, "form") || !strcmp(tag, "fieldset"))) validity[node] = 1;
        }
        for (size_t node = 1; node < doc->count; ++node) {
            if (budget && style_charge(view, budget)) return -1;
            int result = validity_control(view, budget, state, radio_missing, node);
            if (result < 0) return -1;
            if (!result) continue;
            validity[node] = (unsigned char)result;
            if (result != 2) continue;
            size_t form = 0;
            if (selector_form_owner(doc, &doc->nodes[node], scratch, view, budget,
                                    &ids, &id_count, &form)) return -1;
            if (form && form < doc->count) validity[form] = 2;
            for (size_t parent = doc->nodes[node].parent; parent; parent = doc->nodes[parent].parent) {
                if (budget && style_charge(view, budget)) return -1;
                const char *tag = doc->nodes[parent].tag;
                if (tag && !strcmp(tag, "fieldset")) validity[parent] = 2;
            }
        }
        state->validity = validity;
    }
    if ((needs & NEED_STRUCTURE) && doc->count) {
        structure = sb_alloc(scratch, doc->count);
        if (!structure) return -1;
        memset(structure, 0, doc->count);
        structure[0] = STRUCT_FIRST | STRUCT_LAST;
        for (i = 0; i < doc->count; ++i) {
            if (budget && style_charge(view, budget)) return -1;
            size_t first = 0, last = 0;
            structure[i] |= STRUCT_EMPTY;
            for (size_t child = doc->nodes[i].first; child; child = doc->nodes[child].next) {
                if (budget && style_charge(view, budget)) return -1;
                const sb_node *c = &doc->nodes[child];
                if (c->tag) {
                    if (!first) first = child;
                    last = child;
                    structure[i] &= (unsigned char)~STRUCT_EMPTY;
                } else if (c->text && *c->text)
                    structure[i] &= (unsigned char)~STRUCT_EMPTY;
            }
            if (first) structure[first] |= STRUCT_FIRST;
            if (last) structure[last] |= STRUCT_LAST;
        }
    }
    if ((needs & NEED_POSITIONS) && doc->count) {
        positions = sb_css_positions(scratch, doc, !!(needs & NEED_TYPES), budget, style_charge);
        if (!positions) return -1;
    }
    state->structure = structure;
    state->positions = positions;
    if ((needs & NEED_FORWARD) && doc->count) {
        /* Both traversal buffers store 32-bit masks or sibling indices. */
        if (doc->count > UINT32_MAX || doc->count > SIZE_MAX / sizeof(uint32_t)) {
            sb_fail(view, "CSS selector complexity exceeded");
            return -1;
        }
        uint32_t *prefix = sb_alloc(scratch, doc->count * sizeof *prefix);
        uint32_t *ancestors = sb_alloc(scratch, doc->count * sizeof *ancestors);
        if (!prefix || !ancestors) return -1;
        for (r = rules; r; r = r->next) {
            if (prepare_lists(doc, &r->selector, scratch, prefix, ancestors,
                              view, budget, state)) return -1;
            if (r->selector.uses_siblings) {
                r->sibling_matches = match_bits(scratch, doc->count);
                if (!r->sibling_matches ||
                    forward_selector(doc, &r->selector, r->sibling_matches, prefix, ancestors,
                                     view, budget, state)) return -1;
            }
        }
    }
    return 0;
}

int sb_css_query(sb_document *doc, sb_arena *scratch, char *text,
                 const sb_selector_query *query, size_t *found) {
    size_t scope = query->scope;
    sb_query_mode mode = query->mode;
    sb_view *view = scratch->view;
    sb_style_budget *budget = view->style_budget;
    if (scope >= doc->count || !doc->nodes[scope].tag) return 0;
    selector selectors[SELECTOR_LIST];
    int count = parse_group(scratch, text, selectors, true);
    if (count <= 0) return count;
    rule *rules = NULL;
    for (int j = count; j-- > 0;) {
        rule *entry = sb_alloc(scratch, sizeof *entry);
        if (!entry) return -1;
        entry->selector = selectors[j];
        entry->next = rules;
        rules = entry;
    }
    selector_state state = {.scope = scope, .count = query->count, .changes = query->changes};
    for (size_t i = 0; i < query->count; ++i)
        if (query->changes[i].element >= doc->count) return 0;
    if (prepare_selectors(doc, rules, scratch, &state)) return -1;

    /* An element query can use ancestors outside its candidate subtree.
     * In closest() the original receiver remains :scope throughout. */
    *found = SIZE_MAX;
    if (query->match_count) *query->match_count = 0;
    size_t i = mode == SB_QUERY_DESCENDANTS ? doc->nodes[scope].first : scope;
    if (mode == SB_QUERY_DESCENDANTS && !i) return 1;
    for (;;) {
        if (budget && style_charge(view, budget)) return -1;
        if (doc->nodes[i].tag) {
            for (rule *r = rules; r; r = r->next) {
                int hit = matches(doc, i, r, view, budget, &state);
                if (hit < 0) return -1;
                if (hit) {
                    if (*found == SIZE_MAX) *found = i;
                    if (!query->match_count) return 1;
                    if (*query->match_count >= query->match_capacity) return -1;
                    query->matches[(*query->match_count)++] = i;
                    break; /* One result per element, even when several branches match. */
                }
            }
        }
        if (mode == SB_QUERY_MATCHES) break;
        if (mode == SB_QUERY_CLOSEST) {
            if (!i) break;
            i = doc->nodes[i].parent;
        } else {
            i = sb_next_node(doc, scope, i);
            if (!i) break;
        }
    }
    return 1;
}

static sb_display default_box_display(const char *tag) {
    static const char *const blocks[] = {
        "html",   "body", "div",   "p",          "h1",      "h2",         "h3",
        "h4",     "h5",   "h6",    "pre",        "ul",      "ol",         "li",
        "dl",     "dt",   "dd",    "main",       "article", "section",    "header",
        "footer", "nav",  "aside", "blockquote", "figure",  "figcaption", "form",
        "plaintext", "center", "address", "search", "legend", "hgroup",
        "dialog", "details", "summary"};
    for (size_t b = 0; b < sizeof(blocks) / sizeof(blocks[0]); ++b)
        if (!strcmp(tag, blocks[b])) return SB_BLOCK;
    return SB_INLINE;
}

static int open_attribute(sb_view *view, sb_style_budget *budget, const sb_node *n) {
    for (const sb_attr *a = n->attributes; a; a = a->next) {
        if (budget && style_charge(view, budget)) return -1;
        if (!strcmp(a->name, "open")) return 1;
    }
    return 0;
}

/* Approximate the closed details content slot until layout supports
 * content-visibility. Keep the source tree intact for selector queries. */
static int closed_details(sb_document *doc, const sb_node *n, sb_arena *scratch,
                          sb_style_budget *budget, unsigned char **skipped) {
    if (!n->first) return 0;
    if (!*skipped) {
        *skipped = sb_alloc(scratch, doc->count);
        if (!*skipped) return -1;
        memset(*skipped, 0, doc->count);
    }
    bool found = false;
    for (size_t i = n->first; i; i = doc->nodes[i].next) {
        if (budget && style_charge(doc->arena.view, budget)) return -1;
        const char *tag = doc->nodes[i].tag;
        if (!found && tag && !strcmp(tag, "summary")) found = true;
        else (*skipped)[i] = 1;
    }
    return 0;
}

/* An atomic fragment owns its command range until the outer line is
 * placed. An inline grid or flex box may own static blockified items,
 * but no atomic box can move an independently recorded layer. */
static int check_inline_contents(sb_document *doc, size_t root, sb_style_budget *budget) {
    sb_node *box = &doc->nodes[root];
    const sb_style *s = &box->style;
    for (size_t i = box->first; i; i = sb_next_node(doc, root, i)) {
        if (budget && style_charge(doc->arena.view, budget)) return -1;
        const sb_node *n = &doc->nodes[i];
        if (!n->tag) continue;
        const sb_style *c = &n->style;
        if (s->flex_row || s->grid) {
            if (c->display == SB_NONE) continue;
            /* A normal block inside a flex item moves with that item.
             * Keep floats and independent formatting contexts out. */
            bool inner_block = s->flex_row && n->parent != root && c->display == SB_BLOCK &&
                               doc->nodes[n->parent].style.display == SB_BLOCK &&
                               !c->float_side && !c->flow_root;
            /* A loaded image inside an ordinary grid item is emitted with
             * that item's commands. Direct replaced items still fall back. */
            if (s->grid && n->parent != root && !strcmp(n->tag, "img") && n->pixels &&
                c->position == SB_STATIC && !c->z_index_set && !c->float_side && !c->clear_side &&
                !c->grid && !c->flex_row && doc->nodes[n->parent].parent == root) continue;
            if ((inner_block || c->display == (n->parent == root ? SB_BLOCK : SB_INLINE)) &&
                !c->grid && !c->flex_row && c->position == SB_STATIC && !c->z_index_set &&
                !sb_control_node(n) && strcmp(n->tag, "img")) continue;
            box->style.display = SB_BLOCK;
            break;
        }
        /* A definite width also permits direct static blocks. The last
         * descendant line then supplies the outer baseline. */
        bool block = s->width && n->parent == root && c->display == SB_BLOCK &&
                     !c->grid && !c->flex_row && !c->float_side && !c->z_index_set;
        if ((!block && c->display != SB_INLINE) || c->position != SB_STATIC || sb_control_node(n) ||
            !strcmp(n->tag, "img") || !strcmp(n->tag, "wbr") ||
            (!s->width && (!strcmp(n->tag, "br") || c->font_size != s->font_size ||
             s->pre || s->pre_line || c->pre || c->pre_line || s->nowrap != c->nowrap))) {
            box->style.display = default_box_display(box->tag);
            break;
        }
    }
    return 0;
}

int sb_style_for_viewport(sb_document *doc, int width, int zoom) {
    sb_view *view = doc->arena.view;
    sb_style_budget *budget = view ? view->style_budget : NULL;
    sb_arena scratch = {.view = view};
    rule *rules = NULL, **tail = &rules, *r;
    size_t i, count = 0;
    int result = -1;
    selector_state state = {0};
    layer_registry layers = {0};
    doc->has_media = 0;
    doc->has_checked = 0;
    doc->has_validity = 0;
    doc->has_placeholder = 0;
    for (i = 0; i < doc->count; i++) {
        sb_node *n = &doc->nodes[i];
        char *sheet;
        if (n->tag && !strcmp(n->tag, "link") && n->sheet)
            sheet = sb_copy(&scratch, n->sheet, strlen(n->sheet));
        else if (n->tag && !strcmp(n->tag, "style") && n->first)
            sheet = style_text(&scratch, doc, n->first);
        else continue;
        if (parse_sheet(doc, &scratch, sheet, &tail, &count, &layers, width, zoom) < 0) goto done;
    }
    if (prepare_selectors(doc, rules, &scratch, &state)) goto done;
    unsigned char *skipped = NULL;
    bool uses_custom = false, check_inline = false, uses_revert = false;
    for (r = rules; r && !uses_revert; r = r->next)
        for (decl *d = r->decls; d; d = d->next) {
            const char *text = d->prop == -1 ? d->custom->value : d->has_pending ? d->pending : NULL;
            if (!text) continue;
            int found = revert_hint(view, budget, text);
            if (found < 0) goto done;
            if (found) { uses_revert = true; break; }
        }
    for (i = 0; i < doc->count && !uses_revert; ++i) if (doc->nodes[i].inline_css) {
        int found = revert_hint(view, budget, doc->nodes[i].inline_css);
        if (found < 0) goto done;
        if (found) uses_revert = true;
    }
    for (r = rules; r && !uses_custom; r = r->next)
        for (decl *d = r->decls; d; d = d->next)
            if (d->prop == -1 || d->has_pending) {
                uses_custom = true; break;
            }
    for (i = 0; i < doc->count && !uses_custom; ++i)
        if (doc->nodes[i].inline_css && (strstr(doc->nodes[i].inline_css, "--") ||
            contains_var(doc->nodes[i].inline_css))) uses_custom = true;
    /* A caller budget takes precedence. Without one, cap the new repeated
     * rollback scans across the whole restyle, not independently per node. */
    sb_style_budget rollback_budget = {.remaining = (size_t)SB_STYLE_POLL * LAYER_LIMIT * 16,
                                       .until_poll = SB_STYLE_POLL};
    sb_style_budget *rollback_work = uses_revert && !budget ? &rollback_budget : budget;
    custom_value **environments = NULL;
    if (uses_custom) {
        if (doc->count > SIZE_MAX / sizeof *environments) goto done;
        environments = sb_alloc(&scratch, doc->count * sizeof *environments);
        if (!environments) goto done;
    }
    for (i = 0; i < doc->count; i++) {
        sb_node *n = &doc->nodes[i];
        rank ranks[PROPERTIES] = {{0}};
        size_t order = 0;
        int line_raw = 0, indent_raw = INDENT_INHERIT;
        int border_width[4] = {3, 3, 3, 3}, border_solid[4] = {0};
        sb_style *s = &n->style;
        int parent_font = i ? doc->nodes[n->parent].style.font_size : INITIAL_FONT_SIZE;
        int root_font = i ? doc->nodes[0].style.font_size : INITIAL_FONT_SIZE;
        uint32_t parent_color = i ? doc->nodes[n->parent].style.color : 0;
        const sb_style *parent = i ? &doc->nodes[n->parent].style : NULL;
        custom_context custom = {.arena = &scratch, .view = view, .budget = uses_revert ? rollback_work : budget, .layers = &layers,
            .head = i && environments ? environments[n->parent] : NULL,
            .parent = i && environments ? environments[n->parent] : NULL};
        int parent_space = !parent ? SPACE_NORMAL : parent->pre ? SPACE_PRE :
                           parent->nowrap ? SPACE_NOWRAP : parent->pre_line ? SPACE_PRE_LINE : SPACE_NORMAL;
        bool parent_wrap = i && doc->nodes[n->parent].style.overflow_wrap;
        memset(s, 0, sizeof(*s));
        s->background_origin = SB_BACKGROUND_PADDING;
        apply_tile(s, NULL, BACKGROUND_POSITION, TILE_INITIAL, NULL);
        apply_tile(s, NULL, BACKGROUND_SIZE, TILE_INITIAL, NULL);
        s->display = SB_INLINE;
        s->font_size = INITIAL_FONT_SIZE;
        s->flex_shrink = SB_FLEX_ONE;
        s->justify_content = s->align_content = SB_JUSTIFY_STRETCH;
        s->align_self = SB_ITEM_AUTO;
        s->justify_self = SB_ITEM_AUTO;
        s->text_align_last = SB_ALIGN_AUTO;
        if (i) {
            s->invisible = parent->invisible;
            s->color = doc->nodes[n->parent].style.color;
            s->font_size = doc->nodes[n->parent].style.font_size;
            s->pre = doc->nodes[n->parent].style.pre;
            s->nowrap = doc->nodes[n->parent].style.nowrap;
            s->pre_line = doc->nodes[n->parent].style.pre_line;
            s->overflow_wrap = parent_wrap;
            s->text_align = parent->text_align;
            s->text_align_last = parent->text_align_last;
            s->text_indent = doc->nodes[n->parent].style.text_indent;
            s->text_indent_percent = doc->nodes[n->parent].style.text_indent_percent;
            s->text_indent_calc = doc->nodes[n->parent].style.text_indent_calc;
            s->line_kind = doc->nodes[n->parent].style.line_kind;
            s->line_height = doc->nodes[n->parent].style.line_height;
        }
        if (n->tag) {
            s->display = default_box_display(n->tag);
            sb_display default_display = s->display;
            if (!strcmp(n->tag, "h1") || !strcmp(n->tag, "h2"))
                s->font_size = 20;
            if (!strcmp(n->tag, "h3") || !strcmp(n->tag, "h4") || !strcmp(n->tag, "h5") ||
                !strcmp(n->tag, "h6"))
                s->font_size = 16;
            if (!strcmp(n->tag, "center")) {
                s->text_align = SB_ALIGN_CENTER;
                s->text_align_last = SB_ALIGN_AUTO;
            }
            if (n->hint_align) {
                s->text_align = (sb_text_align)(n->hint_align - 1);
                s->text_align_last = SB_ALIGN_AUTO;
            }
            if (!strcmp(n->tag, "pre") || !strcmp(n->tag, "textarea") || !strcmp(n->tag, "plaintext")) {
                s->pre = true;
                s->nowrap = s->pre_line = false;
            } else if (!strcmp(n->tag, "nobr")) {
                s->pre = s->pre_line = false;
                s->nowrap = true;
            }
            if (!strcmp(n->tag, "img")) {
                s->width = n->hint_width;
                s->height = n->hint_height;
            }
            if (!strcmp(n->tag, "a") && n->href) {
                s->color = 0x1459aa;
                s->decoration_line = SB_UNDERLINE;
            } else if (!strcmp(n->tag, "u") || !strcmp(n->tag, "ins"))
                s->decoration_line = SB_UNDERLINE;
            else if (!strcmp(n->tag, "s") || !strcmp(n->tag, "strike") || !strcmp(n->tag, "del"))
                s->decoration_line = SB_LINE_THROUGH;
            /* The HTML hidden state supplies a default that author display can override. */
            if (n->hidden || !strcmp(n->tag, "datalist")) s->display = SB_NONE;
            if (!strcmp(n->tag, "dialog") || !strcmp(n->tag, "details")) {
                int open = open_attribute(view, budget, n);
                if (open < 0) goto done;
                if (!open) {
                    if (!strcmp(n->tag, "dialog")) s->display = SB_NONE;
                    else if (closed_details(doc, n, &scratch, budget, &skipped)) goto done;
                }
            }
            decl *inline_decls = NULL;
            if (*n->inline_css) {
                char *copy = sb_copy(&scratch, n->inline_css, strlen(n->inline_css));
                int failed = 0;
                if (!copy) goto done;
                comments(copy);
                inline_decls = declarations(&scratch, copy, &failed);
                if (failed) goto done;
            }
            if (uses_custom) {
                if (uses_revert) {
                    if (custom_revert_for_node(&custom, doc, i, rules, inline_decls, &state)) goto done;
                } else {
                    size_t custom_order = 0;
                    for (r = rules; r; r = r->next) {
                        int matched = matches(doc, i, r, view, budget, &state);
                        if (matched < 0) goto done;
                        if (matched && custom_collect(&custom, r->decls, r->selector.specificity, r->layer, &custom_order)) goto done;
                    }
                    if (custom_collect(&custom, inline_decls, INT_MAX, LAYER_INLINE, &custom_order) || custom_compute(&custom)) goto done;
                }
            }
            const decl *selected[PROPERTIES];
            if (uses_revert && revert_winners(doc, i, rules, inline_decls, view, rollback_work, &state, &custom, selected)) goto done;
            for (r = rules; r; r = r->next) {
                int matched = matches(doc, i, r, view, budget, &state);
                if (matched < 0)
                    goto done;
                if (matched && apply(s, ranks, r->decls, r->selector.specificity, r->layer, &order,
                                     parent_font, root_font, parent_color, parent_space, parent_wrap, parent,
                                     &line_raw, &indent_raw, border_width, border_solid, view, budget, &custom, uses_revert ? selected : NULL))
                    goto done;
            }
            if (inline_decls) {
                if (apply(s, ranks, inline_decls, INT_MAX, LAYER_INLINE, &order, parent_font, root_font, parent_color,
                          parent_space, parent_wrap, parent,
                          &line_raw, &indent_raw, border_width, border_solid,
                          view, budget, &custom, uses_revert ? selected : NULL))
                    goto done;
            }
            if (ranks[BACKGROUND].color_kind == COLOR_INHERIT && i) {
                const sb_style *parent = &doc->nodes[n->parent].style;
                s->background = parent->background;
                s->background_transparency =
                    parent->has_background ? parent->background_transparency : 255;
                s->has_background = parent->has_background;
                s->background_current = parent->background_current;
            } else if (ranks[BACKGROUND].color_kind == COLOR_INHERIT) {
                s->background_transparency = 255;
                s->has_background = false;
            } else if (ranks[BACKGROUND].color_kind == COLOR_CURRENT)
                s->background_current = true;
            if (s->background_current) {
                s->background = s->color;
                s->background_transparency = 0;
                s->has_background = true;
            }
            for (unsigned side = 0; side < 4; ++side) {
                if (border_solid[side]) {
                    s->border_solid |= 1u << side;
                    s->border_widths[side] = (uint16_t)border_width[side];
                    if (border_width[side] > s->border) s->border = border_width[side];
                }
                if (!ranks[BORDER_COLOR + side].set || ranks[BORDER_COLOR + side].color_kind == COLOR_CURRENT) {
                    s->border_current |= 1u << side;
                    s->border_colors[side] = s->color;
                }
                if (s->border_widths[side] != s->border_widths[0] ||
                    s->border_colors[side] != s->border_colors[0]) s->border_sides = true;
            }
            s->border_color = s->border_colors[0] & UINT32_C(0xffffff);
            s->border_transparency = (uint8_t)(s->border_colors[0] >> 24);
            if (line_raw)
                computed_line(s, line_raw, i ? root_font : s->font_size);
            if (indent_raw != INDENT_INHERIT)
                computed_indent(s, indent_raw, i ? root_font : s->font_size);
            int box_root = i ? root_font : s->font_size;
            grid_relative(s->grid_columns, s->grid_count, s->font_size, box_root);
            grid_relative(s->grid_column_min, s->grid_count, s->font_size, box_root);
            grid_relative(s->grid_rows, s->grid_row_count, s->font_size, box_root);
            grid_relative(s->grid_row_min, s->grid_row_count, s->font_size, box_root);
            grid_relative(s->grid_auto_rows, s->grid_auto_row_count, s->font_size, box_root);
            grid_relative(s->grid_auto_rows + SB_GRID_COLUMNS, s->grid_auto_row_count, s->font_size, box_root);
            grid_relative(s->grid_auto_columns, s->grid_auto_column_count, s->font_size, box_root);
            grid_relative(s->grid_auto_columns + SB_GRID_COLUMNS, s->grid_auto_column_count, s->font_size, box_root);
            s->width = box_relative(s->width, s->font_size, box_root, 1);
            s->min_width = box_relative(s->min_width, s->font_size, box_root, 1);
            s->max_width = box_relative(s->max_width, s->font_size, box_root, 1);
            s->height = s->height == SIZE_INHERIT ? (parent ? parent->height : 0)
                : box_relative(s->height, s->font_size, box_root, 1);
            s->min_height = s->min_height == SIZE_INHERIT ? (parent ? parent->min_height : 0)
                : box_relative(s->min_height, s->font_size, box_root, 1);
            s->max_height = s->max_height == SIZE_INHERIT ? (parent ? parent->max_height : 0)
                : box_relative(s->max_height, s->font_size, box_root, 1);
            if (s->row_gap == INT_MIN && !s->row_gap_percent) {
                s->row_gap = parent ? parent->row_gap : 0;
                s->row_gap_percent = parent && parent->row_gap_percent;
            } else if (!s->row_gap_percent)
                s->row_gap = box_relative(s->row_gap, s->font_size, box_root, 0);
            if (s->gap == INT_MIN && !s->gap_percent) {
                s->gap = parent ? parent->gap : 0;
                s->gap_percent = parent && parent->gap_percent;
            } else if (!s->gap_percent)
                s->gap = box_relative(s->gap, s->font_size, box_root, 0);
            for (int side = 0; side < 4; ++side) {
                s->padding[side] = box_relative(s->padding[side], s->font_size, box_root, 0);
                int margin = s->margin[side];
                if (margin == INT_MIN + 1 && !(s->margin_percent & (1u << side))) {
                    s->margin[side] = parent ? parent->margin[side] : 0;
                    if (parent && (parent->margin_percent & (1u << side)))
                        s->margin_percent |= 1u << side;
                } else if (margin != SB_MARGIN_AUTO && !(s->margin_percent & (1u << side)))
                    s->margin[side] = margin < 0 ? -box_relative(-margin, s->font_size, box_root, 0)
                                                 : box_relative(margin, s->font_size, box_root, 0);
                unsigned inset_bit = 1u << side;
                if (s->inset_mask & inset_bit) {
                    int raw = s->inset[side];
                    if (raw == INT_MIN + 1 && !(s->inset_percent & inset_bit)) {
                        if (parent && (parent->inset_mask & inset_bit)) {
                            s->inset[side] = parent->inset[side];
                            if (parent->inset_percent & inset_bit) s->inset_percent |= inset_bit;
                        } else {
                            s->inset_mask &= ~inset_bit;
                            s->inset[side] = 0;
                        }
                    } else if (!(s->inset_percent & inset_bit))
                        s->inset[side] = raw < 0 ? -box_relative(-raw, s->font_size, box_root, 0)
                                                 : box_relative(raw, s->font_size, box_root, 0);
                }
            }
            if (s->display == SB_INLINE_BLOCK) {
                if (s->position != SB_STATIC || !strcmp(n->tag, "img") ||
                    !strcmp(n->tag, "br") || sb_control_node(n))
                    s->display = s->flex_row || s->grid ? SB_BLOCK : default_display;
                else if (n->first) check_inline = true;
            }
            if (s->position == SB_ABSOLUTE) s->float_side = SB_FLOAT_NONE;
            if ((s->float_side != SB_FLOAT_NONE || s->position == SB_ABSOLUTE ||
                 (i && (doc->nodes[n->parent].style.flex_row ||
                                                      doc->nodes[n->parent].style.grid))) &&
                s->display != SB_NONE)
                s->display = SB_BLOCK;
            if (!strcmp(n->tag, "head") || !strcmp(n->tag, "title") || !strcmp(n->tag, "style") ||
                !strcmp(n->tag, "script") || !strcmp(n->tag, "link") || !strcmp(n->tag, "meta") ||
                !strcmp(n->tag, "base") || !strcmp(n->tag, "option") ||
                (!strcmp(n->tag, "select") && !n->choice) ||
                (!strcmp(n->tag, "input") && !n->checkbox && !n->field && !n->button))
                s->display = SB_NONE;
        }
        s->decoration_current = !ranks[DECORATION_COLOR].set || ranks[DECORATION_COLOR].color_kind == COLOR_CURRENT;
        if (s->decoration_current)
            s->decoration_color = s->color;
        if (i && s->position != SB_ABSOLUTE) {
            const sb_style *p = &doc->nodes[n->parent].style;
            s->decorations = p->decorations;
            memcpy(s->decoration_colors, p->decoration_colors, sizeof s->decoration_colors);
        }
        static const uint8_t lines[] = {SB_UNDERLINE, SB_OVERLINE, SB_LINE_THROUGH};
        for (size_t line = 0; line < sizeof lines / sizeof lines[0]; ++line) {
            if (s->decoration_line & lines[line]) {
                s->decorations |= lines[line];
                s->decoration_colors[line] = s->decoration_color;
            }
        }
        if (skipped && skipped[i]) s->display = SB_NONE;
        if (environments) environments[i] = custom.head;
    }
    /* Check parents before children once display and position have been
     * computed. Stopping at a nested atomic box keeps the walk linear. */
    if (check_inline) for (i = 0; i < doc->count; ++i) {
        if (doc->nodes[i].style.display == SB_INLINE_BLOCK &&
            check_inline_contents(doc, i, budget)) goto done;
    }
    result = 0;
done:
    sb_release(&scratch);
    return result;
}

int sb_style_document(sb_document *doc) { return sb_style_for_viewport(doc, 0, 100); }
