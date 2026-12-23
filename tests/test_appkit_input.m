#define SDL_MAIN_HANDLED
#include "site_window_helpers.h"
#import <AppKit/AppKit.h>

static id named(id group, NSString *name) {
    for (id child in [group accessibilityChildren])
        if ([[child accessibilityLabel] isEqualToString:name]) return child;
    return nil;
}
static void drain(viewer *app, int *texts, int *keys) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_TEXT_INPUT) ++*texts;
        if (e.type == SDL_EVENT_KEY_DOWN) ++*keys;
        assert(!viewer_dispatch(app, &e));
    }
}
static void send_key(NSWindow *window, unsigned short code, NSString *chars) {
    for (int down = 1; down >= 0; --down) {
        NSEvent *event = [NSEvent keyEventWithType:down ? NSEventTypeKeyDown : NSEventTypeKeyUp
            location:NSZeroPoint modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
            windowNumber:window.windowNumber context:nil characters:chars
            charactersIgnoringModifiers:chars isARepeat:NO keyCode:code];
        [NSApp sendEvent:event];
    }
}
int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2); SDL_SetMainReady(); viewer app;
        assert(!viewer_open(&app, argv[1], 2));
        NSWindow *window = (__bridge NSWindow *)app.mac_window;
        assert(SDL_RaiseWindow(app.window));
        assert(SDL_SyncWindow(app.window));
        SDL_PumpEvents();
        int texts = 0, keys = 0; drain(&app, &texts, &keys);
        Uint64 focus_start = SDL_GetTicks();
        while ((!window.keyWindow || !app.ui.active) && SDL_GetTicks() - focus_start < 1500) {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 50)) assert(!viewer_dispatch(&app, &event));
        }
        if (!window.keyWindow || !app.ui.active) {
            fprintf(stderr, "Skipping AppKit input test: window did not gain foreground focus\n");
            viewer_close(&app);
            return 77;
        }
        drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        id field = named(window.contentView, @"Viewing spot");
        assert(field); [field setAccessibilityFocused:YES];
        assert(!viewer_present(&app));
        assert(window.keyWindow && SDL_TextInputActive(app.window));
        assert([[field accessibilityValue] isEqualToString:@"Cedar Point"]);
        send_key(window, 7, @"x");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        assert(texts == 1 && keys == 1 && window.keyWindow);
        assert([[field accessibilityValue] isEqualToString:@"Cedar Pointx"]);
        assert([window accessibilityFocusedUIElement] == field);
        send_key(window, 48, @"\t");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        id select = named(window.contentView, @"Cloud cover");
        assert(keys == 2 && [window accessibilityFocusedUIElement] == select);
        send_key(window, 49, @" ");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(app.picker.opened);
        send_key(window, 53, @"\033");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(keys == 4 && !app.picker.opened);
        puts("AppKit native input passed");
        viewer_close(&app);
    }
    return 0;
}
