#ifndef SB_SCRIPT_PREVIEW_H
#define SB_SCRIPT_PREVIEW_H
#include "viewer.h"
#include <srvr_browser/script_dom.h>

/* Trusted local pages only. All operations run on the window's thread.
 * The clock starts at zero after open. Close even if opening failed. */
typedef struct {
    viewer app;
    sb_script_realm *realm;
    uint64_t origin;
    bool pending;
    size_t submitter;
    char diagnostic[96];
} script_preview;

int preview_open(script_preview *preview, const char *root, const char *entry, unsigned density);
int preview_dispatch(script_preview *preview, const SDL_Event *event, uint64_t now_ms);
/* Consume at most one timer. Return the wait to the next timer, or -1 for idle. */
int preview_tick(script_preview *preview, uint64_t now_ms, int *wait_ms);
/* Desktop event loop. Use instead of manually dispatching and ticking. */
int preview_run(script_preview *preview);
void preview_close(script_preview *preview);
#endif
