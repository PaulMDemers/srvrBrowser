#define SDL_MAIN_HANDLED
#include "site_window_helpers.h"
#import <AppKit/AppKit.h>
#import <dispatch/dispatch.h>
#include "appkit.h"
#include <math.h>

static id child_named(id parent, NSString *name) {
    for (id child in [parent accessibilityChildren])
        if ([[child accessibilityLabel] isEqualToString:name]) return child;
    fprintf(stderr, "Missing native accessibility child: %s\n", name.UTF8String);
    assert(0);
    return nil;
}

static NSRect screen_rect(viewer *app, NSView *group, struct desk_rect box) {
    CGFloat scale = app->host.coordinate_scale;
    CGFloat height = box.h * scale;
    CGFloat y = group.isFlipped ? NSMinY(group.bounds) + box.y * scale :
        NSMaxY(group.bounds) - box.y * scale - height;
    NSRect local = NSMakeRect(NSMinX(group.bounds) + box.x * scale, y, box.w * scale, height);
    return [group.window convertRectToScreen:[group convertRect:local toView:nil]];
}

static void assert_near_rect(NSRect actual, NSRect expected) {
    assert(fabs(actual.origin.x - expected.origin.x) <= 1 &&
           fabs(actual.origin.y - expected.origin.y) <= 1 &&
           fabs(actual.size.width - expected.size.width) <= 1 &&
           fabs(actual.size.height - expected.size.height) <= 1);
}

static void present(viewer *app) { assert(!viewer_present(app)); }

static void focus_window(viewer *app) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &event));
}

