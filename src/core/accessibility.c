#include "core/internal.h"

/* Group descendants that supply a caption with their semantic owner. A
 * nested interactive element still gets its own entry and action target. */
static sb_ax_role classify(const sb_node *n, bool grouped) {
    if (!n->tag) return grouped ? SB_AX_NONE : SB_AX_TEXT;
    if (n->checkbox) return SB_AX_CHECKBOX;
    if (n->field) return SB_AX_FIELD;
    if (n->choice) return SB_AX_SELECT;
    if (n->button) return SB_AX_BUTTON;
    if (n->href && !strcmp(n->tag, "a")) return SB_AX_LINK;
    if (n->tag[0] == 'h' && n->tag[1] >= '1' && n->tag[1] <= '6' && !n->tag[2])
        return SB_AX_HEADING;
    if (!grouped && !strcmp(n->tag, "img")) return SB_AX_IMAGE;
    return SB_AX_NONE;
}

static int collect(const sb_document *doc, sb_ax_index *index, size_t parent,
                   bool grouped, unsigned depth) {
    if (depth > 129) return -1;
    for (size_t i = doc->nodes[parent].first; i; i = doc->nodes[i].next) {
        if (i >= doc->count) return -1;
        const sb_node *node = &doc->nodes[i];
        if (!index->boxes[i].w || !index->boxes[i].h) continue;
        sb_ax_role role = classify(node, grouped);
        if (role != SB_AX_NONE) {
            if (index->count >= doc->count) return -1;
            index->entries[i].role = role;
            index->order[index->count++] = i;
        }
        bool caption = grouped || role == SB_AX_HEADING || role == SB_AX_LINK ||
                       (node->labeled_control && index->boxes[node->labeled_control].w);
        if (node->first && !sb_control_node(node) &&
            collect(doc, index, i, caption, depth + 1)) return -1;
    }
    return 0;
}

int sb_view_ax_prepare(sb_view *v) {
    if (!v || v->dispatching) return -1;
    v->error = NULL;
    if (v->layout.ax.count) return 0;
    size_t count = v->doc.count;
    if (!count || !v->layout.width) return sb_fail(v, "layout required for accessibility");
    sb_ax_index index = {.arena.view = v};
    if (count > SIZE_MAX / sizeof(*index.entries) || count > SIZE_MAX / sizeof(*index.boxes) ||
        count > SIZE_MAX / sizeof(*index.order))
        return sb_fail(v, "accessibility index too large");
    index.entries = sb_alloc(&index.arena, count * sizeof(*index.entries));
    index.boxes = sb_alloc(&index.arena, count * sizeof(*index.boxes));
    index.order = sb_alloc(&index.arena, count * sizeof(*index.order));
    if (!index.entries || !index.boxes || !index.order || sb_ax_geometry(v, index.boxes)) goto fail;
    index.entries[0].role = SB_AX_DOCUMENT;
    index.boxes[0] = (sb_ax_box){0, 0, v->layout.width, v->layout.height};
    index.order[index.count++] = 0;
    if (collect(&v->doc, &index, 0, false, 0) ||
        sb_ax_names(v, index.boxes, index.entries, &index.arena)) goto fail;

    /* Whitespace and decorative images have no separate spoken content. */
    size_t kept = 0;
    for (size_t i = 0; i < index.count; ++i) {
        size_t node = index.order[i];
        sb_ax_entry *entry = &index.entries[node];
        if (!entry->name) entry->name = "";
        if (!*entry->name && (entry->role == SB_AX_IMAGE || entry->role == SB_AX_TEXT)) {
            entry->role = SB_AX_NONE;
            continue;
        }
        index.order[kept++] = node;
    }
    index.count = kept;
    v->layout.ax = index;
    return 0;
fail:
    sb_release(&index.arena);
    return sb_fail(v, "cannot prepare accessibility index");
}

size_t sb_view_ax_count(const sb_view *v) {
    return v ? v->layout.ax.count : 0;
}

int sb_view_ax_get(const sb_view *v, sb_ax_handle handle, sb_ax_node *out) {
    if (!v || !out || handle.owner != v || handle.document != v->parses ||
        handle.node >= v->doc.count || !v->layout.ax.count) return -1;
    const sb_ax_entry *entry = &v->layout.ax.entries[handle.node];
    if (entry->role == SB_AX_NONE) return -1;
    const sb_node *n = &v->doc.nodes[handle.node];
    sb_ax_box box = v->layout.ax.boxes[handle.node];
    sb_ax_node result = {.handle = handle, .role = entry->role, .name = entry->name,
                         .value = "", .x = box.x, .y = box.y, .w = box.w, .h = box.h,
                         .enabled = !n->disabled, .focused = handle.node && v->focused == handle.node};
    switch (entry->role) {
        case SB_AX_HEADING: result.level = n->tag[1] - '0'; break;
        case SB_AX_FIELD:
            result.value = n->field->data;
            result.actions = SB_AX_FOCUS | (n->readonly ? 0 : SB_AX_EDIT);
            break;
        case SB_AX_SELECT:
            if (n->choice->selected < n->choice->count)
                result.value = n->choice->options[n->choice->selected].label;
            result.actions = SB_AX_FOCUS | SB_AX_PRESS | SB_AX_CHOOSE;
            break;
        case SB_AX_CHECKBOX:
            result.checked = n->checked;
            result.actions = SB_AX_FOCUS | SB_AX_PRESS;
            break;
        case SB_AX_LINK: case SB_AX_BUTTON:
            result.actions = SB_AX_FOCUS | SB_AX_PRESS;
            break;
        default: break;
    }
    if (!result.enabled || (result.actions && sb_view_focus_y(v, handle.node) < 0))
        result.actions = 0;
    *out = result;
    return 0;
}

int sb_view_ax_at(const sb_view *v, size_t index, sb_ax_node *out) {
    if (index >= sb_view_ax_count(v)) return -1;
    sb_ax_handle handle = {v, v->parses, v->layout.ax.order[index]};
    return sb_view_ax_get(v, handle, out);
}

int sb_view_ax_focus(sb_view *v, sb_ax_handle handle) {
    sb_ax_node node;
    if (sb_view_ax_get(v, handle, &node) || !(node.actions & SB_AX_FOCUS)) return -1;
    return sb_view_focus(v, handle.node);
}

int sb_view_ax_activate(sb_view *v, sb_ax_handle handle) {
    sb_ax_node node;
    if (sb_view_ax_get(v, handle, &node) || !(node.actions & SB_AX_PRESS)) return -1;
    return sb_view_activate(v, handle.node);
}

int sb_view_ax_choose(sb_view *v, sb_ax_handle handle, size_t option) {
    sb_ax_node node;
    if (sb_view_ax_get(v, handle, &node) || !(node.actions & SB_AX_CHOOSE)) return -1;
    return sb_view_choose(v, handle.node, option);
}
