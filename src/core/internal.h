#ifndef SB_INTERNAL_H
#define SB_INTERNAL_H
#include <srvr_browser/view.h>
#include <srvr_browser/accessibility.h>
#include <stdbool.h>
#include <limits.h>
#include <string.h>

#define SB_MARGIN_AUTO INT_MIN

typedef struct sb_chunk sb_chunk;
typedef struct { sb_view *view; sb_chunk *chunks; } sb_arena;
typedef enum { SB_FLOAT_NONE, SB_FLOAT_LEFT, SB_FLOAT_RIGHT, SB_FLOAT_BOTH } sb_float;
typedef enum { SB_INLINE, SB_BLOCK, SB_NONE, SB_INLINE_BLOCK } sb_display;
typedef enum { SB_BACKGROUND_BORDER, SB_BACKGROUND_PADDING, SB_BACKGROUND_CONTENT } sb_background_clip;
typedef enum { SB_FIT_FILL, SB_FIT_CONTAIN, SB_FIT_COVER, SB_FIT_NONE, SB_FIT_SCALE_DOWN } sb_fit;
typedef enum { SB_STATIC, SB_RELATIVE, SB_ABSOLUTE } sb_position;
typedef enum { SB_LINE_NORMAL, SB_LINE_NUMBER, SB_LINE_LENGTH } sb_line_kind;
typedef enum {
    SB_VALIGN_BASELINE, SB_VALIGN_TOP, SB_VALIGN_BOTTOM, SB_VALIGN_TEXT_TOP, SB_VALIGN_TEXT_BOTTOM, SB_VALIGN_MIDDLE,
    SB_VALIGN_PX, SB_VALIGN_PERCENT, SB_VALIGN_EM, SB_VALIGN_REM, SB_VALIGN_INHERIT
} sb_vertical_align;
typedef enum { SB_ALIGN_LEFT, SB_ALIGN_CENTER, SB_ALIGN_RIGHT, SB_ALIGN_AUTO } sb_text_align;
typedef enum {
    SB_JUSTIFY_START, SB_JUSTIFY_END, SB_JUSTIFY_CENTER,
    SB_JUSTIFY_BETWEEN, SB_JUSTIFY_AROUND, SB_JUSTIFY_EVENLY,
    SB_JUSTIFY_FLEX_START, SB_JUSTIFY_FLEX_END, SB_JUSTIFY_STRETCH,
    SB_JUSTIFY_LEFT, SB_JUSTIFY_RIGHT
} sb_justify;
typedef enum {
    SB_ITEM_STRETCH, SB_ITEM_START, SB_ITEM_END, SB_ITEM_CENTER, SB_ITEM_AUTO,
    SB_ITEM_FLEX_START, SB_ITEM_FLEX_END
} sb_item_align;
enum { SB_GRID_COLUMNS = 8, SB_GRID_ZERO = INT_MIN, SB_GRID_AUTO = INT_MIN + 1,
       SB_GRID_MIN_CONTENT = INT_MIN + 2, SB_GRID_MAX_CONTENT = INT_MIN + 3,
       SB_GRID_FIT = INT_MIN + 4,
       SB_GRID_FRACTION = -32768, SB_GRID_SCALE = 64000, SB_GRID_PERCENT = 0x40000000 };
/* Fixed fractional gaps use 1/4096 CSS pixels. This positive tag is
 * outside ordinary lengths, percentages, and em/rem tags. */
enum { SB_GAP_FRACTION = 0x50000000, SB_GAP_SCALE = 4096,
       SB_GAP_MAX = 32767 * SB_GAP_SCALE };
