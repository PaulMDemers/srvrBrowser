#ifndef SB_SRVRUI_PROVIDER_H
#define SB_SRVRUI_PROVIDER_H
#include <srvr_browser/srvrui.h>

/* The binding borrows the callbacks for the view lifetime. */
typedef struct {
    sb_metrics (*measure)(int size, const char *text);
    int (*draw)(struct desk_canvas *, int size, int x, int y, const char *text, uint32_t color);
    int (*advance)(int size, const char *text, size_t offset);
    size_t (*caret)(int size, const char *text, int x);
    int (*boundaries)(const char *text, size_t length, unsigned char *boundaries);
} sb_fallback;
sb_view *sb_srvrui_with_fallback(const sb_limits *limits, sb_fallback *provider);
#endif
