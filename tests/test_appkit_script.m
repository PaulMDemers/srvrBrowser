#define SDL_MAIN_HANDLED
#include "preview.h"
#include <SDL3/SDL_main.h>
#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static id child_named(id parent, NSString *name) {
    for (id child in [parent accessibilityChildren])
        if ([[child accessibilityLabel] isEqualToString:name]) return child;
    fprintf(stderr, "Missing accessibility child: %s\n", name.UTF8String);
    assert(0);
    return nil;
}

static NSWindow *window_for(script_preview *preview) {
    NSWindow *window = (__bridge NSWindow *)SDL_GetPointerProperty(
        SDL_GetWindowProperties(preview->app.window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    assert(window && window.visible);
    return window;
}

static void present(script_preview *preview) { assert(!viewer_present(&preview->app)); }

static void tick(script_preview *preview, uint64_t now) {
    int wait = -2;
    assert(!preview_tick(preview, now, &wait));
    present(preview);
}

static void focus_window(script_preview *preview) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(preview->app.window);
    assert(!preview_dispatch(preview, &event, 0));
    present(preview);
}

static void report_form(const char *directory) {
    script_preview preview;
    assert(!preview_open(&preview, directory, "script-report-form.html", 2));
    NSWindow *window = window_for(&preview);
    NSView *group = window.contentView;
    focus_window(&preview);
    tick(&preview, 0);
    assert(strstr(sb_view_text(preview.app.view), "Moon / clear"));
    (void)child_named(group, @"Moon / clear");
    id target = child_named(group, @"Target");
    id sky = child_named(group, @"Sky conditions");
    id button = child_named(group, @"Preview record");
    assert([[target accessibilityRole] isEqual:NSAccessibilityTextFieldRole]);
    assert([[sky accessibilityRole] isEqual:NSAccessibilityPopUpButtonRole]);
    assert([[button accessibilityRole] isEqual:NSAccessibilityButtonRole]);
    assert([[target accessibilityValue] isEqual:@"Moon"]);
    assert([[sky accessibilityValue] isEqual:@"Clear"]);

    [target setAccessibilityFocused:YES];
    present(&preview);
    assert([window accessibilityFocusedUIElement] == target);
    [target setAccessibilityValue:@""];
    tick(&preview, 0);
    assert([[target accessibilityValue] isEqual:@""]);
    assert(strstr(sb_view_text(preview.app.view), "Choose a target"));
    (void)child_named(group, @"Choose a target");
    assert([button accessibilityPerformPress]);
    tick(&preview, 0);
    assert(!preview.app.form_notice[0]);
    assert(strstr(sb_view_text(preview.app.view), "Choose a target"));

    [target setAccessibilityFocused:YES];
    present(&preview);
    [target setAccessibilityValue:@"Mars"];
    tick(&preview, 0);
    assert([[target accessibilityValue] isEqual:@"Mars"]);
    assert(strstr(sb_view_text(preview.app.view), "Mars / clear"));
    assert([sky accessibilityPerformPress]);
    tick(&preview, 0);
    assert(preview.app.picker.opened);
    id hazy = child_named(sky, @"Hazy");
    assert([[hazy accessibilityRole] isEqual:NSAccessibilityMenuItemRole]);
    assert([hazy accessibilityPerformPress]);
    tick(&preview, 0);
    assert(!preview.app.picker.opened && [[sky accessibilityValue] isEqual:@"Hazy"]);
    assert(strstr(sb_view_text(preview.app.view), "Mars / hazy"));
    (void)child_named(group, @"Mars / hazy");
    assert([button accessibilityPerformPress]);
    tick(&preview, 0);
    assert(strstr(sb_view_text(preview.app.view), "Ready to record"));
    assert(strstr(preview.app.form_notice, "target=Mars&sky=hazy"));
    (void)child_named(group, @"Ready to record");

    preview_close(&preview);
    assert(![button accessibilityPerformPress]);
    assert(![sky accessibilityPerformPress]);
    assert(![hazy accessibilityPerformPress]);
    assert(![target isAccessibilitySelectorAllowed:@selector(setAccessibilityValue:)]);
    assert(![target accessibilityValue]);
}

static Uint32 SDLCALL watchdog(void *context, SDL_TimerID timer, Uint32 interval) {
    (void)context; (void)timer; (void)interval;
    SDL_Event event = {0};
    event.type = SDL_EVENT_QUIT;
    (void)SDL_PushEvent(&event);
    return 0;
}

static void idle_timer(const char *directory) {
    script_preview preview;
    assert(!preview_open(&preview, directory, "script-exposure.html", 2));
    NSWindow *window = window_for(&preview);
    focus_window(&preview);
    tick(&preview, 0);
    id checkbox = child_named(window.contentView, @"Start a five-second timer");
    assert([[checkbox accessibilityRole] isEqual:NSAccessibilityCheckBoxRole]);
    SDL_Event pending;
    while (SDL_PollEvent(&pending)) { }
    __block BOOL invoked = NO, pressed = NO;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 40 * NSEC_PER_MSEC),
                   dispatch_get_main_queue(), ^{
        /* The native action runs after a long idle without an SDL event to
         * refresh the script clock first. Its wake precedes our quit. */
        SDL_Delay(1200);
        pressed = [checkbox accessibilityPerformPress];
        invoked = YES;
        SDL_Event quit = {0};
        quit.type = SDL_EVENT_QUIT;
        (void)SDL_PushEvent(&quit);
    });
    SDL_TimerID timer = SDL_AddTimer(6000, watchdog, NULL);
    assert(timer);
    assert(!preview_run(&preview));
    (void)SDL_RemoveTimer(timer);
    assert(invoked && pressed && preview.app.quit);
    assert(strstr(sb_view_text(preview.app.view), "5 seconds"));
    assert(!strstr(sb_view_text(preview.app.view), "4 seconds"));
    preview_close(&preview);
    assert(![checkbox accessibilityPerformPress]);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2);
        SDL_SetMainReady();
        report_form(argv[1]);
        idle_timer(argv[1]);
        puts("AppKit script preview passed");
    }
    return 0;
}