static inline bool sb_gap_fraction(int value) {
    return value >= SB_GAP_FRACTION && value <= SB_GAP_FRACTION + SB_GAP_MAX;
}
enum { SB_GRADIENT_STOPS = 12, SB_GRADIENT_NEGATIVE = 32768 };
enum { SB_FARTHEST_CORNER = INT_MIN, SB_CLOSEST_CORNER, SB_FARTHEST_SIDE, SB_CLOSEST_SIDE };
typedef struct {
    uint32_t colors[SB_GRADIENT_STOPS];
    /* Conic: signed thousandths of a degree, INT32_MIN for omitted.
     * Other: nonnegative px, SB_GRADIENT_NEGATIVE plus the magnitude for negative px,
     * -1 minus the percentage, INT16_MIN for omitted, or a signed calc tag. */
    int32_t positions[SB_GRADIENT_STOPS];
    uint16_t hints; /* Positions without colors, between two color stops. */
    /* Radial axes share the position encoding used for replaced content.
     * A size keyword in radius[0] determines both radii. */
    int32_t center[2], radius[2];
    uint8_t count;
    bool radial : 1, circle : 1, conic : 1;
    bool vertical : 1, repeating : 1, reverse : 1, corner : 1, translucent : 1;
    uint16_t angle; /* Non-axis directions, clockwise hundredths of a degree. */
} sb_gradient;
enum { SB_UNDERLINE = 1, SB_OVERLINE = 2, SB_LINE_THROUGH = 4 };
/* Widths in hundredths of the measured zero glyph advance, resolved at layout zoom. */
enum { SB_WIDTH_CH = 0x40000000 };
/* Mixed calc() sizes remain percentage-dependent. Store the signed
 * percentage in hundredths and the integral pixel offset in the low
 * 13 bits, below ordinary percentage tags and above both zero sentinels. */
enum { SB_CALC_BASE = 0x100000, SB_CALC_PERCENT = 100000, SB_CALC_PX = 4096, SB_SIGNED_CALC_PX = 1024 };
_Static_assert(SB_CALC_BASE + (2 * SB_CALC_PERCENT + 1) * (2 * SB_CALC_PX) < INT_MAX - 1,
               "mixed size must fit in a signed int");
/* Mixed signed values retain their percentage until layout or paint.
 * The result is in ten-thousandths of a pixel at the supplied scale. */
static inline int64_t sb_signed_calc_exact(int value, int64_t basis, int zoom) {
    int encoded = -(value + SB_CALC_BASE);
    int percent = encoded / (2 * SB_SIGNED_CALC_PX) - SB_CALC_PERCENT;
    int px = encoded % (2 * SB_SIGNED_CALC_PX) - SB_SIGNED_CALC_PX;
    return basis * percent + (int64_t)px * (zoom ? zoom : 100) * 100;
}
/* Flex factors are nonnegative fixed-point values with four decimals. */
enum { SB_FLEX_ONE = 10000, SB_FLEX_CONTENT = INT_MIN + 2 };
/* Tagged object-position length: a left/top or right/bottom origin plus
 * signed hundredths of a CSS pixel. Plain values remain percentage offsets. */
enum { SB_OBJECT_LENGTH_BASE = 0x20000000, SB_OBJECT_LENGTH_LIMIT = 3276700,
       SB_OBJECT_LENGTH_STRIDE = 2 * SB_OBJECT_LENGTH_LIMIT + 1 };
enum { SB_OBJECT_CALC_MAX = SB_CALC_BASE + (2 * SB_CALC_PERCENT + 1) * (2 * SB_SIGNED_CALC_PX) - 1 };
_Static_assert(SB_OBJECT_CALC_MAX < SB_OBJECT_LENGTH_BASE, "object-position tags must not overlap");
/* Negative mixed tags use the near edge; their positive counterparts use
 * the far edge and negate the enclosed offset at paint time. */
