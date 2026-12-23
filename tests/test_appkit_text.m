#define SDL_MAIN_HANDLED
#include "site_window_helpers.h"
#include "appkit.h"
#import <AppKit/AppKit.h>

static SBPageElement *named(NSView *group, NSString *label) {
    for (SBPageElement *child in group.accessibilityChildren)
        if ([child.accessibilityLabel isEqualToString:label]) return child;
    assert(0);
    return nil;
}

static void same_range(NSRange got, NSUInteger start, NSUInteger length) {
    assert(got.location == start && got.length == length);
}

static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    (void)view;
    unsigned *inputs = context;
    if (event->phase == SB_AT_TARGET && event->type == SB_INPUT) ++*inputs;
    return 0;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2);
        SDL_SetMainReady();
        viewer app;
        assert(!viewer_open(&app, argv[1], 2));
        resize(&app, 800, 600);
        SDL_Event focus = {0};
        focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
        focus.window.windowID = SDL_GetWindowID(app.window);
        assert(!viewer_dispatch(&app, &focus) && !viewer_present(&app));
        NSWindow *window = (__bridge NSWindow *)app.mac_window;
        NSView *group = window.contentView;
        SBPageElement *field = named(group, @"Viewing spot");
        SBPageElement *button = named(group, @"Preview report");
        assert([[field accessibilityValue] isEqual:@"Cedar Point"]);
        unsigned inputs = 0;
        sb_view_set_event_handler(app.view, observe, &inputs);
        size_t initialAnchor, initialFocus, anchor, focusOffset;
        assert(!sb_view_field_selection(app.view, field.handle.node, &initialAnchor, &initialFocus));
        [field setAccessibilitySelectedTextRange:NSMakeRange(1, 2)];
        [field setAccessibilitySelectedText:@"unfocused"];
        assert(!viewer_present(&app));
        assert([[field accessibilityValue] isEqual:@"Cedar Point"] && inputs == 0);
        assert(!sb_view_field_selection(app.view, field.handle.node, &anchor, &focusOffset) &&
               anchor == initialAnchor && focusOffset == initialFocus);
        [field setAccessibilityFocused:YES];
        assert(!viewer_present(&app));
        assert([window accessibilityFocusedUIElement] == field);
        [field setAccessibilityValue:@"A😀漢e\u0301Z"];
        assert(!viewer_present(&app) && inputs == 1);
        assert([field accessibilityNumberOfCharacters] == 7);
        same_range([field accessibilityVisibleCharacterRange], 0, 7);
        NSRange clusters[] = {NSMakeRange(0, 1), NSMakeRange(1, 2), NSMakeRange(3, 1),
                              NSMakeRange(4, 2), NSMakeRange(6, 1)};
        for (size_t i = 0; i < sizeof clusters / sizeof clusters[0]; ++i) {
            NSRect rect = [field accessibilityFrameForRange:clusters[i]];
            assert(!NSIsEmptyRect(rect));
            same_range([field accessibilityRangeForPosition:NSMakePoint(NSMidX(rect), NSMidY(rect))],
                       clusters[i].location, clusters[i].length);
        }
        NSRect fieldBounds = field.accessibilityFrame;
        same_range([field accessibilityRangeForPosition:NSMakePoint(NSMinX(fieldBounds) - 20,
                                                                    NSMinY(fieldBounds) - 20)],
                   NSNotFound, 0);
        assert([field accessibilityInsertionPointLineNumber] == 0);
        assert([field accessibilityLineForIndex:3] == 0);
        same_range([field accessibilityRangeForLine:0], 0, 7);
        assert(![field isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedTextRanges:)]);
        assert([[field accessibilityStringForRange:NSMakeRange(1, 2)] isEqual:@"😀"]);
        assert([[field accessibilityStringForRange:NSMakeRange(3, 3)] isEqual:@"漢e\u0301"]);
        same_range([field accessibilityRangeForIndex:1], 1, 2);
        same_range([field accessibilityRangeForIndex:2], 1, 2);
        same_range([field accessibilityRangeForIndex:5], 4, 2);
        [field setAccessibilitySelectedTextRange:NSMakeRange(1, 5)];
        same_range([field accessibilitySelectedTextRange], 1, 5);
        assert([[field accessibilitySelectedText] isEqual:@"😀漢e\u0301"]);
        NSArray<NSValue *> *ranges = [field accessibilitySelectedTextRanges];
        assert(ranges.count == 1);
        same_range(ranges[0].rangeValue, 1, 5);
        assert(inputs == 1);
        NSRect selectedFrame = [field accessibilityFrameForRange:NSMakeRange(1, 5)];
        NSRect caret = [field accessibilityFrameForRange:NSMakeRange(3, 0)];
        assert(!NSIsEmptyRect(selectedFrame) && !NSIsEmptyRect(caret));
        assert(NSIntersectsRect(selectedFrame, field.accessibilityFrame));
        NSRange invalid[] = {NSMakeRange(2, 0), NSMakeRange(5, 0),
                             NSMakeRange(NSNotFound, 0), NSMakeRange(6, NSUIntegerMax)};
        for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
            [field setAccessibilitySelectedTextRange:invalid[i]];
            same_range([field accessibilitySelectedTextRange], 1, 5);
        }
        assert(inputs == 1);
        assert(![field accessibilityStringForRange:NSMakeRange(NSNotFound, 0)]);
        assert(![field accessibilityStringForRange:NSMakeRange(1, NSUIntegerMax)]);
        assert(NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(NSNotFound, 0)]));
        assert(NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(1, NSUIntegerMax)]));
        assert([field accessibilityRangeForIndex:NSIntegerMax].location == NSNotFound);
        assert(!sb_view_field_select(app.view, 11, 1));
        same_range([field accessibilitySelectedTextRange], 1, 5);
        NSMutableString *tooLong = [NSMutableString string];
        for (int i = 0; i < 1025; ++i) [tooLong appendString:@"x"];
        [field setAccessibilitySelectedText:tooLong];
        same_range([field accessibilitySelectedTextRange], 1, 5);
        assert([[field accessibilityValue] isEqual:@"A😀漢e\u0301Z"] && inputs == 1);
        SDL_Event composition = {0};
        composition.type = SDL_EVENT_TEXT_EDITING;
        composition.edit.windowID = SDL_GetWindowID(app.window);
        composition.edit.text = "\xe5\xb1\xb1";
        assert(!viewer_dispatch(&app, &composition) && app.preediting && app.view->composing);
        same_range([field accessibilityVisibleCharacterRange], NSNotFound, 0);
        same_range([field accessibilityRangeForPosition:NSMakePoint(NSMidX(fieldBounds),
                                                                    NSMidY(fieldBounds))], NSNotFound, 0);
        NSMutableString *capacity = [NSMutableString string];
        for (int i = 0; i < 1024; ++i) [capacity appendString:@"x"];
        [field setAccessibilitySelectedText:capacity];
        assert(app.preediting && app.view->composing && inputs == 1);
        same_range([field accessibilitySelectedTextRange], 1, 5);
        assert([[field accessibilityValue] isEqual:@"A😀漢e\u0301Z"]);
        [field setAccessibilitySelectedText:@"星"];
        assert([[field accessibilityValue] isEqual:@"A星Z"]);
        assert(!app.preediting && !app.view->composing);
        assert(!viewer_present(&app) && inputs == 2);
        assert([[field accessibilityValue] isEqual:@"A星Z"]);
        same_range([field accessibilitySelectedTextRange], 2, 0);
        [field setAccessibilitySelectedTextRange:NSMakeRange(1, 1)];
        [field setAccessibilitySelectedText:@""];
        assert(!viewer_present(&app) && inputs == 3);
        assert([[field accessibilityValue] isEqual:@"AZ"]);

        resize(&app, 320, 240);
        [button setAccessibilityFocused:YES];
        assert(!viewer_present(&app));
        assert(NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(0, 1)]));
        same_range([field accessibilityVisibleCharacterRange], NSNotFound, 0);
        same_range([field accessibilityRangeForPosition:NSMakePoint(NSMidX(fieldBounds),
                                                                    NSMidY(fieldBounds))], NSNotFound, 0);
        [field setAccessibilitySelectedText:@"ignored"];
        assert([[field accessibilityValue] isEqual:@"AZ"] && inputs == 3);
        [field setAccessibilityFocused:YES];
        assert(!viewer_present(&app));
        assert(!NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(0, 1)]));
        [field setAccessibilityValue:@""];
        assert(!viewer_present(&app));
        same_range([field accessibilityVisibleCharacterRange], 0, 0);
        NSMutableString *longValue = [NSMutableString string];
        for (int i = 0; i < 100; ++i) [longValue appendString:@"W"];
        [field setAccessibilityValue:longValue];
        assert(!viewer_present(&app));
        assert(NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(0, 1)]));
        NSRange suffix = [field accessibilityVisibleCharacterRange];
        assert(suffix.location > 0 && suffix.location != NSNotFound &&
               suffix.location + suffix.length == 100);
        assert(!NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(100, 0)]));
        [field setAccessibilitySelectedTextRange:NSMakeRange(0, 0)];
        assert(!viewer_present(&app));
        assert(!NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(0, 1)]));
        assert(NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(99, 1)]));
        NSRange prefix = [field accessibilityVisibleCharacterRange];
        assert(prefix.location == 0 && prefix.length > 0 && prefix.length < 100);
        BOOL foundPartial = NO;
        for (NSUInteger leading = 0; leading < 16 && !foundPartial; ++leading) {
            NSMutableString *shifted = [NSMutableString string];
            for (NSUInteger i = 0; i < leading; ++i) [shifted appendString:@"i"];
            for (int i = 0; i < 100; ++i) [shifted appendString:@"W"];
            [field setAccessibilityValue:shifted];
            [field setAccessibilitySelectedTextRange:NSMakeRange(0, 0)];
            assert(!viewer_present(&app));
            prefix = [field accessibilityVisibleCharacterRange];
            assert(prefix.location == 0 && prefix.length > leading &&
                   prefix.length < shifted.length);
            NSUInteger last = prefix.length - 1;
            NSRect full = [field accessibilityFrameForRange:NSMakeRange(leading, 1)];
            NSRect partial = [field accessibilityFrameForRange:NSMakeRange(last, 1)];
            if (!NSIsEmptyRect(partial) && partial.size.width < full.size.width) {
                same_range([field accessibilityRangeForPosition:NSMakePoint(NSMidX(partial),
                                                                            NSMidY(partial))],
                           last, 1);
                foundPartial = YES;
            }
        }
        assert(foundPartial);
        key(&app, SDL_SCANCODE_EQUALS, SDL_KMOD_GUI);
        assert(!viewer_present(&app) && sb_view_zoom(app.view) == 110);
        assert(!NSIsEmptyRect([field accessibilityFrameForRange:NSMakeRange(0, 0)]));
        const char *replacement = "<p>Replacement</p><input disabled aria-label='Locked'>";
        assert(!sb_view_load_html(app.view, replacement, strlen(replacement)));
        app.dirty = true;
        assert(!viewer_present(&app));
        SBPageElement *locked = named(group, @"Locked");
        assert(![locked isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedText:)]);
        assert(![locked isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedTextRange:)]);
        [field setAccessibilitySelectedText:@"stale"];
        [field setAccessibilitySelectedTextRange:NSMakeRange(0, 1)];
        assert(![field isAccessibilitySelectorAllowed:@selector(setAccessibilitySelectedText:)]);
        assert([field accessibilitySelectedTextRange].location == NSNotFound);
        same_range([field accessibilityVisibleCharacterRange], NSNotFound, 0);
        same_range([field accessibilityRangeForPosition:NSMakePoint(0, 0)], NSNotFound, 0);
        assert(![field accessibilityValue]);
        viewer_close(&app);
        puts("AppKit text accessibility passed");
    }
    return 0;
}
