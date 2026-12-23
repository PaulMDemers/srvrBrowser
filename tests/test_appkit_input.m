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
static bool foreground(viewer *app, NSWindow *window, int *texts, int *keys) {
    assert(SDL_RaiseWindow(app->window) && SDL_SyncWindow(app->window));
    SDL_PumpEvents(); drain(app, texts, keys);
    Uint64 start = SDL_GetTicks();
    while ((!window.keyWindow || !app->ui.active) && SDL_GetTicks() - start < 1500) {
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, 50)) assert(!viewer_dispatch(app, &event));
    }
    if (!window.keyWindow || !app->ui.active) {
        fprintf(stderr, "Skipping AppKit input test: window did not gain foreground focus\n");
        return false;
    }
    drain(app, texts, keys);
    return true;
}
int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 3); SDL_SetMainReady(); viewer app;
        assert(!viewer_open(&app, argv[1], 2));
        NSWindow *window = (__bridge NSWindow *)app.mac_window;
        int texts = 0, keys = 0;
        if (!foreground(&app, window, &texts, &keys)) {
            viewer_close(&app);
            return 77;
        }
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
        SDL_Event composition = {0};
        composition.type = SDL_EVENT_TEXT_EDITING;
        composition.edit.windowID = SDL_GetWindowID(app.window);
        composition.edit.text = "\xe5\xb1\xb1";
        assert(!viewer_dispatch(&app, &composition) && app.preediting && app.view->composing);
        send_key(window, 53, @"\033");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        assert(!app.preediting && !app.view->composing);
        assert([[field accessibilityValue] isEqualToString:@"Cedar Pointx"]);
        assert([window accessibilityFocusedUIElement] == field);
        send_key(window, 48, @"\t");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        id select = named(window.contentView, @"Cloud cover");
        assert(keys == 3 && [window accessibilityFocusedUIElement] == select);
        send_key(window, 49, @" ");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(app.picker.opened);
        send_key(window, 53, @"\033");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(keys == 5 && !app.picker.opened);
        viewer_close(&app);

        assert(!viewer_open(&app, argv[2], 2));
        window = (__bridge NSWindow *)app.mac_window;
        if (!foreground(&app, window, &texts, &keys)) {
            viewer_close(&app);
            return 77;
        }
        assert(!viewer_present(&app));
        field = named(window.contentView, @"Field tag (required)");
        assert(field); [field setAccessibilityFocused:YES];
        assert(!viewer_present(&app) && SDL_TextInputActive(app.window));
        send_key(window, 31, @"o");
        send_key(window, 13, @"w");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        send_key(window, 36, @"\r");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        id notice = named(window.contentView, @"Use at least 3 characters");
        assert(notice && [[notice accessibilityRole] isEqual:NSAccessibilityStaticTextRole]);
        assert([[field accessibilityValue] isEqualToString:@"ow"]);
        assert([window accessibilityFocusedUIElement] == field);
        send_key(window, 37, @"l");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        assert([[field accessibilityValue] isEqualToString:@"owl"]);
        assert(!named(window.contentView, @"Use at least 3 characters"));
        send_key(window, 36, @"\r");
        SDL_PumpEvents(); drain(&app, &texts, &keys);
        assert(!viewer_present(&app));
        notice = named(window.contentView, @"Offline preview  POST  14 bytes");
        assert(notice && [[notice accessibilityRole] isEqual:NSAccessibilityStaticTextRole]);
        puts("AppKit native input passed");
        viewer_close(&app);
    }
    return 0;
}
