#ifndef SRVR_BROWSER_ACCESSIBILITY_H
#define SRVR_BROWSER_ACCESSIBILITY_H
#include <srvr_browser/view.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A document with a flat list of semantic children in reading order.
 * Bounds are the union of visible fragments in logical document pixels.
 * The host translates for scrolling and window position. */
typedef enum {
    SB_AX_NONE, SB_AX_DOCUMENT, SB_AX_HEADING, SB_AX_TEXT, SB_AX_LINK, SB_AX_IMAGE,
    SB_AX_CHECKBOX, SB_AX_FIELD, SB_AX_SELECT, SB_AX_BUTTON
} sb_ax_role;
enum { SB_AX_FOCUS = 1, SB_AX_PRESS = 2, SB_AX_EDIT = 4, SB_AX_CHOOSE = 8 };
typedef struct {
    const sb_view *owner;
    uint64_t document;
    size_t node;
} sb_ax_handle;
typedef struct {
    sb_ax_handle handle;
    sb_ax_role role;
    const char *name, *value;
    int x, y, w, h;
    int enabled, focused, checked, level;
    unsigned actions;
} sb_ax_node;

/* Prepare after layout or a document change. Repeated calls reuse the
 * index. Returns zero on success, -1 on failure. Count is zero until
 * prepared. Index zero is the document. Field values and control states
 * are read live. Copy borrowed strings before edits, reflow or navigation.
 * Handles belong to one living view and survive reflow, not navigation. */
int sb_view_ax_prepare(sb_view *view);
size_t sb_view_ax_count(const sb_view *view);
int sb_view_ax_at(const sb_view *view, size_t index, sb_ax_node *out);
int sb_view_ax_get(const sb_view *view, sb_ax_handle handle, sb_ax_node *out);

/* Queries and focus return zero on success. Activation returns a host
 * action as for sb_view_activate. All reject unavailable handles with -1.
 * Replacing the value requires focus. It preserves the old value and
 * selection on failure. Choice indices follow sb_view_choose. */
int sb_view_ax_focus(sb_view *view, sb_ax_handle handle);
int sb_view_ax_activate(sb_view *view, sb_ax_handle handle);
int sb_view_ax_set_text(sb_view *view, sb_ax_handle handle, const char *text);
int sb_view_ax_choose(sb_view *view, sb_ax_handle handle, size_t option);

#ifdef __cplusplus
}
#endif
#endif
