#ifndef SRVR_BROWSER_CORETEXT_H
#define SRVR_BROWSER_CORETEXT_H
#include <srvr_browser/srvrui.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Available with the optional srvr_browser_coretext target on macOS.
 * Atlas-covered runs keep their original pixels. Other runs use Core Text.
 * Selection endpoints respect system grapheme boundaries. */
sb_view *sb_srvrui_create_coretext(const sb_limits *limits);

#ifdef __cplusplus
}
#endif
#endif