static inline bool sb_object_is_calc(int value) {
    return (value <= -SB_CALC_BASE && value >= -SB_OBJECT_CALC_MAX) ||
           (value >= SB_CALC_BASE && value <= SB_OBJECT_CALC_MAX);
}
static inline void sb_object_calc_parts(int value, int *position, int *pixels) {
    bool far_edge = value > 0;
    int encoded = (far_edge ? value : -value) - SB_CALC_BASE;
    int percentage = encoded / (2 * SB_SIGNED_CALC_PX) - SB_CALC_PERCENT;
    int px = encoded % (2 * SB_SIGNED_CALC_PX) - SB_SIGNED_CALC_PX;
    *position = far_edge ? 5000 - percentage : percentage - 5000;
    *pixels = (far_edge ? -px : px) * 100;
}
static inline bool sb_object_is_length(int value) {
    return value >= SB_OBJECT_LENGTH_BASE && value < SB_OBJECT_LENGTH_BASE + 2 * SB_OBJECT_LENGTH_STRIDE;
}
static inline int sb_object_length(int pixels, bool far_edge) {
    return SB_OBJECT_LENGTH_BASE + (far_edge ? SB_OBJECT_LENGTH_STRIDE : 0) + pixels + SB_OBJECT_LENGTH_LIMIT;
}
static inline int sb_object_length_pixels(int value) {
    return (value - SB_OBJECT_LENGTH_BASE) % SB_OBJECT_LENGTH_STRIDE - SB_OBJECT_LENGTH_LIMIT;
}
static inline bool sb_object_length_far(int value) {
    return value - SB_OBJECT_LENGTH_BASE >= SB_OBJECT_LENGTH_STRIDE;
}
enum { SB_TILE_REPEAT, SB_TILE_ONCE, SB_TILE_SPACE, SB_TILE_ROUND };
typedef struct {
    /* Pack the bounded layout enums to keep physical border data inline. */
    sb_display display : 3;
    sb_background_clip background_clip : 3, background_origin : 3;
    unsigned background_repeat : 4; /* Two bits per axis, horizontal first. */
    sb_fit object_fit : 4;
    sb_position position : 3;
    sb_float float_side : 3, clear_side : 3;
    sb_justify justify_content : 5, align_content : 5;
    sb_item_align align_items : 4, align_self : 4;
    sb_item_align justify_items : 4, justify_self : 4;
    unsigned stretch_columns : 1, stretch_column_self : 1;
    int32_t grid_columns[SB_GRID_COLUMNS]; /* auto, fr, integer px, fractional px, or tagged percent */
    int32_t grid_rows[SB_GRID_COLUMNS]; /* auto, fr, integer px, fractional px, or tagged percent */
    int32_t grid_column_min[SB_GRID_COLUMNS], grid_row_min[SB_GRID_COLUMNS]; /* 0 absent, zero, integer/fractional px, percent, or min-content */
    /* The second half holds the optional minimum of each implicit track. */
    int32_t grid_auto_rows[2 * SB_GRID_COLUMNS], grid_auto_columns[2 * SB_GRID_COLUMNS];
    int32_t grid_row_start, grid_row_end, grid_column_start, grid_column_end;
    int row_gap;
    int order;
    int gap, flex, flex_shrink; /* horizontal gap in CSS px or percent, fixed-point grow and shrink factors */
    int flex_basis; /* Width encoding, INT_MIN + 1 for zero percent, or SB_FLEX_CONTENT. */
    int font_size;
    int padding[4]; /* top, right, bottom, left; -1..-1000: percent, INT_MIN: 0% */
    int text_indent; /* Signed CSS pixels, whole percentage or signed calculation. */
    sb_line_kind line_kind : 2;
    sb_text_align text_align : 3, text_align_last : 3;
    unsigned vertical_align : 4; /* sb_vertical_align */
    signed int vertical_shift : 20; /* Hundredths of the specified unit. */
    int line_height; /* Thousandths of a multiplier or an unzoomed CSS pixel. */
    uint32_t color, background;
    sb_gradient gradient;
    int32_t background_position[2], background_size[2]; /* INT_MIN is an auto size. */
    uint32_t decoration_color, decoration_colors[3]; /* Originating underline, overline, strike colors. */
    /* 0 auto/unconstrained, positive px or tagged ch, INT_MIN zero.
     * Widths use -1..-1000 for whole percentages. Fractions use
     * -(1000 + hundredths of a percent). */
    int width, min_width, max_width;
    uint16_t width_font, min_width_font; /* Original font basis for inherited ch lengths. */
    /* 0 auto/none, INT_MIN zero px, positive px, -(1 + hundredths of a percent). */
    int height, min_height, max_height;
    uint16_t ratio_width, ratio_height; /* Reduced aspect-ratio, zero for auto. */
    int margin[4]; /* top, right, bottom, left, with SB_MARGIN_AUTO for auto */
    int border; /* Maximum width. Also the uniform width for host-constructed styles. */
    uint32_t border_color; /* Top edge RGB, or the uniform color. */
    uint16_t border_widths[4];
    uint32_t border_colors[4]; /* Clockwise, high byte is transparency. */
    uint8_t border_solid, border_current;
    bool border_sides;
    uint8_t inset_mask; /* One bit per side, clear for auto. */
    int inset[4]; /* top, right, bottom, left in signed CSS px or hundredths of a percent */
    int z_index;
    /* Each list is bounded by SB_GRID_COLUMNS (8). Keep four-bit counts
     * and side masks together so ratios do not enlarge every node. */
    uint8_t grid_count : 4, grid_row_count : 4, grid_auto_row_count : 4, grid_auto_column_count : 4;
    uint8_t margin_percent : 4, inset_percent : 4; /* Bit per side. */
    uint8_t decoration_line, decorations; /* Own lines and those propagated through this box. */
    uint8_t background_transparency; /* 255 - alpha; zero keeps solid fills opaque. */
    uint8_t border_transparency, grid_negative; /* line bits: row start/end, column start/end */
    int32_t object_x, object_y; /* Hundredths of a percentage point from 50%. */
    /* Keep per-node flags compact. Gradient positions retain full
     * calculated lengths without growing the common style record. */
    bool stretch_items : 1, stretch_self : 1; /* Explicit stretch differs from normal for grid ratios. */
    bool ratio_auto : 1; /* auto with a fallback ratio uses content-box dimensions. */
    bool invisible : 1; /* Inherited visibility:hidden preserves the box. */
    bool flex_row : 1, grid : 1, flow_root : 1, fit_content_width : 1, max_content_width : 1, min_content_width : 1;
    bool flex_column : 1, flex_reverse : 1, flex_wrap : 1, wrap_reverse : 1, grid_column_flow : 1, grid_dense : 1;
    bool gap_percent : 1, row_gap_percent : 1, text_indent_percent : 1, text_indent_calc : 1;
    bool has_background : 1, background_current : 1; /* Keep currentColor unresolved for inheritance. */
    bool pre : 1, nowrap : 1, pre_line : 1; /* Mutually exclusive. All clear means normal. */
    bool border_box : 1, overflow_wrap : 1, clip_overflow : 1, visible_overflow : 1, z_index_set : 1;
    bool overflow_clip_only : 1; /* overflow:clip is non-scrollable, unlike hidden. */
    bool decoration_current : 1; /* Preserve currentColor through explicit inheritance. */
} sb_style;

