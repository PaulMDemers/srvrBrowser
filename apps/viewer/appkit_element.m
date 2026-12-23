#include "appkit.h"
#include <string.h>

static NSString *page_string(const char *text) {
    if (!text) return @"";
    NSString *value = [NSString stringWithUTF8String:text];
    return value ? value : @"";
}

/* Field values are bounded by the core to 1024 UTF-8 bytes. Resolve the
 * handle every time: retained AppKit elements can outlive their document. */
static NSString *field_string(SBPageElement *element, sb_ax_node *node) {
    if (!viewer_mac_live_field(element, node) || !node->value) return nil;
    return [NSString stringWithUTF8String:node->value];
}

/* Resolve the handle for every query; native elements can outlive a page. */
static BOOL live_required_control(SBPageElement *element) {
    if (![NSThread isMainThread] || element.isOption ||
        (element.pageRole != SB_AX_FIELD && element.pageRole != SB_AX_CHECKBOX &&
         element.pageRole != SB_AX_SELECT)) return NO;
    viewer *app = element.app;
    if (!app || app->quit || !app->mac_window) return NO;
    if (!sb_view_ax_count(app->view) && (app->mac_refreshing || sb_view_ax_prepare(app->view)))
        return NO;
    sb_ax_node node;
    return !sb_view_ax_get(app->view, element.handle, &node) && node.role == element.pageRole;
}

