#include "appkit.h"

@interface SBViewerWindow : NSWindow
@property (weak) NSAccessibilityElement *focusedChild;
@property (weak) NSAccessibilityElement *popup;
@property Uint32 wakeEvent;
@property SDL_WindowID sdlWindowID;
@end

@interface SBViewerContentView : NSView
@end

@implementation SBViewerContentView
- (id)accessibilityHitTest:(NSPoint)point {
    SBViewerWindow *window = (SBViewerWindow *)self.window;
    for (id child in window.popup.accessibilityVisibleChildren) {
        if ([child respondsToSelector:@selector(accessibilityFrame)] &&
            NSPointInRect(point, [child accessibilityFrame])) return child;
    }
    id hit = [super accessibilityHitTest:point];
    if ([hit isKindOfClass:[SBPageElement class]] &&
        ((SBPageElement *)hit).pageRole == SB_AX_HEADING &&
        !((SBPageElement *)hit).actions) {
        for (SBPageElement *child in self.accessibilityVisibleChildren) {
            if ([child isKindOfClass:[SBPageElement class]] && child.pageRole == SB_AX_LINK &&
                (child.actions & SB_AX_PRESS) && NSPointInRect(point, child.accessibilityFrame))
                return child;
        }
    }
    return hit;
}
@end

@implementation SBViewerWindow
- (id)accessibilityFocusedUIElement {
    return self.focusedChild ?: [super accessibilityFocusedUIElement];
}
- (id)accessibilityHitTest:(NSPoint)point {
    for (id child in self.popup.accessibilityChildren) {
        if ([child respondsToSelector:@selector(accessibilityFrame)] &&
            NSPointInRect(point, [child accessibilityFrame])) return child;
    }
    id hit = [super accessibilityHitTest:point];
    if ([hit isKindOfClass:[SBPageElement class]] &&
        ((SBPageElement *)hit).pageRole == SB_AX_HEADING &&
        !((SBPageElement *)hit).actions)
        return [self.contentView accessibilityHitTest:point];
    return hit;
}
@end

SDL_Window *viewer_mac_window(viewer *app, const char *title) {
    @autoreleasepool {
        NSRect content = NSMakeRect(0, 0, VIEWER_INITIAL_WIDTH, VIEWER_INITIAL_HEIGHT);
        SBViewerWindow *native = [[SBViewerWindow alloc]
            initWithContentRect:content
            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskResizable |
                      NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
            backing:NSBackingStoreBuffered defer:NO];
        if (!native) return NULL;
        native.releasedWhenClosed = NO;
        SBViewerContentView *view = [[SBViewerContentView alloc] initWithFrame:content];
        view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        native.contentView = view;
        [native center];
        SDL_PropertiesID props = SDL_CreateProperties();
        if (!props) return NULL;
        /* SDL also uses its requested size when the minimum is applied,
         * even when the wrapped NSWindow already has the right frame. */
        bool configured = SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_COCOA_WINDOW_POINTER,
                                                  (__bridge void *)native) &&
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, VIEWER_INITIAL_WIDTH) &&
            SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, VIEWER_INITIAL_HEIGHT) &&
            SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true) &&
            SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true) &&
            SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true);
        SDL_Window *window = configured ? SDL_CreateWindowWithProperties(props) : NULL;
        SDL_DestroyProperties(props);
        if (!window) return NULL;
        native.wakeEvent = SDL_RegisterEvents(1);
        native.sdlWindowID = SDL_GetWindowID(window);
        if (!native.wakeEvent || !SDL_SetWindowTitle(window, title && *title ? title : "srvrBrowser") ||
            !SDL_ShowWindow(window)) {
            SDL_DestroyWindow(window);
            [native close];
            return NULL;
        }
        app->mac_window = (__bridge_retained void *)native;
        return window;
    }
}

void viewer_mac_set_focus(NSWindow *window, NSAccessibilityElement *child) {
    @autoreleasepool {
        if ([window isKindOfClass:[SBViewerWindow class]])
            ((SBViewerWindow *)window).focusedChild = child;
    }
}

void viewer_mac_set_popup(NSWindow *window, NSAccessibilityElement *popup) {
    @autoreleasepool {
        if ([window isKindOfClass:[SBViewerWindow class]])
            ((SBViewerWindow *)window).popup = popup;
    }
}

void viewer_mac_wake(NSWindow *window) {
    @autoreleasepool {
        if (![window isKindOfClass:[SBViewerWindow class]]) return;
        SBViewerWindow *native = (SBViewerWindow *)window;
        if (!native.wakeEvent) return;
        SDL_Event event = {0};
        event.type = native.wakeEvent;
        event.user.windowID = native.sdlWindowID;
        SDL_PushEvent(&event);
    }
}

void viewer_mac_close(viewer *app) {
    @autoreleasepool {
        if (!app || !app->mac_window) return;
        SBViewerWindow *native = (__bridge_transfer SBViewerWindow *)app->mac_window;
        app->mac_window = NULL;
        native.focusedChild = nil;
        native.popup = nil;
        native.wakeEvent = 0;
        [native close];
    }
}
