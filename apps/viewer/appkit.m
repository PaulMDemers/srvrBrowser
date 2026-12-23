#include "appkit.h"

static BOOL begin_action(viewer *app) {
    app->mac_refreshing = true;
    if (app->mac_before_action && app->mac_before_action(app->mac_action_context)) {
        app->mac_refreshing = false;
        return NO;
    }
    return YES;
}

/* The SDL event loop, AppKit callbacks and the browser view share the main
 * thread. No pointers to browser data travel through the wake event. */
BOOL viewer_mac_action(SBPageElement *element, unsigned action, const char *text) {
    if (![NSThread isMainThread]) return NO;
    viewer *app = element.app;
    if (!app || !app->mac_window || app->mac_refreshing || !(element.actions & action)) return NO;
    if (element.isOption && (!app->picker.opened || app->picker_target != element.handle.node))
        return NO;
    /* A resize can reflow the view between two presentations. Rebuild the
     * portable index before resolving the existing document handle. */
    if (!sb_view_ax_count(app->view) && sb_view_ax_prepare(app->view)) return NO;
    if (!begin_action(app)) return NO;
    int result = viewer_ax_action(app, element.handle, action, text, element.optionIndex);
    app->mac_refreshing = false;
    if (app->dirty || app->loading) viewer_mac_wake((__bridge NSWindow *)app->mac_window);
    return result == 0;
}

/* Read from the live field even when a client requests several changes
 * between frames. The last presented value is only a notification baseline. */
BOOL viewer_mac_live_field(SBPageElement *element, sb_ax_node *node) {
    if (![NSThread isMainThread] || !node || element.pageRole != SB_AX_FIELD) return NO;
    viewer *app = element.app;
    if (!app || app->quit || !app->mac_window) return NO;
    if (!sb_view_ax_count(app->view) && (app->mac_refreshing || sb_view_ax_prepare(app->view)))
        return NO;
    return !sb_view_ax_get(app->view, element.handle, node) && node->role == SB_AX_FIELD;
}

static BOOL change_selection(SBPageElement *element, size_t start, size_t end, const char *text) {
    sb_ax_node node;
    if (!viewer_mac_live_field(element, &node) || !node.focused ||
        !(node.actions & element.actions & (text ? SB_AX_EDIT : SB_AX_FOCUS))) return NO;
    viewer *app = element.app;
    if (app->mac_refreshing || !app->ui.active || app->finding || app->editing != node.handle.node)
        return NO;
    if (!begin_action(app)) return NO;
    int result = text ? sb_view_field_insert(app->view, text)
                      : sb_view_field_select(app->view, start, end);
    if (!result) {
        /* The core validates the edit before clearing preedit. Reuse the
         * host focus path to reveal the caret and synchronize SDL input. */
        app->reveal_field = true;
        result = viewer_ax_action(app, node.handle, SB_AX_FOCUS, NULL, 0);
        viewer_mac_wake((__bridge NSWindow *)app->mac_window);
    }
    app->mac_refreshing = false;
    return !result;
}

BOOL viewer_mac_select(SBPageElement *element, size_t start, size_t end) {
    return change_selection(element, start, end, NULL);
}

BOOL viewer_mac_insert(SBPageElement *element, const char *text) {
    return text && change_selection(element, 0, 0, text);
}

/* Invalidate before releasing the tree. An accessibility client can retain
 * a child long after a document or even its viewer has gone away. */
static void disconnect_element(SBPageElement *element) {
    element.app = NULL;
    element.actions = 0;
    element.lastFieldValue = nil;
    element.pageFocused = NO;
    for (SBPageElement *child in element.accessibilityChildren)
        disconnect_element(child);
    element.accessibilityChildren = @[];
    element.accessibilityVisibleChildren = @[];
    element.accessibilityParent = nil;
    element.accessibilityEnabled = NO;
    NSAccessibilityPostNotification(element, NSAccessibilityUIElementDestroyedNotification);
}

static void clear_page(NSWindow *window) {
    viewer_mac_set_focus(window, nil);
    viewer_mac_set_popup(window, nil);
    NSView *group = window.contentView;
    for (id child in group.accessibilityChildren)
        if ([child isKindOfClass:SBPageElement.class]) disconnect_element(child);
    group.accessibilityChildren = @[];
    group.accessibilityVisibleChildren = @[];
    group.accessibilityLabel = nil;
}

void viewer_mac_detach(viewer *app) {
    @autoreleasepool {
        app->mac_refreshing = true;
        clear_page((__bridge NSWindow *)app->mac_window);
    }
}

/* Convert top-down canvas units into the content view's local points.
 * AppKit will apply window movement to this frame automatically. */
