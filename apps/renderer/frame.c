#include "process.h"
#include <stdlib.h>

void render_frame_dispose(render_frame *frame) {
    if (!frame) return;
    free(frame->pixels);
    *frame = (render_frame){0};
}