static BOOL valid_field_input(id value) {
    if (![value isKindOfClass:[NSString class]]) return NO;
    NSString *text = value;
    if (text.length > 1024) return NO;
    NSData *utf8 = [text dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    const char *bytes = text.UTF8String;
    return utf8 && utf8.length <= 1024 && bytes && strlen(bytes) == utf8.length;
}

static BOOL field_range(NSString *text, NSRange range, BOOL composed,
                        size_t *start, size_t *end) {
    NSUInteger length = text.length;
    if (range.location == NSNotFound || range.location > length ||
        range.length > length - range.location) return NO;
    NSUInteger limit = range.location + range.length;
    if (composed) {
        if ((range.location < length &&
             [text rangeOfComposedCharacterSequenceAtIndex:range.location].location != range.location) ||
            (limit < length && [text rangeOfComposedCharacterSequenceAtIndex:limit].location != limit))
            return NO;
    }
    NSData *prefix = [[text substringToIndex:range.location]
        dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    NSData *through = [[text substringToIndex:limit]
        dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if (!prefix || !through) return NO;
    *start = prefix.length;
    *end = through.length;
    return YES;
}

static NSRange field_selection(SBPageElement *element, NSString *text) {
    size_t anchor, focus;
    if (sb_view_field_selection(element.app->view, element.handle.node, &anchor, &focus))
        return NSMakeRange(NSNotFound, 0);
    const char *bytes = text.UTF8String;
    size_t length = strlen(bytes);
    if (anchor > length || focus > length) return NSMakeRange(NSNotFound, 0);
    size_t start = anchor < focus ? anchor : focus, end = anchor < focus ? focus : anchor;
    NSString *prefix = [[NSString alloc] initWithBytes:bytes length:start encoding:NSUTF8StringEncoding];
    NSString *selected = [[NSString alloc] initWithBytes:bytes + start length:end - start
                                                 encoding:NSUTF8StringEncoding];
    if (!prefix || !selected) return NSMakeRange(NSNotFound, 0);
    return NSMakeRange(prefix.length, selected.length);
}
static NSAccessibilityRole page_role(sb_ax_role role) {
    switch (role) {
        case SB_AX_DOCUMENT: return NSAccessibilityGroupRole;
        case SB_AX_HEADING:
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
            if (@available(macOS 26.0, *)) return NSAccessibilityHeadingRole;
#endif
            return NSAccessibilityStaticTextRole;
        case SB_AX_TEXT: return NSAccessibilityStaticTextRole;
        case SB_AX_LINK: return NSAccessibilityLinkRole;
        case SB_AX_IMAGE: return NSAccessibilityImageRole;
        case SB_AX_CHECKBOX: return NSAccessibilityCheckBoxRole;
        case SB_AX_FIELD: return NSAccessibilityTextFieldRole;
        case SB_AX_SELECT: return NSAccessibilityPopUpButtonRole;
        case SB_AX_BUTTON: return NSAccessibilityButtonRole;
        case SB_AX_NONE: return NSAccessibilityUnknownRole;
    }
    return NSAccessibilityUnknownRole;
}

@implementation SBPageElement
- (void)updateNode:(const sb_ax_node *)node {
    if (!node) return;
    self.handle = node->handle;
    self.pageRole = node->role;
    self.actions = node->actions;
    self.pageFocused = node->focused != 0;
    [super setAccessibilityRole:page_role(node->role)];
    [super setAccessibilityLabel:page_string(node->name)];
    [super setAccessibilityEnabled:node->enabled != 0];
    [super setAccessibilityRoleDescription:
        node->role == SB_AX_HEADING && node->level >= 1 && node->level <= 6
            ? [NSString stringWithFormat:@"heading level %d", node->level] : nil];
    switch (node->role) {
        case SB_AX_TEXT:
        case SB_AX_HEADING:
            [super setAccessibilityValue:page_string(node->name)];
            break;
        case SB_AX_CHECKBOX:
            [super setAccessibilityValue:@(node->checked != 0)];
            break;
        case SB_AX_SELECT:
            [super setAccessibilityValue:page_string(node->value)];
            break;
        default:
            [super setAccessibilityValue:nil];
            break;
    }
}
- (BOOL)accessibilityPerformPress {
    unsigned action = self.isOption ? SB_AX_CHOOSE : SB_AX_PRESS;
    return self.app && (self.actions & action) && viewer_mac_action(self, action, NULL);
}
- (BOOL)accessibilityPerformShowMenu {
    return self.app && !self.isOption && self.pageRole == SB_AX_SELECT &&
           (self.actions & SB_AX_PRESS) && viewer_mac_action(self, SB_AX_PRESS, NULL);
}
- (void)setAccessibilityFocused:(BOOL)focused {
    if (focused && self.app && (self.actions & SB_AX_FOCUS))
        (void)viewer_mac_action(self, SB_AX_FOCUS, NULL);
}
- (BOOL)isAccessibilityFocused { return self.app && self.pageFocused; }
- (BOOL)isAccessibilityRequired {
    return live_required_control(self) && sb_view_required(self.app->view, self.handle.node) != 0;
}
- (id)accessibilityValue {
    if (self.pageRole != SB_AX_FIELD) return [super accessibilityValue];
    sb_ax_node node;
    return field_string(self, &node);
}
- (NSInteger)accessibilityNumberOfCharacters {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    return text ? (NSInteger)text.length : 0;
}
- (NSRange)accessibilitySelectedTextRange {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    return text ? field_selection(self, text) : NSMakeRange(NSNotFound, 0);
}
- (NSArray<NSValue *> *)accessibilitySelectedTextRanges {
    NSRange range = self.accessibilitySelectedTextRange;
    return range.location == NSNotFound ? nil : @[[NSValue valueWithRange:range]];
}
- (NSString *)accessibilitySelectedText {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    if (!text) return nil;
    NSRange range = field_selection(self, text);
    return range.location == NSNotFound ? nil : [text substringWithRange:range];
}
- (NSString *)accessibilityStringForRange:(NSRange)range {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    size_t start, end;
    if (!text || !field_range(text, range, NO, &start, &end)) return nil;
    return [text substringWithRange:range];
}
- (NSRange)accessibilityRangeForIndex:(NSInteger)index {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    if (!text || index < 0 || (NSUInteger)index >= text.length)
        return NSMakeRange(NSNotFound, 0);
    return [text rangeOfComposedCharacterSequenceAtIndex:(NSUInteger)index];
}
- (NSRange)accessibilityRangeForLine:(NSInteger)line {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    return text && line == 0 ? NSMakeRange(0, text.length) : NSMakeRange(NSNotFound, 0);
}
- (NSInteger)accessibilityLineForIndex:(NSInteger)index {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    return text && index >= 0 && (NSUInteger)index <= text.length ? 0 : NSNotFound;
}
- (NSInteger)accessibilityInsertionPointLineNumber {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    return text && field_selection(self, text).location != NSNotFound ? 0 : NSNotFound;
}
- (NSRange)accessibilityVisibleCharacterRange {
    sb_ax_node node;
    return field_string(self, &node) ? viewer_mac_visible_range(self) : NSMakeRange(NSNotFound, 0);
}
- (NSRange)accessibilityRangeForPosition:(NSPoint)point {
    sb_ax_node node;
    return field_string(self, &node) ? viewer_mac_range_at_point(self, point) : NSMakeRange(NSNotFound, 0);
}
- (NSRect)accessibilityFrameForRange:(NSRange)range {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    size_t start, end;
    if (!text || !field_range(text, range, YES, &start, &end)) return NSZeroRect;
    return viewer_mac_range_rect(self, start, end);
}
- (void)setAccessibilitySelectedTextRange:(NSRange)range {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    size_t start, end;
    if (text && node.focused && (self.actions & node.actions & SB_AX_FOCUS) &&
        field_range(text, range, YES, &start, &end))
        (void)viewer_mac_select(self, start, end);
}
- (void)setAccessibilitySelectedText:(NSString *)value {
    sb_ax_node node;
    NSString *text = field_string(self, &node);
    if (!text || !node.focused || !(self.actions & node.actions & SB_AX_EDIT) ||
        !valid_field_input(value)) return;
    size_t start, end;
    if (!field_range(text, field_selection(self, text), YES, &start, &end)) return;
    (void)viewer_mac_insert(self, value.UTF8String);
}
- (void)setAccessibilityValue:(id)value {
    if (!self.app || self.isOption || self.pageRole != SB_AX_FIELD ||
        !(self.actions & SB_AX_EDIT) || !valid_field_input(value)) return;
    NSString *text = value;
    (void)viewer_mac_action(self, SB_AX_EDIT, text.UTF8String);
}
- (BOOL)isAccessibilitySelectorAllowed:(SEL)selector {
    if (selector == @selector(setAccessibilityRequired:)) return NO;
    if (selector == @selector(isAccessibilityRequired)) return live_required_control(self);
    if (selector == @selector(setAccessibilitySelectedTextRanges:) ||
        selector == @selector(setAccessibilityNumberOfCharacters:) ||
        selector == @selector(setAccessibilityInsertionPointLineNumber:) ||
        selector == @selector(setAccessibilityVisibleCharacterRange:)) return NO;
    if (selector == @selector(accessibilityPerformPress))
        return self.app && (self.actions & (self.isOption ? SB_AX_CHOOSE : SB_AX_PRESS));
    if (selector == @selector(accessibilityPerformShowMenu))
        return self.app && !self.isOption && self.pageRole == SB_AX_SELECT &&
               (self.actions & SB_AX_PRESS);
    if (selector == @selector(setAccessibilityFocused:)) {
        if (self.pageRole == SB_AX_FIELD) {
            sb_ax_node node;
            return field_string(self, &node) && (self.actions & node.actions & SB_AX_FOCUS);
        }
        return self.app && (self.actions & SB_AX_FOCUS);
    }
    if (selector == @selector(setAccessibilityValue:)) {
        sb_ax_node node;
        return field_string(self, &node) && (self.actions & node.actions & SB_AX_EDIT);
    }
    if (selector == @selector(setAccessibilitySelectedTextRange:)) {
        sb_ax_node node;
        return field_string(self, &node) && node.focused &&
               (self.actions & node.actions & SB_AX_FOCUS);
    }
    if (selector == @selector(setAccessibilitySelectedText:)) {
        sb_ax_node node;
        return field_string(self, &node) && node.focused &&
               (self.actions & node.actions & SB_AX_EDIT);
    }
    if (selector == @selector(accessibilityNumberOfCharacters) ||
        selector == @selector(accessibilitySelectedText) ||
        selector == @selector(accessibilitySelectedTextRange) ||
        selector == @selector(accessibilitySelectedTextRanges) ||
        selector == @selector(accessibilityStringForRange:) ||
        selector == @selector(accessibilityRangeForIndex:) ||
        selector == @selector(accessibilityRangeForLine:) ||
        selector == @selector(accessibilityLineForIndex:) ||
        selector == @selector(accessibilityInsertionPointLineNumber) ||
        selector == @selector(accessibilityVisibleCharacterRange) ||
        selector == @selector(accessibilityRangeForPosition:) ||
        selector == @selector(accessibilityFrameForRange:)) {
        sb_ax_node node;
        return field_string(self, &node) != nil;
    }
    return [super isAccessibilitySelectorAllowed:selector];
}
@end
