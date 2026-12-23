#ifndef SRVR_BROWSER_VIEW_H
#define SRVR_BROWSER_VIEW_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sb_view sb_view;
typedef struct {
    size_t input_bytes, nodes, depth, rules, commands, memory_bytes;
} sb_limits;
typedef struct {
    int width, ascent, descent;
} sb_metrics;
/* Measure a UTF-8 run at its zoomed logical font size (4..288px).
 * Empty runs return font metrics. */
typedef sb_metrics (*sb_measure_fn)(void *context, int size, const char *text);

sb_limits sb_default_limits(void);
/* NULL limits use the defaults. The measurement context is borrowed until destruction. */
sb_view *sb_view_create(sb_measure_fn measure, void *context, const sb_limits *limits);
void sb_view_destroy(sb_view *view);
/* Return zero on success, -1 on error. Input is borrowed only for this call.
 * A failed load or reflow preserves the previous document and geometry. */
int sb_view_load_html(sb_view *view, const void *bytes, size_t length);
/* Explicit static XHTML subset in UTF-8. No external DTDs or resources
 * are loaded. The HTML loader keeps its usual error recovery rules. */
int sb_view_load_xhtml(sb_view *view, const void *bytes, size_t length);
int sb_view_layout(sb_view *view, int width);
int sb_view_height(const sb_view *view);
/* Page zoom is independent of the host canvas density. Changing the
 * percentage (50..300, default 100) reflows a laid-out view at its current
 * width. Returns 0 on success, -1 with the old layout intact on failure. */
int sb_view_set_zoom(sb_view *view, int percent);
int sb_view_zoom(const sb_view *view);

/* A link is a view-local handle valid until the next successful load. Zero
 * means no link. Document coordinates are logical pixels before scrolling. */
size_t sb_view_link_at(const sb_view *view, int x, int y);
int sb_view_link_y(const sb_view *view, size_t link); /* first visible run, or -1 */
size_t sb_view_focused_link(const sb_view *view);
size_t sb_view_focus_next(sb_view *view, int reverse); /* links and controls, wraps */
int sb_view_focus_link(sb_view *view, size_t link); /* zero clears, -1 on error */
/* Borrowed destination, or NULL for an invalid link. The host accepts or
 * rejects a request. Reading a destination never fetches data or changes state. */
const char *sb_view_link_href(const sb_view *view, size_t link);
/* Interactive element handles are local to the currently committed page.
 * Hit testing returns a link, a control, an associated label or zero. A
 * label delegates focus to its control. Only enabled controls participate. */
size_t sb_view_target_at(const sb_view *view, int x, int y);
size_t sb_view_focused(const sb_view *view);
int sb_view_focus(sb_view *view, size_t target); /* zero clears focus */
int sb_view_focus_y(const sb_view *view, size_t target);
int sb_view_checked(const sb_view *view, size_t target); /* -1 unless a checkbox */

/* Document coordinates of a visible form control, including a
 * disabled control. The box is measured before clipping. Returns -1 on error. */
int sb_view_control_box(const sb_view *view, size_t target, int *x, int *y, int *width, int *height);

/* A submit button's display caption, or NULL for other elements. The default
 * button is the first submitter in a field's form. Zero means unavailable. */
const char *sb_view_button_label(const sb_view *view, size_t target);
size_t sb_view_default_button(const sb_view *view, size_t field);
/* Visual feedback only. Zero clears. Returns -1 for an invalid button. */
int sb_view_press_button(sb_view *view, size_t target);

/* Supported text fields, checkboxes and single-selects. Disabled controls and inputs with
 * readonly may be required but cannot be missing. Other targets return zero. */
int sb_view_required(const sb_view *view, size_t target);
int sb_view_value_missing(const sb_view *view, size_t target);
/* Length constraints apply after a user edit, including an accessibility edit.
 * They count UTF-16 code units. Empty values are exempt from minlength.
 * Editing remains possible up to the field storage limit. */
int sb_view_value_too_short(const sb_view *view, size_t target);
int sb_view_value_too_long(const sb_view *view, size_t target);