static NSRect local_rect(const viewer *app, NSView *group, struct desk_rect box) {
    if (box.w <= 0 || box.h <= 0) return NSZeroRect;
    CGFloat scale = app->host.coordinate_scale;
    CGFloat top = box.y * scale, height = box.h * scale;
    CGFloat y = group.isFlipped ? NSMinY(group.bounds) + top : NSMaxY(group.bounds) - top - height;
    return NSMakeRect(NSMinX(group.bounds) + box.x * scale, y, box.w * scale, height);
}

static NSRect page_rect(const viewer *app, NSView *group, const sb_ax_node *node) {
    struct desk_rect frame = app->page.frame;
    int offset = app->viewport.vertical.offset;
    struct desk_rect box = {node->x, node->y - offset, node->w, node->h};
    box = desk_intersect(box, (struct desk_rect){0, 0, frame.w, frame.h});
    if (box.w <= 0 || box.h <= 0) return NSZeroRect;
    box.x += frame.x;
    box.y += frame.y;
    return local_rect(app, group, box);
}

NSRect viewer_mac_range_rect(SBPageElement *element, size_t start, size_t end) {
    sb_ax_node node;
    if (!viewer_mac_live_field(element, &node)) return NSZeroRect;
    viewer *app = element.app;
    struct desk_rect text;
    if (sb_view_field_range_rect(app->view, node.handle.node, start, end,
                                 &text.x, &text.y, &text.w, &text.h)) return NSZeroRect;
    /* The text run clips to the editor. The semantic bounds also clip to
     * ancestor boxes, and page_rect clips to the current viewport. */
    text = desk_intersect(text, (struct desk_rect){node.x, node.y, node.w, node.h});
    if (text.w <= 0 || text.h <= 0) return NSZeroRect;
    NSWindow *window = (__bridge NSWindow *)app->mac_window;
    NSView *group = window.contentView;
    sb_ax_node fragment = {.x = text.x, .y = text.y, .w = text.w, .h = text.h};
    NSRect local = page_rect(app, group, &fragment);
    if (NSIsEmptyRect(local)) return NSZeroRect;
    return [window convertRectToScreen:[group convertRect:local toView:nil]];
}

/* The popup's rows are children of the select even when drawn outside its
 * bounds. Keep a stable child for each option while the popup is open. */
static BOOL update_options(viewer *app, NSView *group, SBPageElement *select) {
    struct desk_popup *picker = &app->picker;
    BOOL open = picker->opened && app->picker_target == select.handle.node;
    NSArray<SBPageElement *> *old = select.accessibilityChildren;
    BOOL changed = open != select.isAccessibilityExpanded;
    select.accessibilityExpanded = open;
    if (!open && !old.count) return changed;
    NSMutableArray *children = [NSMutableArray array];
    NSMutableArray *visible = [NSMutableArray array];
    unsigned count = open ? picker->count : 0;
    for (unsigned i = 0; i < count; ++i) {
        SBPageElement *item = i < old.count ? old[i] : [SBPageElement new];
        size_t index = picker->items[i].id - 1;
        const char *label = sb_view_option_label(app->view, select.handle.node, index);
        item.app = app;
        item.handle = select.handle;
        item.isOption = YES;
        item.optionIndex = index;
        item.accessibilityParent = select;
        item.accessibilityRole = NSAccessibilityMenuItemRole;
        item.accessibilityLabel = [NSString stringWithUTF8String:label && *label ? label : "(empty)"];
        item.accessibilityEnabled = !(picker->items[i].flags & DESK_MENU_DISABLED);
        item.actions = item.isAccessibilityEnabled ? SB_AX_CHOOSE : 0;
        BOOL selected = picker->selected == (int)i;
        if (item.isAccessibilitySelected != selected) changed = YES;
        item.accessibilitySelected = selected;
        NSRect row = local_rect(app, group, desk_popup_row(picker, i));
        if (!NSIsEmptyRect(row)) {
            [visible addObject:item];
            NSRect parent = select.accessibilityFrameInParentSpace;
            row = NSOffsetRect(row, -parent.origin.x, -parent.origin.y);
        }
        item.accessibilityFrameInParentSpace = row;
        [children addObject:item];
    }
    for (NSUInteger i = count; i < old.count; ++i) disconnect_element(old[i]);
    select.accessibilityChildren = children;
    select.accessibilityVisibleChildren = visible;
    return changed;
}

