#include "preview.h"
#include <SDL3/SDL_main.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: srvr-script-preview trusted-directory page.html\n");
        return 2;
    }
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    script_preview preview;
    int status = preview_open(&preview, argv[1], argv[2], 0);
    if (!status && preview_run(&preview)) {
        fprintf(stderr, "Local preview failed: %s\n", SDL_GetError());
        status = -1;
    }
    preview_close(&preview);
    return status ? 1 : 0;
}