/* Encode the current form for the given submitter, without validating,
 * dispatching events or performing I/O. Action is borrowed until document replacement.
 * Length excludes NUL. Pass NULL and zero to query the required length.
 * Return zero on success or -1 on failure, leaving output bytes untouched. */
typedef struct {
    const char *action;
    int post;
    size_t length;
} sb_form_data;
int sb_view_encode_form(const sb_view *view, size_t submitter, sb_form_data *data,
                        char *out, size_t capacity);

/* Single-choice select. Option indices start at zero. Count and selected
 * index return SIZE_MAX for other elements. A select without a selection
 * also reports SIZE_MAX as its index. Labels and values are borrowed until
 * the next successful load. Invalid options return NULL or -1. */
size_t sb_view_option_count(const sb_view *view, size_t target);
size_t sb_view_selected_index(const sb_view *view, size_t target);
const char *sb_view_option_label(const sb_view *view, size_t target, size_t index);
const char *sb_view_option_value(const sb_view *view, size_t target, size_t index);
int sb_view_option_disabled(const sb_view *view, size_t target, size_t index);
/* Commit an enabled option on a visible, enabled select. Return zero on
 * success, -1 on error. Only a changed index emits input and change. */
int sb_view_choose(sb_view *view, size_t target, size_t index);

/* Single-line text controls have independent UTF-8 selections and values.
 * Value is borrowed until the next edit or load, NULL for other controls.
 * Selection offsets count bytes and must fall on grapheme boundaries.
 * Mutations operate on the focused control,
 * return zero on success and -1 on invalid input, focus or capacity failure.
 * Insert replaces the selection, strips CR/LF and accepts at most 1024 bytes
 * in the resulting value. Editing emits input, leaving a dirty field emits change. */
typedef enum {
    SB_FIELD_LEFT, SB_FIELD_RIGHT, SB_FIELD_HOME, SB_FIELD_END,
    SB_FIELD_BACKSPACE, SB_FIELD_DELETE
} sb_field_action;
const char *sb_view_field_value(const sb_view *view, size_t target);
/* True for a single-line field with readonly, including a disabled one.
 * An enabled read-only field permits focus, selection and movement. Insert,
 * deletion and a nonempty preedit fail with -1 and leave its text intact. */
int sb_view_field_readonly(const sb_view *view, size_t target);
/* Parsed bounds on text fields. Return -1 for absent or invalid bounds and
 * non-fields. Values above INT_MAX saturate at INT_MAX. */
int sb_view_field_min_length(const sb_view *view, size_t target);
int sb_view_field_max_length(const sb_view *view, size_t target);
int sb_view_field_selection(const sb_view *view, size_t target, size_t *anchor, size_t *focus);
int sb_view_field_select(sb_view *view, size_t anchor, size_t focus);
int sb_view_field_insert(sb_view *view, const char *text);
int sb_view_field_edit(sb_view *view, sb_field_action action, int extend);
/* Preview an uncommitted replacement at the current selection. Empty or
 * NULL cancels. A preview never changes the value or fires an input event. */
int sb_view_field_preedit(sb_view *view, const char *text);
/* Focus the field at target and place a caret at document x. Extending a
 * selection requires the target to have focus already. */
int sb_view_field_point(sb_view *view, size_t target, int x, int extend);
/* Insertion point and line height in document coordinates for host text services. */
int sb_view_field_cursor(const sb_view *view, int *x, int *y, int *height);
/* Document-space bounds of a UTF-8 byte range with scalar boundaries, clipped
 * to the field interior and ancestor clips. An empty range has the zoomed
 * painted caret width. A clipped range returns zeros; a hidden or fully clipped
 * field, invalid range or active composition on the target returns -1. Disabled
 * fields are valid. Does not change focus, selection or value. */
int sb_view_field_range_rect(const sb_view *view, size_t target, size_t start, size_t end,
                             int *x, int *y, int *w, int *h);

/* One observer per view. Called synchronously on the view's owner thread.
 * During a callback use only read-only view accessors. Do not re-enter the
 * host, mutate or destroy the view. Event data is borrowed for one call.
 * The root html element has current_target zero. */