int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2);
        SDL_SetMainReady();
        viewer app;
        assert(!viewer_open(&app, argv[1], 2));
        NSWindow *window = (__bridge NSWindow *)SDL_GetPointerProperty(
            SDL_GetWindowProperties(app.window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
        assert(window && [window.title isEqualToString:@"Night Almanac / Field Report"]);
        NSView *group = window.contentView;
        int width, height, pixelWidth, pixelHeight;
        assert(SDL_GetWindowSize(app.window, &width, &height) && width == 800 && height == 600);
        assert(fabs(group.frame.size.width - 800) <= 1 && fabs(group.frame.size.height - 600) <= 1);
        assert(SDL_GetWindowSizeInPixels(app.window, &pixelWidth, &pixelHeight));
        float density = SDL_GetWindowPixelDensity(app.window);
        assert(density > 0 && fabs(pixelWidth - width * density) <= 2 &&
               fabs(pixelHeight - height * density) <= 2);
        SDL_Surface *surface = SDL_GetWindowSurface(app.window);
        assert(surface && surface->w == pixelWidth && surface->h == pixelHeight);
        assert(app.host.coordinate_scale > 0 && desk_canvas_scale(&app.host.canvas) == 2);
        assert(app.host.canvas.width == (int)floor(width / app.host.coordinate_scale) &&
               app.host.canvas.height == (int)floor(height / app.host.coordinate_scale));
        assert(app.page.frame.x == 0 && app.page.frame.y == 0 &&
               app.page.frame.w == app.host.canvas.width && app.page.frame.h == app.host.canvas.height);
        focus_window(&app);
        present(&app);
        assert([[group accessibilityRole] isEqualToString:NSAccessibilityGroupRole]);
        assert([[group accessibilityLabel] isEqualToString:window.title]);
        id field = child_named(group, @"Viewing spot");
        sb_ax_node initialField;
        assert(!sb_view_ax_prepare(app.view));
        assert(!sb_view_ax_get(app.view, ((SBPageElement *)field).handle, &initialField));
        struct desk_rect initialBox = {initialField.x, initialField.y - app.viewport.vertical.offset,
                                       initialField.w, initialField.h};
        initialBox = desk_intersect(initialBox,
            (struct desk_rect){0, 0, app.page.frame.w, app.page.frame.h});
        assert(initialBox.w > 0 && initialBox.h > 0);
        initialBox.x += app.page.frame.x;
        initialBox.y += app.page.frame.y;
        assert_near_rect([field accessibilityFrame], screen_rect(&app, group, initialBox));
        id select = child_named(group, @"Cloud cover");
        id check = child_named(group, @"Moon visible");
        id button = child_named(group, @"Preview report");
        assert([[field accessibilityRole] isEqual:NSAccessibilityTextFieldRole]);
        assert([[select accessibilityRole] isEqual:NSAccessibilityPopUpButtonRole]);
        assert([[check accessibilityRole] isEqual:NSAccessibilityCheckBoxRole]);
        assert([[button accessibilityRole] isEqual:NSAccessibilityButtonRole]);
        assert([field isAccessibilitySelectorAllowed:@selector(setAccessibilityFocused:)]);
        assert([field isAccessibilitySelectorAllowed:@selector(setAccessibilityValue:)]);
        assert(![field isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        assert([select isAccessibilitySelectorAllowed:@selector(accessibilityPerformShowMenu)]);
        assert([select isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        assert(![select isAccessibilitySelectorAllowed:@selector(setAccessibilityValue:)]);
        assert([check isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        assert([button isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        assert([[field accessibilityValue] isEqual:@"Cedar Point"]);
        [field setAccessibilityFocused:YES];
        present(&app);
        assert([window accessibilityFocusedUIElement] == field);
        key(&app, SDL_SCANCODE_A, SDL_KMOD_GUI);
        SDL_Event text = {0};
        text.type = SDL_EVENT_TEXT_INPUT;
        text.text.windowID = SDL_GetWindowID(app.window);
        text.text.text = "Lake \xe6\x9d\xb1\xe4\xba\xac";
        assert(!viewer_dispatch(&app, &text));
        present(&app);
        assert(child_named(group, @"Viewing spot") == field);
        assert([[field accessibilityValue] isEqual:@"Lake 東京"]);
        [field setAccessibilityValue:@"Direct value"];
        present(&app);
        assert([[field accessibilityValue] isEqual:@"Direct value"]);
        unichar badChars[] = {'a', 0, 'b'};
        NSString *embeddedNul = [NSString stringWithCharacters:badChars length:3];
        [field setAccessibilityValue:embeddedNul];
        NSMutableString *tooLong = [NSMutableString string];
        for (int i = 0; i < 1025; ++i) [tooLong appendString:@"x"];
        [field setAccessibilityValue:tooLong];
        present(&app);
        assert([[field accessibilityValue] isEqual:@"Direct value"]);
        [field setAccessibilityValue:@"Lake 東京"];
        present(&app);
        assert([[field accessibilityValue] isEqual:@"Lake 東京"]);

        assert([select accessibilityPerformPress]);
        present(&app);
        assert(app.picker.opened);
        id overcast = child_named(select, @"Overcast");
        assert([[overcast accessibilityRole] isEqual:NSAccessibilityMenuItemRole]);
        assert([overcast isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        NSRect optionFrame = [overcast accessibilityFrame];
        assert(!NSIsEmptyRect(optionFrame));
        struct desk_rect optionRow = desk_popup_row(&app.picker, 2);
        assert(optionRow.w > 0 && optionRow.h > 0);
        assert_near_rect(optionFrame, screen_rect(&app, group, optionRow));
        assert([window accessibilityHitTest:NSMakePoint(NSMidX(optionFrame), NSMidY(optionFrame))] ==
               overcast);
        assert([overcast accessibilityPerformPress]);
        present(&app);
        assert(!app.picker.opened && [[select accessibilityValue] isEqual:@"Overcast"]);
        assert(![overcast accessibilityPerformPress]);
        SDL_Event pending;
        while (SDL_PollEvent(&pending)) assert(!viewer_dispatch(&app, &pending));
        present(&app);
        __block BOOL invoked = NO, succeeded = NO;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_MSEC),
                       dispatch_get_main_queue(), ^{
            succeeded = [check accessibilityPerformPress];
            invoked = YES;
        });
        Uint64 start = SDL_GetTicks();
        bool woke = false;
        while (SDL_GetTicks() - start < 1500 && !woke) {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, 1500)) {
                if (invoked && event.type >= SDL_EVENT_USER &&
                    event.user.windowID == SDL_GetWindowID(app.window)) woke = true;
            }
        }
        assert(invoked && succeeded && woke && app.dirty);
        present(&app);
        assert([[check accessibilityValue] intValue] == 1);
        assert([button accessibilityPerformPress]);
        present(&app);
        assert(!strcmp(app.form_notice, "Offline preview  POST  67 bytes"));
        id notice = child_named(group, @"Offline preview  POST  67 bytes");
        assert([[notice accessibilityRole] isEqual:NSAccessibilityStaticTextRole]);

        NSRect before = [button accessibilityFrame];
        NSPoint point = NSMakePoint(NSMidX(before), NSMidY(before));
        assert([group accessibilityHitTest:point] == button);
        NSPoint origin = window.frame.origin;
        [window setFrameOrigin:NSMakePoint(origin.x + 23, origin.y + 17)];
        present(&app);
        NSRect moved = [button accessibilityFrame];
        assert(moved.origin.x != before.origin.x || moved.origin.y != before.origin.y);
        resize(&app, 320, 240);
        [button setAccessibilityFocused:YES];
        present(&app);
        assert([window accessibilityFocusedUIElement] == button);
        assert(child_named(group, @"Preview report") == button);
        NSRect scrolled = [button accessibilityFrame];
        assert(!NSIsEmptyRect(scrolled));
        assert([group accessibilityHitTest:NSMakePoint(NSMidX(scrolled), NSMidY(scrolled))] == button);
        assert([[group accessibilityChildren] containsObject:field]);
        assert(![[group accessibilityVisibleChildren] containsObject:field]);
        assert([[group accessibilityVisibleChildren] containsObject:button]);
        [field setAccessibilityFocused:YES];
        present(&app);
        assert([window accessibilityFocusedUIElement] == field && SDL_TextInputActive(app.window));
        assert([[group accessibilityChildren] containsObject:button]);
        assert(![[group accessibilityVisibleChildren] containsObject:button]);
        assert([[group accessibilityVisibleChildren] containsObject:field]);
        sb_ax_node fieldNode;
        assert(!sb_view_ax_prepare(app.view));
        assert(!sb_view_ax_get(app.view, ((SBPageElement *)field).handle, &fieldNode));
        struct desk_rect pageBox = {fieldNode.x, fieldNode.y - app.viewport.vertical.offset,
                                    fieldNode.w, fieldNode.h};
        pageBox = desk_intersect(pageBox, (struct desk_rect){0, 0, app.page.frame.w, app.page.frame.h});
        assert(pageBox.w > 0 && pageBox.h > 0);
        pageBox.x += app.page.frame.x;
        pageBox.y += app.page.frame.y;
        NSRect fieldFrame = [field accessibilityFrame];
        assert_near_rect(fieldFrame, screen_rect(&app, group, pageBox));
        assert([group accessibilityHitTest:NSMakePoint(NSMidX(fieldFrame), NSMidY(fieldFrame))] == field);

        const char *replacement = "<title>Replacement</title><form><button type='submit'>New button</button></form>";
        assert(!sb_view_load_html(app.view, replacement, strlen(replacement)));
        app.dirty = true;
        present(&app);
        assert(![button accessibilityPerformPress]);
        id replacementButton = child_named(group, @"New button");
        assert(replacementButton != button);
        const char *requiredHTML =
            "<title>Required fields</title><form>"
            "<label>Required text<input required></label>"
            "<label>Optional text<input></label>"
            "<label>Required check<input type=checkbox required></label>"
            "<label>Required choice<select required><option value=''>Choose</option>"
            "<option value=x>Yes</option></select></label>"
            "<label>Disabled required<input required disabled></label>"
            "<button>Send</button></form>";
        assert(!sb_view_load_html(app.view, requiredHTML, strlen(requiredHTML)));
        app.dirty = true;
        present(&app);
        id requiredText = child_named(group, @"Required text");
        id optionalText = child_named(group, @"Optional text");
        id requiredCheck = child_named(group, @"Required check");
        id requiredChoice = child_named(group, @"Required choice");
        id disabledRequired = child_named(group, @"Disabled required");
        assert([requiredText isAccessibilityRequired] && [requiredCheck isAccessibilityRequired] &&
               [requiredChoice isAccessibilityRequired] && [disabledRequired isAccessibilityRequired]);
        assert(![optionalText isAccessibilityRequired]);
        assert([requiredText isAccessibilitySelectorAllowed:@selector(isAccessibilityRequired)]);
        assert(![requiredText isAccessibilitySelectorAllowed:@selector(setAccessibilityRequired:)]);
        assert(![replacementButton isAccessibilitySelectorAllowed:@selector(isAccessibilityRequired)]);
        assert(!sb_view_load_html(app.view, replacement, strlen(replacement)));
        assert(![requiredText isAccessibilityRequired]);
        assert(![requiredText isAccessibilitySelectorAllowed:@selector(isAccessibilityRequired)]);
        app.dirty = true;
        present(&app);
        const char *readonlyHTML =
            "<title>Read only</title><form>"
            "<label>Read only field<input readonly value='Harbor'></label>"
            "<label>Disabled field<input disabled value='Still'></label></form>";
        assert(!sb_view_load_html(app.view, readonlyHTML, strlen(readonlyHTML)));
        app.dirty = true;
        present(&app);
        id readonlyField = child_named(group, @"Read only field");
        id disabledField = child_named(group, @"Disabled field");
        assert([[readonlyField accessibilityValue] isEqual:@"Harbor"]);
        assert([readonlyField isAccessibilitySelectorAllowed:@selector(setAccessibilityFocused:)]);
        assert(![readonlyField isAccessibilitySelectorAllowed:@selector(setAccessibilityValue:)]);
        assert(![readonlyField isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedText:)]);
        assert(![disabledField isAccessibilitySelectorAllowed:@selector(setAccessibilityFocused:)]);
        assert(![disabledField isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedTextRange:)]);
        [readonlyField setAccessibilityFocused:YES];
        present(&app);
        assert([readonlyField isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedTextRange:)]);
        [readonlyField setAccessibilitySelectedTextRange:NSMakeRange(1, 3)];
        assert(NSEqualRanges([readonlyField accessibilitySelectedTextRange], NSMakeRange(1, 3)));
        assert([[readonlyField accessibilitySelectedText] isEqual:@"arb"]);
        [readonlyField setAccessibilityValue:@"Changed"];
        [readonlyField setAccessibilitySelectedText:@"Changed"];
        assert([[readonlyField accessibilityValue] isEqual:@"Harbor"]);
        assert(!sb_view_load_html(app.view, replacement, strlen(replacement)));
        assert(![readonlyField isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedTextRange:)]);
        [readonlyField setAccessibilitySelectedTextRange:NSMakeRange(0, 1)];
        assert([readonlyField accessibilityValue] == nil);
        app.dirty = true;
        present(&app);
        SDL_Event event;
        while (SDL_PollEvent(&event)) { }
        [window performClose:nil];
        SDL_PumpEvents();
        bool closed = false;
        while (SDL_PollEvent(&event))
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == SDL_GetWindowID(app.window)) closed = true;
        assert(closed);
        viewer_close(&app);
        assert(![button accessibilityPerformPress]);
        assert(![replacementButton accessibilityPerformPress]);
        puts("AppKit accessibility integration passed");
    }
    return 0;
}
