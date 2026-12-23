#ifndef SRVR_BROWSER_SRVRUI_H
#define SRVR_BROWSER_SRVRUI_H
#include <srvr_browser/view.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The standalone toolkit exposes the canvas functions as C symbols. */
#include <srvros/desk_render.h>

sb_view *sb_srvrui_create(const sb_limits *limits);
/* Map a logical canvas point through the frame and vertical scroll offset. */
size_t sb_srvrui_link_at(const sb_view *view, struct desk_rect frame, int scroll_y,
                         int x, int y);
size_t sb_srvrui_target_at(const sb_view *view, struct desk_rect frame, int scroll_y,
                           int x, int y);
/* Frame width must match sb_view_layout. No canvas pointers are retained.
 * Return zero on success or -1 for invalid geometry or an unprepared view. */
int sb_srvrui_paint(const sb_view *view, struct desk_canvas *canvas,
                    struct desk_rect frame, int scroll_y);
#ifdef __cplusplus
}
#endif
#endif
