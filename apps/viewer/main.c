#include "viewer.h"
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <string.h>

static int run(viewer *app) {
    while (!app->quit) {
        SDL_Event event;
#ifdef SB_LOOPBACK
        if (viewer_pump(app)) return -1;
#endif
        if (viewer_present(app)) return -1;
        if (app->loading) {
            if (!SDL_WaitEventTimeout(&event, 8)) continue;
        } else if (!SDL_WaitEvent(&event)) return -1;
        do {
            if (viewer_dispatch(app, &event)) return -1;
        } while (!app->quit && SDL_PollEvent(&event));
    }
    return 0;
}

int main(int argc, char **argv) {
    unsigned density = 0;
    int index = 1;
    if (argc >= 4 && !strcmp(argv[index], "--density") &&
        (!strcmp(argv[2], "1") || !strcmp(argv[2], "2"))) {
        density = (unsigned)(argv[2][0] - '0');
        index += 2;
    }
#ifdef SB_LOOPBACK
    unsigned port = 0;
    const char *ca_file = NULL;
    if (argc - index == 4 && !strcmp(argv[index], "--loopback")) {
        const char *p = argv[index + 1];
        if (!*p || *p == '0') goto usage;
        for (; *p; ++p) {
            if (*p < '0' || *p > '9') goto usage;
            port = port * 10 + (unsigned)(*p - '0');
            if (port > 65535) goto usage;
        }
        ca_file = argv[index + 2];
        index += 3;
    }
#endif
    const char *root = NULL;
    if (argc - index == 3 && !strcmp(argv[index], "--site")) {
        root = argv[index + 1];
        index += 2;
    }
    if (argc - index != 1) {
#ifdef SB_LOOPBACK
usage:
        fprintf(stderr, "Usage: srvr-browser [--density 1|2] --loopback PORT CA.pem /start\n");
#endif
        fprintf(stderr, "Usage: srvr-browser [--density 1|2] [--site folder] file.html\n");
        return 2;
    }
    /* Preserve normal terminal interrupts even while Cocoa waits for input. */
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    viewer app;
    int status;
#ifdef SB_LOOPBACK
    if (port) status = viewer_open_loopback(&app, port, ca_file, argv[index], density);
    else
#endif
        status = root ? viewer_open_site(&app, root, argv[index], density)
                      : viewer_open(&app, argv[index], density);
    if (!status && run(&app)) {
        fprintf(stderr, "Viewer failed: %s\n", SDL_GetError());
        status = -1;
    }
    viewer_close(&app);
    return status ? 1 : 0;
}