static void refresh_page(viewer *app, NSWindow *window) {
    NSView *group = window.contentView;
    sb_ax_node root;
    if (sb_view_ax_prepare(app->view) || sb_view_ax_at(app->view, 0, &root)) {
        clear_page(window);
        return;
    }
    NSMutableDictionary<NSNumber *, SBPageElement *> *previous = [NSMutableDictionary dictionary];
    SBPageElement *oldFocus = nil;
    for (SBPageElement *child in group.accessibilityChildren) {
        if (![child isKindOfClass:SBPageElement.class]) continue;
        if (child.pageFocused) oldFocus = child;
        if (child.handle.document == root.handle.document) previous[@(child.handle.node)] = child;
        else disconnect_element(child);
    }

    group.accessibilityRole = NSAccessibilityGroupRole;
    group.accessibilityElement = YES;
    group.accessibilityLabel = [NSString stringWithUTF8String:root.name];
    NSMutableArray *children = [NSMutableArray array];
    NSMutableArray *visible = [NSMutableArray array];
    NSMutableArray *changes = [NSMutableArray array];
    SBPageElement *focused = nil, *popup = nil;
    BOOL layoutChanged = NO, announce = NO, selectionChanged = NO;
    size_t count = sb_view_ax_count(app->view);
    for (size_t i = 1; i < count; ++i) {
        sb_ax_node node;
        if (sb_view_ax_at(app->view, i, &node)) continue;
        NSNumber *key = @(node.handle.node);
        SBPageElement *child = previous[key];
        id oldValue = node.role == SB_AX_FIELD ? child.lastFieldValue : child.accessibilityValue;
        if (child) [previous removeObjectForKey:key];
        else {
            child = [SBPageElement new];
            child.app = app;
            child.accessibilityParent = group;
            layoutChanged = YES;
        }
        if (!app->ui.active || app->finding) {
            node.focused = 0;
            node.actions = 0;
        }
        if (app->loading && node.role == SB_AX_BUTTON) node.actions &= ~SB_AX_PRESS;
        [child updateNode:&node];
        NSRect box = page_rect(app, group, &node);
        if (!NSEqualRects(box, child.accessibilityFrameInParentSpace)) layoutChanged = YES;
        child.accessibilityFrameInParentSpace = box;
        if (!NSIsEmptyRect(box)) [visible addObject:child];
        if (node.role == SB_AX_SELECT) {
            if (update_options(app, group, child)) layoutChanged = YES;
            if (child.isAccessibilityExpanded) popup = child;
        }
        if (node.role == SB_AX_FIELD) {
            child.lastFieldValue = child.accessibilityValue;
            size_t anchor, focus;
            if (!sb_view_field_selection(app->view, node.handle.node, &anchor, &focus)) {
                if (node.focused && (child.lastAnchor != anchor || child.lastFocus != focus))
                    selectionChanged = YES;
                child.lastAnchor = anchor;
                child.lastFocus = focus;
            }
        }
        if (node.focused) focused = child;
        id newValue = node.role == SB_AX_FIELD ? child.lastFieldValue : child.accessibilityValue;
        if (oldValue && ![oldValue isEqual:newValue]) [changes addObject:child];
        [children addObject:child];
    }
    /* The document itself is the group. Use its otherwise unused child
     * key for the viewer's read-only submission result below the page. */
    if (app->form_notice[0] && !app->finding) {
        SBPageElement *notice = previous[@0];
        if (!notice) {
            notice = [SBPageElement new];
            notice.app = app;
            notice.accessibilityParent = group;
            layoutChanged = YES;
        } else [previous removeObjectForKey:@0];
        id oldValue = notice.accessibilityValue;
        sb_ax_node status = {.handle = root.handle, .role = SB_AX_TEXT,
                             .name = app->form_notice, .enabled = 1};
        [notice updateNode:&status];
        int top = app->page.frame.y + app->page.frame.h;
        struct desk_rect bar = {0, top, app->host.canvas.width, app->host.canvas.height - top};
        notice.accessibilityFrameInParentSpace = local_rect(app, group, bar);
        [children addObject:notice];
        [visible addObject:notice];
        announce = ![oldValue isEqual:notice.accessibilityValue];
    }
    for (SBPageElement *child in previous.allValues) disconnect_element(child);
    group.accessibilityChildren = children;
    group.accessibilityVisibleChildren = visible;
    viewer_mac_set_popup(window, popup);
    viewer_mac_set_focus(window, focused);
    if (layoutChanged || previous.count)
        NSAccessibilityPostNotification(group, NSAccessibilityLayoutChangedNotification);
    if (focused != oldFocus)
        NSAccessibilityPostNotification(focused ?: (id)group, NSAccessibilityFocusedUIElementChangedNotification);
    for (SBPageElement *child in changes)
        NSAccessibilityPostNotification(child, NSAccessibilityValueChangedNotification);
    if (selectionChanged)
        NSAccessibilityPostNotification(focused, NSAccessibilitySelectedTextChangedNotification);
    if (announce)
        NSAccessibilityPostNotificationWithUserInfo(NSApp, NSAccessibilityAnnouncementRequestedNotification,
            @{NSAccessibilityAnnouncementKey: [children.lastObject accessibilityValue],
              NSAccessibilityPriorityKey: @(NSAccessibilityPriorityMedium)});
}

void viewer_mac_refresh(viewer *app) {
    @autoreleasepool {
        if (app->mac_refreshing) return;
        app->mac_refreshing = true;
        refresh_page(app, (__bridge NSWindow *)app->mac_window);
        app->mac_refreshing = false;
    }
}
