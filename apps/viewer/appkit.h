#ifndef SB_VIEWER_APPKIT_H
#define SB_VIEWER_APPKIT_H
#include "viewer.h"

SDL_Window *viewer_mac_window(viewer *app, const char *title);
void viewer_mac_refresh(viewer *app);
void viewer_mac_detach(viewer *app);
void viewer_mac_close(viewer *app);

#ifdef __OBJC__
#import <AppKit/AppKit.h>

@interface SBPageElement : NSAccessibilityElement
@property(nonatomic) sb_ax_handle handle;
@property(nonatomic, assign) viewer *app;
@property(nonatomic) sb_ax_role pageRole;
@property(nonatomic) unsigned actions;
@property(nonatomic) BOOL pageFocused;
@property(nonatomic) size_t optionIndex;
@property(nonatomic) BOOL isOption;
@property(nonatomic, copy) NSString *lastFieldValue;
@property(nonatomic) size_t lastAnchor;
@property(nonatomic) size_t lastFocus;
- (void)updateNode:(const sb_ax_node *)node;
@end

void viewer_mac_set_focus(NSWindow *window, NSAccessibilityElement *child);
void viewer_mac_set_popup(NSWindow *window, NSAccessibilityElement *popup);
void viewer_mac_wake(NSWindow *window);
BOOL viewer_mac_action(SBPageElement *element, unsigned action, const char *text);
BOOL viewer_mac_live_field(SBPageElement *element, sb_ax_node *node);
BOOL viewer_mac_select(SBPageElement *element, size_t start, size_t end);
BOOL viewer_mac_insert(SBPageElement *element, const char *text);
NSRange viewer_mac_visible_range(SBPageElement *element);
NSRange viewer_mac_range_at_point(SBPageElement *element, NSPoint point);
NSRect viewer_mac_range_rect(SBPageElement *element, size_t start, size_t end);
#endif
#endif