static inline int sb_border_width(const sb_style *s, unsigned side) {
    return s->border_sides ? s->border_widths[side] : s->border;
}
static inline uint32_t sb_border_paint(const sb_style *s, unsigned side) {
    return s->border_sides ? s->border_colors[side] :
           s->border_color | (uint32_t)s->border_transparency << 24;
}
static inline bool sb_paints_background(const sb_style *style) {
    return style->has_background || style->gradient.count;
}

enum { SB_FIELD_CAPACITY = 1025 };
typedef struct {
    char data[SB_FIELD_CAPACITY];
    size_t anchor, focus;
    bool dirty, user_edited;
    int min_length, max_length;
} sb_field;

enum { SB_OPTION_LIMIT = 32 };
typedef struct {
    const char *label, *value;
    bool disabled;
} sb_option;
typedef struct {
    size_t count, selected;
    sb_option options[SB_OPTION_LIMIT];
} sb_choice;

/* Source attributes retain their parsed values even when a control's live
 * state changes. For className mutations, the staged node supplies classes. */
typedef struct sb_attr {
    const char *name, *value;
    struct sb_attr *next;
} sb_attr;

/* Root is index zero. Child/sibling zero means none. Nodes in parent-first order.
 * Lowercase tag (NULL for text nodes). Optional link and resource attributes are nullable.
 * Text is on text nodes, including children of style and title elements. */
