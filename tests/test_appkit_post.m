#define SDL_MAIN_HANDLED
#include "site_window_helpers.h"
#include "appkit.h"
#import <AppKit/AppKit.h>
#include <errno.h>
#include <stdlib.h>

static SBPageElement *named(id parent, NSString *label) {
    for (SBPageElement *child in [parent accessibilityChildren])
        if ([child.accessibilityLabel isEqualToString:label]) return child;
    fprintf(stderr, "Missing native accessibility element: %s\n", label.UTF8String);
    assert(0);
    return nil;
}

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    (void)view;
    if (event->type == SB_SUBMIT && event->phase == SB_AT_TARGET)
        ++*(unsigned *)context;
    return 0;
}

static void wait_idle(viewer *app) {
    Uint64 deadline = SDL_GetTicks() + 10000;
    do {
        SDL_Event event;
        while (SDL_PollEvent(&event)) assert(!viewer_dispatch(app, &event));
        assert(!viewer_pump(app));
        if (!app->loading) return;
        SDL_Delay(2);
    } while (SDL_GetTicks() < deadline);
    assert(!"Timed out waiting for HTTPS");
}

int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 3);
        char *end;
        errno = 0;
        unsigned long port = strtoul(argv[1], &end, 10);
        assert(!errno && end != argv[1] && !*end && port > 0 && port <= 65535);
        SDL_SetMainReady();
        viewer app;
        assert(!viewer_open_loopback(&app, (unsigned)port, argv[2], "/form", 2));
        wait_idle(&app);
        resize(&app, 800, 600);
        SDL_Event focus = {0};
        focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
        focus.window.windowID = SDL_GetWindowID(app.window);
        assert(!viewer_dispatch(&app, &focus) && !viewer_present(&app));
        assert(!strcmp(sb_site_path(app.site), "form"));
        NSWindow *window = (__bridge NSWindow *)app.mac_window;
        NSView *group = window.contentView;
        SBPageElement *field = named(group, @"Viewing spot");
        SBPageElement *select = named(group, @"Cloud cover");
        SBPageElement *check = named(group, @"Moon visible");
        SBPageElement *send = named(group, @"Send report");
        unsigned submits = 0;
        sb_view_set_event_handler(app.view, observe, &submits);
        [field setAccessibilityFocused:YES];
        assert(!viewer_present(&app));
        [field setAccessibilitySelectedTextRange:NSMakeRange(0, field.accessibilityNumberOfCharacters)];
        [field setAccessibilitySelectedText:@"Lake 東京"];
        assert(!viewer_present(&app));
        assert([field.accessibilityValue isEqual:@"Lake 東京"]);
        assert([select accessibilityPerformPress] && !viewer_present(&app));
        SBPageElement *overcast = named(select, @"Overcast");
        assert([overcast accessibilityPerformPress] && !viewer_present(&app));
        assert([select.accessibilityValue isEqual:@"Overcast"]);
        assert([check accessibilityPerformPress] && !viewer_present(&app));
        assert([check.accessibilityValue intValue] == 1);
        assert([send accessibilityPerformPress] && app.loading && submits == 1);
        assert(![send accessibilityPerformPress] && submits == 1);
        assert(!viewer_present(&app));
        assert(![send accessibilityPerformPress] && submits == 1);
        wait_idle(&app);
        assert(!viewer_present(&app));
        assert(!strcmp(sb_site_path(app.site), "receipt"));
        SBPageElement *heading = named(group, @"Report received");
        assert(heading && ![send accessibilityPerformPress]);
        [field setAccessibilitySelectedText:@"stale"];
        assert(!field.accessibilityValue);
        SBPageElement *back = named(group, @"Return to report");
        assert([back.accessibilityRole isEqual:NSAccessibilityLinkRole]);
        assert([back accessibilityPerformPress] && app.loading);
        wait_idle(&app);
        assert(!viewer_present(&app));
        assert(!strcmp(sb_site_path(app.site), "form") && submits == 1);
        assert(![back accessibilityPerformPress] && ![send accessibilityPerformPress]);
        assert([named(group, @"Viewing spot").accessibilityValue isEqual:@"Cedar Point"]);
        viewer_close(&app);
        puts("AppKit HTTPS submission passed");
    }
    return 0;
}