typedef enum { SB_CLICK, SB_INPUT, SB_CHANGE, SB_SUBMIT, SB_INVALID } sb_event_type;
typedef enum { SB_CAPTURE, SB_AT_TARGET, SB_BUBBLE } sb_event_phase;
typedef struct {
    sb_event_type type;
    sb_event_phase phase;
    size_t target, current_target;
    int cancelable, default_prevented;
    size_t submitter; /* SB_SUBMIT only */
} sb_event;
enum { SB_PREVENT_DEFAULT = 1, SB_STOP_PROPAGATION = 2 };
typedef unsigned (*sb_event_fn)(void *context, const sb_view *view, const sb_event *event);
void sb_view_set_event_handler(sb_view *view, sb_event_fn handler, void *context);
const char *sb_view_element_id(const sb_view *view, size_t node);
const char *sb_view_element_tag(const sb_view *view, size_t node);
enum { SB_HANDLED = 0, SB_FOLLOW_LINK = 1, SB_OPEN_PICKER = 2, SB_SUBMIT_FORM = 3,
       SB_INVALID_FORM = 4 };
size_t sb_view_submitter(const sb_view *view, size_t target); /* button or associated label, else zero */
/* Return a host action above or -1 for an invalid target. A cancelled
 * activation returns SB_HANDLED. For SB_SUBMIT_FORM, resolve a possible
 * label with sb_view_submitter and encode the accepted button's form.
 * SB_INVALID is cancelable and does not bubble. Cancellation suppresses
 * reporting for that control. An invalid form still blocks submission.
 * For SB_INVALID_FORM, query missing, too short or too long on sb_view_focused().
 * Zero focus means no invalid target could take focus. */
int sb_view_activate(sb_view *view, size_t target);

/* Resolve a local "#fragment" to logical document y, or -1 for no target. */
int sb_view_fragment_y(const sb_view *view, const char *href);

/* Text and selection use UTF-8 byte offsets in the current layout. Borrowed
 * strings expire on reflow or load. Soft wrapping leaves the text intact. */
const char *sb_view_text(const sb_view *view);
/* Either direction is valid. Equal offsets clear the selection. Returns -1
 * for an out-of-bounds offset or a split grapheme. The default uses Unicode
 * 16 extended grapheme clusters. Native providers may supply their own
 * boundaries. Returns 0 on success. */
int sb_view_select(sb_view *view, size_t anchor, size_t focus);
/* A borrowed slice, not NUL terminated. NULL for an empty selection. */
const char *sb_view_selection(const sb_view *view, size_t *length);
/* Nearest caret in document coordinates, or SIZE_MAX if no text is visible. */
size_t sb_view_caret_at(const sb_view *view, int x, int y);
/* Logical top of the text run at a byte offset, or -1 for absent or fully clipped text. */
int sb_view_text_y(const sb_view *view, size_t offset);
/* Snapshot a reading position before reflow or leaving a page. Restore on
 * the same content after layout, then clamp to the host viewport. */
typedef struct {
    int offset, width, height, zoom, line_y;
    size_t text_offset;
    /* Source-relative anchor, for the same HTML after responsive restyling.
     * Zero source_node means unavailable; text_offset remains the fallback. */
    size_t source_node, source_offset;
} sb_scroll_position;
sb_scroll_position sb_view_capture_scroll(const sb_view *view, int offset);
int sb_view_restore_scroll(const sb_view *view, sb_scroll_position position);
int sb_view_selection_y(const sb_view *view); /* first visible selected run, or -1 */
/* Search with wraparound and ASCII case folding. Fully clipped runs remain
 * in the logical text but cannot match. Returns 1 and selects the match,
 * or 0 on a miss, keeping any existing selection. */
enum { SB_FIND_REVERSE = 1, SB_FIND_MATCH_CASE = 2 };
int sb_view_find(sb_view *view, const char *query, int flags);

/* Borrowed until the next successful load (title) or operation (error). */
const char *sb_view_title(const sb_view *view);
const char *sb_view_error(const sb_view *view);

#ifdef __cplusplus
}
#endif
#endif