typedef struct {
    const char *tag, *text, *id, *classes, *inline_css;
    sb_attr *attributes;
    const char *href, *name, *src, *alt, *rel, *sheet;
    const char *type, *value, *label_for, *aria_label;
    const char *action, *method, *enctype, *button;
    size_t form;
    size_t labeled_control;
    int list_number;
    sb_field *field;
    sb_choice *choice;
    const char *option_label, *select_size;
    int image_width, image_height;
    int hint_width, hint_height; /* img attributes, encoded like CSS pixel lengths */
    uint32_t *pixels;
    size_t parent, first, last, next;
    size_t mutation_text_node; /* Stable detached text child when the value is empty. */
    uint8_t hint_align; /* 0 when absent, otherwise sb_text_align + 1. */
    bool form_override : 1, required : 1, novalidate : 1, readonly : 1;
    bool checkbox : 1, checked : 1, disabled : 1, hidden : 1, xml_attributes : 1;
    bool list_reversed : 1, has_list_number : 1, selected : 1, multiple : 1;
    bool mutation_classes : 1, classes_removed : 1, classes_appended : 1, mutation_text : 1;
    sb_style style;
} sb_node;
typedef struct {
    sb_arena arena;
    sb_node *nodes;
    size_t count, capacity;
    const char *title;
    int has_media, has_checked, has_validity, has_placeholder;
} sb_document;

/* Class writes do not alter descendants, link destinations or cached control
 * labels. Keep elements inside control subtrees outside this subset. */
static inline bool sb_class_update_target(const sb_document *doc, size_t index) {
    if (!doc || !index || index >= doc->count) return false;
    const sb_node *node = &doc->nodes[index];
    if (!node->tag || (strcmp(node->tag, "p") && strcmp(node->tag, "div") &&
                       strcmp(node->tag, "span") && strcmp(node->tag, "a"))) return false;
    size_t ancestor = node->parent, steps = 0;
    while (ancestor && ancestor < doc->count && steps++ < doc->count) {
        const char *tag = doc->nodes[ancestor].tag;
        if (tag && (!strcmp(tag, "button") || !strcmp(tag, "select") ||
                    !strcmp(tag, "option"))) return false;
        ancestor = doc->nodes[ancestor].parent;
    }
    return ancestor == 0;
}

/* Text writes reuse the original stable sole text child, including when it
 * has been detached by an earlier empty replacement. */
static inline bool sb_text_update_target(const sb_document *doc, size_t index) {
    if (!sb_class_update_target(doc, index)) return false;
    const sb_node *node = &doc->nodes[index];
    if (!strcmp(node->tag, "a")) return false; /* Text targets remain p/div/span. */
    size_t child = node->mutation_text_node ? node->mutation_text_node : node->first;
    return child && child < doc->count && !doc->nodes[child].tag &&
           doc->nodes[child].parent == index && !doc->nodes[child].next &&
           (node->first ? node->first == child && node->last == child : !node->last);
}

typedef enum { SB_FILL, SB_TEXT, SB_PUSH_CLIP, SB_POP_CLIP, SB_MARKER, SB_IMAGE, SB_CHECKBOX, SB_FIELD, SB_CHOICE, SB_BUTTON } sb_op;
static inline bool sb_control_op(sb_op op) {
    return op == SB_CHECKBOX || op == SB_FIELD || op == SB_CHOICE || op == SB_BUTTON;
}
static inline bool sb_control_node(const sb_node *node) {
    return node->checkbox || node->field || node->choice || node->button;
}
/* Borrow the committed value independently of submission eligibility. */
const char *sb_control_value(const sb_node *node);
int sb_form_invalid(const sb_view *v, size_t submitter);
/* Signed distances in 1/64 layout pixel from each integer box edge.
 * The logical rectangle remains the origin for interaction and scrolling. */
typedef struct { int8_t left, top, right, bottom; } sb_paint_edges;
typedef struct {
    sb_op op;
    int x, y, w, h; /* logical document coordinates, text uses top-of-line */
    uint32_t color;
    union {
        struct {
            union { int font_size, clip_inset; };
            const char *text;
        };
        /* Positioning area relative to the clipped gradient fill. */
        struct { int x, y, extra_w, extra_h; } gradient;
    };
    bool overflow_visible : 1; /* SB_PUSH_CLIP retains the ancestor clip. */
    bool fully_clipped : 1; /* text outside all visible pixels of the document */
    uint8_t transparency; /* SB_FILL only. Zero paints an opaque rectangle. */
    bool gradient_fill : 1; /* Read the gradient from the command's owning node. */
    uint8_t border_join; /* 1 for the top band, 2 for the bottom. */
    sb_paint_edges edges;
    size_t node, link;
    size_t text_offset; /* byte offset in plain_text, SIZE_MAX for generated labels */
} sb_command;
typedef struct sb_layer {
    size_t first, after, parent_clip, sequence, anchor;
    bool auto_z;
    int z;
    struct sb_layer *next;
} sb_layer;
typedef struct { int x, y, w, h; } sb_ax_box;
typedef struct {
    sb_ax_role role;
    const char *name;
} sb_ax_entry;
typedef struct {
    sb_arena arena;
    sb_ax_entry *entries;
    sb_ax_box *boxes;
    size_t *order;
    size_t count;
} sb_ax_index;
int sb_ax_geometry(const sb_view *v, sb_ax_box *boxes);
int sb_ax_names(const sb_view *v, const sb_ax_box *boxes, sb_ax_entry *entries, sb_arena *arena);

