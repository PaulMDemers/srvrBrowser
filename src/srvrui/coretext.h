#ifndef SB_SRVRUI_CORETEXT_H
#define SB_SRVRUI_CORETEXT_H
#include <srvr_browser/srvrui.h>

sb_metrics sb_ct_measure(int size, const char *text);
int sb_ct_draw(struct desk_canvas *canvas, int size, int x, int y, const char *text, uint32_t color);
int sb_ct_advance(int size, const char *text, size_t byte_offset);
size_t sb_ct_caret(int size, const char *text, int x);
int sb_ct_boundaries(const char *text, size_t length, unsigned char *boundaries);
#endif
