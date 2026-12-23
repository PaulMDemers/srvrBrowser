#define SDL_MAIN_HANDLED
#include "site_window_helpers.h"
#include "appkit.h"
#import <AppKit/AppKit.h>

static SBPageElement *child_named(NSView *group, NSString *name, NSAccessibilityRole role) {
    for (id child in group.accessibilityChildren) {
        if ([child isKindOfClass:SBPageElement.class] &&
            [[child accessibilityLabel] isEqualToString:name] &&
            [[child accessibilityRole] isEqualToString:role]) return child;
    }
    fprintf(stderr, "Missing accessibility child: %s (%s)\n", name.UTF8String, role.UTF8String);
    assert(0);
    return nil;
}
static void focus_window(viewer *app) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    event.window.windowID = SDL_GetWindowID(app->window);
    assert(!viewer_dispatch(app, &event));
}
static void present(viewer *app) { assert(!viewer_present(app)); }
static NSRect expected_frame(viewer *app, NSWindow *window, NSView *group, SBPageElement *child) {
    sb_ax_node node;
    assert(!sb_view_ax_get(app->view, child.handle, &node));
    struct desk_rect box = {node.x, node.y - app->viewport.vertical.offset, node.w, node.h};
    box = desk_intersect(box, (struct desk_rect){0, 0, app->page.frame.w, app->page.frame.h});
    if (box.w <= 0 || box.h <= 0) return NSZeroRect;
    box.x += app->page.frame.x;
    box.y += app->page.frame.y;
    CGFloat scale = app->host.coordinate_scale;
    CGFloat top = box.y * scale, height = box.h * scale;
    CGFloat y = group.isFlipped ? NSMinY(group.bounds) + top : NSMaxY(group.bounds) - top - height;
    NSRect local = NSMakeRect(NSMinX(group.bounds) + box.x * scale, y, box.w * scale, height);
    return [window convertRectToScreen:[group convertRect:local toView:nil]];
}
static void assert_stale(id child) {
    assert(![child isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
    assert(![child accessibilityPerformPress]);
}
int main(int argc, char **argv) {
    @autoreleasepool {
        assert(argc == 2);
        SDL_SetMainReady();
        viewer app;
        assert(!viewer_open_site(&app, argv[1], "index.html", 2));
        resize(&app, 320, 280);
        focus_window(&app);
        present(&app);
        NSWindow *window = (__bridge NSWindow *)SDL_GetPointerProperty(
            SDL_GetWindowProperties(app.window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
        assert(window && window.visible);
        NSView *group = window.contentView;
        assert([[group accessibilityRole] isEqualToString:NSAccessibilityGroupRole]);
        assert([window.title isEqualToString:@"Still / Field Journal"]);
        assert([[group accessibilityLabel] isEqualToString:window.title]);
        assert(app.page.frame.y == 44);

        SBPageElement *heading = nil;
        for (SBPageElement *child in group.accessibilityChildren) {
            if (child.pageRole == SB_AX_HEADING &&
                [child.accessibilityLabel isEqualToString:@"A little more attention."])
                heading = child;
            if (!child.accessibilityEnabled)
                assert(![child isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        }
        assert(heading && ![heading isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        SBPageElement *paragraph = child_named(group, @"Notes on noticing the ordinary world.",
                                               NSAccessibilityStaticTextRole);
        assert(paragraph.accessibilityEnabled &&
               ![paragraph isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        SBPageElement *image = child_named(group, @"A geometric landscape in green and ochre",
                                           NSAccessibilityImageRole);
        assert(image.accessibilityEnabled &&
               ![image isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        SBPageElement *oldLink = child_named(group, @"The long way around", NSAccessibilityLinkRole);
        assert(oldLink.accessibilityEnabled &&
               [oldLink isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);
        assert(NSIsEmptyRect(oldLink.accessibilityFrame));
        [oldLink setAccessibilityFocused:YES];
        present(&app);
        assert(app.viewport.vertical.offset > 0);
        assert(child_named(group, @"The long way around", NSAccessibilityLinkRole) == oldLink);
        NSRect linkFrame = oldLink.accessibilityFrame;
        assert(!NSIsEmptyRect(linkFrame) && NSEqualRects(linkFrame, expected_frame(&app, window, group, oldLink)));
        NSPoint hit = NSMakePoint(NSMidX(linkFrame), NSMidY(linkFrame));
        assert([group accessibilityHitTest:hit] == oldLink);
        assert([window accessibilityHitTest:hit] == oldLink);
        assert([oldLink accessibilityPerformPress]);
        assert(![oldLink accessibilityPerformPress]);
        present(&app);
        assert([window.title isEqualToString:@"The Long Way Around / Still"]);
        assert([[group accessibilityLabel] isEqualToString:window.title]);
        assert(!strcmp(sb_site_path(app.site), "notes/field notes.html"));
        assert_stale(oldLink);
        SBPageElement *oldBack = child_named(group, @"Back to the journal", NSAccessibilityLinkRole);
        assert(oldBack.accessibilityEnabled &&
               [oldBack isAccessibilitySelectorAllowed:@selector(accessibilityPerformPress)]);

        key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
        present(&app);
        assert([window.title isEqualToString:@"Still / Field Journal"]);
        assert([[group accessibilityLabel] isEqualToString:window.title]);
        assert_stale(oldLink);
        assert_stale(oldBack);
        SBPageElement *newLink = child_named(group, @"The long way around", NSAccessibilityLinkRole);
        assert(newLink != oldLink && [newLink accessibilityPerformPress]);
        present(&app);
        assert([window.title isEqualToString:@"The Long Way Around / Still"]);
        assert_stale(oldLink);
        assert_stale(oldBack);
        assert_stale(newLink);
        SBPageElement *newBack = child_named(group, @"Back to the journal", NSAccessibilityLinkRole);
        assert(newBack != oldBack);
        key(&app, SDL_SCANCODE_LEFTBRACKET, SDL_KMOD_GUI);
        present(&app);
        assert([window.title isEqualToString:@"Still / Field Journal"]);
        SBPageElement *thirdLink = child_named(group, @"The long way around", NSAccessibilityLinkRole);
        assert(thirdLink != oldLink && thirdLink != newLink);
        assert_stale(oldLink);
        assert_stale(newLink);
        assert_stale(oldBack);
        assert_stale(newBack);
        viewer_close(&app);
        assert_stale(thirdLink);
        puts("AppKit site accessibility integration passed");
    }
    return 0;
}