typedef struct {
    sb_arena arena;
    sb_ax_index ax;
    sb_command *commands;
    size_t count, capacity;
    sb_layer *layers;
    size_t *paint_order, paint_count;
    bool reordered;
    size_t *text_order, text_count;
    int width, height, zoom;
    size_t canvas_source; /* One-based node whose background paints the canvas. Zero means white. */
    int *target_y, *interactive_y;
    char *plain_text;
    size_t text_length;
    unsigned char *graphemes; /* Optional byte-indexed set of valid text boundaries. */
} sb_layout;

/* Item geometry and commands follow CSS order. Logical text still follows
 * the DOM, with a compact run index only for reordered pages. */
static inline size_t sb_text_limit(const sb_layout *layout) {
    return layout->text_order ? layout->text_count : layout->count;
}
static inline sb_command *sb_text_at(const sb_layout *layout, size_t index) {
    return &layout->commands[layout->text_order ? layout->text_order[index] : index];
}
/* Layer ordering is independent of the text index. */
static inline size_t sb_paint_limit(const sb_layout *layout) {
    return layout->paint_count ? layout->paint_count : layout->count;
}
static inline sb_command *sb_paint_at(const sb_layout *layout, size_t index) {
    return &layout->commands[layout->paint_order ? layout->paint_order[index] : index];
}

/* Only absolute pixel lengths pass through this conversion. Percentage
 * lengths resolve against the already scaled containing block. */
static inline int sb_scaled(const sb_layout *layout, int pixels) {
    if (pixels <= 0 || !layout->zoom || layout->zoom == 100) return pixels;
    int64_t result = ((int64_t)pixels * layout->zoom + 50) / 100;
    return result > INT_MAX ? INT_MAX : (int)result;
}
/* A non-owning reference to one committed document. Invalidate all
 * references before releasing document storage, even if a new document
 * uses the same node indices. The embedding layer owns each record. */
typedef struct sb_document_ref {
    sb_view *view;
    struct sb_document_ref *next, **link;
    bool busy;
} sb_document_ref;
void sb_document_attach(sb_view *view, sb_document_ref *ref);
void sb_document_detach(sb_document_ref *ref);

/* Optional renderer-owned allowance shared by every style pass of a
 * request. A view with no budget retains the ordinary local behavior. */
enum { SB_STYLE_POLL = 4096 };
typedef struct {
    size_t remaining, until_poll;
    bool (*cancelled)(void *);
    void *context;
} sb_style_budget;

struct sb_view {
    sb_document_ref *references;
    sb_limits limits;
    sb_style_budget *style_budget;
    size_t used, peak_used;
    const char *error;
    sb_measure_fn measure;
    void *context;
    /* Optional whole-run metrics for shaped text. -1/SIZE_MAX requests
     * ordinary prefix measurement. No native toolkit types cross this seam. */
    int (*x_height)(int size);
    int (*run_advance)(int size, const char *text, size_t bytes);
    size_t (*run_caret)(int size, const char *text, int x);
    int (*boundaries)(const char *text, size_t length, unsigned char *boundaries);
    sb_document doc;
    sb_arena replacements;
    sb_layout layout;
    uint64_t parses; /* Successful commits, also the document generation. */
    unsigned reflows;
    size_t focused, pressed_button;
    sb_event_fn event_fn;
    void *event_context;
    const sb_event *current_event; /* Borrowed only during the observer call. */
    bool dispatching;
    bool composing;
    sb_field preview;
    int field_scroll;
    size_t anchor, focus;
};

