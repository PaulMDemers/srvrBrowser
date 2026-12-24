#ifndef SB_SRVRUI_ATLAS_H
#define SB_SRVRUI_ATLAS_H
#include <srvr_browser/view.h>
#include <srvros/desk_render.h>
sb_metrics sb_atlas_measure(int size, const char *text);
int sb_atlas_x_height(int size);
int sb_atlas_covers(int size, const char *text);
void sb_atlas_draw(struct desk_canvas *canvas, int size, int x, int y, const char *text,
                   uint32_t color);
#endif
