#define SDL_MAIN_HANDLED
#include "input.h"
#include "window.h"
#include "wire.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef SB_RENDER_XPC
#define PROGRAM "SrvrRenderWindow"
#else
#define PROGRAM "srvr-render-window"
#endif

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: " PROGRAM " file.html\n");
        return 2;
    }
    size_t length = 0;
    unsigned char *html = render_load_file(argv[1], &length);
    if (!html) {
        fprintf(stderr, "Expected a readable local HTML file of 1 to %d bytes\n", WIRE_MAX_INPUT);
        return 1;
    }
    char *helper = NULL;
#ifndef SB_RENDER_XPC
    helper = render_helper_path();
    if (!helper) {
        fprintf(stderr, "Cannot locate renderer helper\n");
        free(html);
        return 1;
    }
#endif
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "Cannot initialize video: %s\n", SDL_GetError());
        free(helper);
        free(html);
        return 1;
    }
    render_window app = {0};
    int status = 1;
    if (!render_window_open_file(&app, helper, argv[1], html, length, 3000)) {
        fprintf(stderr, "Cannot open renderer window: %s\n", SDL_GetError());
    } else {
        while (render_window_step(&app, 1000)) { }
        if (app.failed) fprintf(stderr, "Renderer window failed: %s\n", SDL_GetError());
        else status = 0;
    }
    render_window_close(&app);
    SDL_Quit();
    free(helper);
    return status;
}