typedef struct {
    sb_arena scratch;
    sb_layout previous;
    sb_node *old_nodes;
    size_t target;
    size_t old_anchor, old_focus;
    size_t old_selected;
    bool choice, old_checked, old_has_checked, old_has_validity, old_has_placeholder, clear_selection, active;
} sb_control_transaction;

int sb_checkbox_begin(sb_view *view, size_t target, sb_control_transaction *transaction);
int sb_choice_begin(sb_view *view, size_t target, size_t selected, sb_control_transaction *transaction);
int sb_field_begin(sb_view *view, sb_field *candidate, sb_control_transaction *transaction);
void sb_control_end(sb_view *view, sb_control_transaction *transaction, bool commit);

/* All allocation is zeroed, naturally aligned and released with the arena.
 * NULL on failure, view->error set. Strings are terminated by sb_copy. */
void *sb_alloc(sb_arena *arena, size_t bytes);
char *sb_copy(sb_arena *arena, const char *bytes, size_t length);
void sb_release(sb_arena *arena);
int sb_fail(sb_view *view, const char *static_message); /* returns -1 */
sb_node *sb_add_node(sb_document *doc, size_t parent, const char *tag);
sb_command *sb_emit(sb_layout *layout, sb_op op);
int sb_parse_xhtml(sb_document *doc, const unsigned char *bytes, size_t length);
int sb_parse(sb_document *doc, const unsigned char *bytes, size_t length);
/* Node zero is html. A subtree's descendants are not necessarily adjacent
 * in storage (head and body are allocated before head's children). */
static inline size_t sb_next_node(const sb_document *doc, size_t root, size_t node) {
    if (doc->nodes[node].first) return doc->nodes[node].first;
    while (node != root && !doc->nodes[node].next) node = doc->nodes[node].parent;
    return node == root ? 0 : doc->nodes[node].next;
}

typedef enum {
    SB_QUERY_DOCUMENT, SB_QUERY_DESCENDANTS, SB_QUERY_MATCHES, SB_QUERY_CLOSEST
} sb_query_mode;
typedef struct {
    size_t element;
    const char *classes, *text;
    bool classes_removed, classes_appended, class_order_set;
} sb_document_change;
typedef struct {
    sb_query_mode mode;
    size_t scope, count;
    const sb_document_change *changes;
    size_t *matches, match_capacity, *match_count; /* Optional static result collection. */
} sb_selector_query;
/* Use an isolated scratch arena with its own allowance. The selector text
 * is writable. An optional match_count collects each matching node once into
 * matches, in tree order, up to match_capacity. Return 1 on success (SIZE_MAX
 * for no match), 0 for invalid syntax and -1 for resource failure or interruption. */
int sb_css_query(sb_document *doc, sb_arena *scratch, char *text,
                 const sb_selector_query *query, size_t *found);

bool sb_document_value_invalid(const sb_document *doc, size_t target);
int sb_style_document(sb_document *doc);
int sb_style_for_viewport(sb_document *doc, int width, int zoom);
int sb_build_layout(sb_layout *layout, const sb_document *doc);
int sb_order_layers(sb_layout *layout);
int sb_index_interactions(sb_layout *layout, const sb_document *doc);
/* Bounded single-line display label. Output may alias input; capacity <= 1025. */
int sb_ellipsize(const char *text, char *out, size_t capacity, int size, int width,
                 sb_measure_fn measure, void *context,
                 int (*boundaries)(const char *, size_t, unsigned char *));
int sb_text_advance(const sb_view *view, const sb_command *cmd, size_t bytes);
size_t sb_run_caret(const sb_view *v, const sb_command *c, int64_t x);
int sb_field_geometry(const sb_view *v, const sb_command *box, sb_command *run,
                      int *anchor_x, int *focus_x);
void sb_field_scroll(sb_view *v);
void sb_field_input(sb_view *v);
void sb_change_focus(sb_view *v, size_t target);
int sb_decode_bmp(sb_document *doc, sb_node *node, const unsigned char *data, size_t length);
int sb_commit_document(sb_view *view, sb_document *doc, int width);
int sb_document_update_many(sb_view *view, const sb_document_change *changes, size_t count);
int sb_document_update(sb_view *view, size_t element, const char *classes, const char *text);
#endif
