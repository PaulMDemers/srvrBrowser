#include "core/internal.h"
#include <assert.h>
#include <srvr_browser/accessibility.h>
#include <stdio.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80)
            width += 8;
    return (sb_metrics){width, size, 4};
}
static sb_ax_node find_ax(const sb_view *v, sb_ax_role role, const char *name) {
    sb_ax_node node;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        assert(!sb_view_ax_at(v, i, &node));
        if (node.role == role && node.name && !strcmp(node.name, name))
            return node;
    }
    fprintf(stderr, "missing accessibility role %d name %s\n", role, name);
    assert(0);
    return (sb_ax_node){0};
}
static size_t index_ax(const sb_view *v, sb_ax_role role, const char *name) {
    sb_ax_node node;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        assert(!sb_view_ax_at(v, i, &node));
        if (node.role == role && node.name && !strcmp(node.name, name))
            return i;
    }
    return SIZE_MAX;
}
static int has_ax(const sb_view *v, sb_ax_role role, const char *name) {
    sb_ax_node node;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        assert(!sb_view_ax_at(v, i, &node));
        if (node.role == role && node.name && !strcmp(node.name, name))
            return 1;
    }
    return 0;
}
typedef struct {
    size_t target;
    bool cancel;
    unsigned clicks;
    bool reentry;
    unsigned reentries;
    sb_ax_handle field, select;
} event_log;
static unsigned observe(void *context, const sb_view *v, const sb_event *event) {
    event_log *log = context;
    if (event->type == SB_CLICK && event->target == log->target && event->phase == SB_AT_TARGET) {
        ++log->clicks;
        assert(sb_view_ax_prepare((sb_view *)v) == -1);
        if (log->cancel)
            return SB_PREVENT_DEFAULT;
    }
    if (log->reentry && event->phase == SB_AT_TARGET &&
        (event->type == SB_INPUT || event->type == SB_CHANGE)) {
        assert(sb_view_ax_set_text((sb_view *)v, log->field, "reentered") == -1);
        assert(sb_view_ax_choose((sb_view *)v, log->select, 0) == -1);
        ++log->reentries;
    }
    return 0;
}
static void semantic_test(void) {
    const char html[] =
        "<title>Accessible page</title><style>"
        "#clip {width:24px; height:50px; overflow:hidden; position:relative}"
        "#outside {position:absolute;left:100px;top:0}"
        "#hidden {display:none} @media (max-width:300px){#responsive{display:none}}"
        "</style><body><h1>Night guide</h1><p>Start here <a href='#end'>Har<span>bor</span></a></p>"
        "<img src='missing.bmp' alt='Mountain at night'><img src='missing.bmp' alt=''>"
        "<label for=site>Viewing</label><label for=site>spot</label><input id=site value='Cedar'>"
        "<label for=sky>Conditions</label><select id=sky aria-label='Sky cover'>"
        "<option value=clear>Clear</option><option value=cloudy selected>Cloudy</option><option disabled>Blocked</option></select><select disabled aria-label=Locked><option>Locked</option></select>"
        "<label for=moon>Moon visible</label><input id=moon type=checkbox>"
        "<input id=disabled type=checkbox disabled aria-label='Unavailable'>"
        "<button id=send>Send</button><h2 id=responsive>Further reading</h2>"
        "<h3><span>First</span> <em>Second</em><br>Third</h3>"
        "<div id=hidden><a href='#end'>Secret</a></div>"
        "<div id=clip><a href='#end'>Longword</a>"
        "<a id=outside href='#end'>Outside</a></div><p id=end>End</p></body>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 400));
    assert(sb_view_ax_count(v) == 0 && !sb_view_ax_prepare(v));
    sb_ax_node doc;
    assert(!sb_view_ax_at(v, 0, &doc) && doc.role == SB_AX_DOCUMENT && doc.handle.node == 0);
    sb_ax_node heading = find_ax(v, SB_AX_HEADING, "Night guide");
    sb_ax_node link = find_ax(v, SB_AX_LINK, "Harbor");
    sb_ax_node image = find_ax(v, SB_AX_IMAGE, "Mountain at night");
    sb_ax_node field = find_ax(v, SB_AX_FIELD, "Viewing spot");
    sb_ax_node select = find_ax(v, SB_AX_SELECT, "Sky cover");
    sb_ax_node locked = find_ax(v, SB_AX_SELECT, "Locked");
    sb_ax_node check = find_ax(v, SB_AX_CHECKBOX, "Moon visible");
    sb_ax_node disabled = find_ax(v, SB_AX_CHECKBOX, "Unavailable");
    sb_ax_node button = find_ax(v, SB_AX_BUTTON, "Send");
    sb_ax_node responsive = find_ax(v, SB_AX_HEADING, "Further reading");
    sb_ax_node partial = find_ax(v, SB_AX_LINK, "Longword");
    sb_ax_node split_heading = find_ax(v, SB_AX_HEADING, "First Second Third");
    assert(heading.level == 1 && responsive.level == 2 && split_heading.level == 3 && image.w > 0 &&
           image.h > 0);
    assert(index_ax(v, SB_AX_HEADING, "Night guide") < index_ax(v, SB_AX_LINK, "Harbor") &&
           index_ax(v, SB_AX_LINK, "Harbor") < index_ax(v, SB_AX_IMAGE, "Mountain at night") &&
           index_ax(v, SB_AX_IMAGE, "Mountain at night") <
               index_ax(v, SB_AX_FIELD, "Viewing spot") &&
           index_ax(v, SB_AX_FIELD, "Viewing spot") < index_ax(v, SB_AX_SELECT, "Sky cover") &&
           index_ax(v, SB_AX_SELECT, "Sky cover") < index_ax(v, SB_AX_CHECKBOX, "Moon visible") &&
           index_ax(v, SB_AX_CHECKBOX, "Moon visible") < index_ax(v, SB_AX_BUTTON, "Send"));
    int images = 0;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        sb_ax_node item;
        assert(!sb_view_ax_at(v, i, &item));
        if (item.role == SB_AX_IMAGE)
            ++images;
    }
    assert(images == 1); /* Empty alt is decorative. */
    assert(has_ax(v, SB_AX_TEXT, "Start here"));
    assert(!has_ax(v, SB_AX_TEXT, "Harbor") && !has_ax(v, SB_AX_TEXT, "Night guide") &&
           !has_ax(v, SB_AX_TEXT, "Viewing") && !has_ax(v, SB_AX_LINK, "Secret") &&
           !has_ax(v, SB_AX_LINK, "Outside"));
    assert(partial.w > 0 && partial.w <= 24 && partial.h > 0);
    assert(field.enabled && !strcmp(field.value, "Cedar") &&
           field.actions == (SB_AX_FOCUS | SB_AX_EDIT));
    assert(select.enabled && !strcmp(select.value, "Cloudy") &&
           select.actions == (SB_AX_FOCUS | SB_AX_PRESS | SB_AX_CHOOSE));
    assert(check.enabled && !check.checked && check.actions == (SB_AX_FOCUS | SB_AX_PRESS));
    assert(!disabled.enabled && !disabled.actions && sb_view_ax_focus(v, disabled.handle) == -1 &&
           sb_view_ax_activate(v, disabled.handle) == -1);
    assert(button.enabled && button.actions == (SB_AX_FOCUS | SB_AX_PRESS));
    assert(!sb_view_ax_focus(v, check.handle));
    assert(!sb_view_ax_get(v, check.handle, &check) && check.focused);
    event_log log = {.target = check.handle.node, .cancel = true};
    sb_view_set_event_handler(v, observe, &log);
    assert(sb_view_ax_activate(v, check.handle) == SB_HANDLED);
    assert(log.clicks == 1 && !sb_view_checked(v, check.handle.node));
    log.cancel = false;
    assert(sb_view_ax_activate(v, check.handle) == SB_HANDLED);
    assert(log.clicks == 2 && !sb_view_ax_get(v, check.handle, &check) && check.checked);
    assert(sb_view_ax_set_text(v, field.handle, "unfocused") == -1);
    assert(sb_view_ax_set_text(v, check.handle, "unsupported") == -1);
    assert(sb_view_ax_choose(v, field.handle, 0) == -1);
    assert(sb_view_ax_choose(v, locked.handle, 0) == -1);
    assert(sb_view_ax_choose(v, select.handle, 2) == -1);
    assert(sb_view_ax_choose(v, select.handle, 99) == -1);
    assert(!sb_view_ax_focus(v, field.handle));
    assert(!sb_view_field_select(v, 1, 3));
    size_t anchor, focus;
    assert(sb_view_ax_set_text(v, field.handle, "\xc0\x80") == -1);
    assert(!sb_view_field_selection(v, field.handle.node, &anchor, &focus) && anchor == 1 &&
           focus == 3 && !strcmp(sb_view_field_value(v, field.handle.node), "Cedar"));
    log.field = field.handle;
    log.select = select.handle;
    log.reentry = true;
    assert(!sb_view_ax_set_text(v, field.handle, "Pine") && log.reentries > 0);
    assert(!sb_view_ax_get(v, field.handle, &field) && field.focused &&
           !strcmp(field.value, "Pine"));
    assert(!sb_view_ax_focus(v, select.handle));
    unsigned previous_reentries = log.reentries;
    assert(!sb_view_ax_choose(v, select.handle, 0) && log.reentries > previous_reentries);
    assert(!sb_view_ax_get(v, select.handle, &select) && !strcmp(select.value, "Clear"));
    assert(sb_view_ax_activate(v, select.handle) == SB_OPEN_PICKER);
    assert(!sb_view_ax_focus(v, link.handle) &&
           sb_view_ax_activate(v, link.handle) == SB_FOLLOW_LINK);

    sb_ax_handle saved = field.handle, mobile = responsive.handle, old_button = button.handle;
    sb_view *other = sb_view_create(measure, NULL, NULL);
    assert(other && !sb_view_load_html(other, "<button>Other</button>", 22) &&
           !sb_view_layout(other, 400) && !sb_view_ax_prepare(other));
    sb_ax_node wrong_view;
    assert(sb_view_ax_get(other, saved, &wrong_view) == -1 &&
           sb_view_ax_focus(other, saved) == -1 && sb_view_ax_activate(other, saved) == -1);
    sb_view_destroy(other);
    assert(!sb_view_set_zoom(v, 110) && !sb_view_ax_count(v));
    assert(sb_view_ax_get(v, saved, &field) == -1);
    size_t memory_limit = v->limits.memory_bytes;
    v->limits.memory_bytes = v->used;
    assert(sb_view_ax_prepare(v) == -1 && !sb_view_ax_count(v));
    assert(!strcmp(sb_view_field_value(v, saved.node), "Pine"));
    v->limits.memory_bytes = memory_limit;
    assert(!sb_view_ax_prepare(v) && !sb_view_ax_get(v, saved, &field));
    assert(!strcmp(field.value, "Pine"));
    assert(!sb_view_layout(v, 250) && !sb_view_ax_count(v) && !sb_view_ax_prepare(v));
    assert(sb_view_ax_get(v, mobile, &responsive) == -1 && !sb_view_ax_get(v, saved, &field));
    assert(!sb_view_layout(v, 400) && !sb_view_ax_prepare(v) &&
           !sb_view_ax_get(v, mobile, &responsive));
    size_t input_limit = v->limits.input_bytes;
    v->limits.input_bytes = 1;
    assert(sb_view_load_html(v, "<p>new</p>", 10) == -1);
    assert(!sb_view_ax_get(v, saved, &field) && !strcmp(field.value, "Pine"));
    v->limits.input_bytes = input_limit;
    assert(!sb_view_load_html(v, html, strlen(html)));
    assert(sb_view_ax_get(v, saved, &field) == -1 && sb_view_ax_activate(v, old_button) == -1);
    assert(!sb_view_ax_prepare(v) && sb_view_ax_get(v, saved, &field) == -1 &&
           sb_view_ax_activate(v, old_button) == -1);
    sb_ax_node replacement = find_ax(v, SB_AX_BUTTON, "Send");
    assert(replacement.handle.node == old_button.node &&
           replacement.handle.document != old_button.document);
    sb_view_destroy(v);
}
static void image_test(void) {
    static uint32_t pixel = 0x123456;
    const char html[] = "<img src=a alt='Named picture'><img src=b alt=''>"
                        "<a href='#end'><img src=c alt='Picture link'></a>"
                        "<img src=missing alt='Fallback picture'><p id=end>End</p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    int assigned = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        sb_node *node = &v->doc.nodes[i];
        if (node->src && strcmp(node->src, "missing") != 0) {
            node->pixels = &pixel;
            node->image_width = node->image_height = 1;
            ++assigned;
        }
    }
    assert(assigned == 3 && !sb_view_layout(v, 400));
    int images = 0;
    for (size_t i = 0; i < v->layout.count; ++i)
        images += v->layout.commands[i].op == SB_IMAGE;
    assert(images == 3 && !sb_view_ax_prepare(v));
    assert(has_ax(v, SB_AX_IMAGE, "Named picture"));
    assert(has_ax(v, SB_AX_IMAGE, "Fallback picture"));
    assert(has_ax(v, SB_AX_LINK, "Picture link"));
    assert(!has_ax(v, SB_AX_IMAGE, "Picture link"));
    images = 0;
    for (size_t i = 0; i < sb_view_ax_count(v); ++i) {
        sb_ax_node node;
        assert(!sb_view_ax_at(v, i, &node));
        images += node.role == SB_AX_IMAGE;
    }
    assert(images == 2);
    sb_view_destroy(v);
}
int main(void) {
    semantic_test();
    image_test();
    puts("Accessibility tests passed");
    return 0;
}
