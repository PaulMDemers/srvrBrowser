#include "core/internal.h"
#include "core/grapheme.h"
#include <stdlib.h>

struct sb_chunk {
    sb_chunk *next;
    size_t size, cursor;
    _Alignas(max_align_t) unsigned char data[];
};

int sb_fail(sb_view *v, const char *message) {
    if (v && !v->error) v->error = message;
    return -1;
}

void *sb_alloc(sb_arena *arena, size_t bytes) {
    const size_t alignment = _Alignof(max_align_t);
    sb_view *v = arena->view;
    sb_chunk *c = arena->chunks;
    if (!bytes) bytes = 1;
    size_t padding = c ? (alignment - c->cursor % alignment) % alignment : 0;
    if (!c || padding > c->size - c->cursor || bytes > c->size - c->cursor - padding) {
        size_t remaining = v->limits.memory_bytes - v->used;
        if (remaining < sizeof(*c) || bytes > remaining - sizeof(*c)) {
            sb_fail(v, "view memory limit exceeded");
            return NULL;
        }
        size_t size = bytes < 4096 && remaining - sizeof(*c) >= 4096 ? 4096 : bytes;
        c = calloc(1, sizeof(*c) + size);
        if (!c) {
            sb_fail(v, "out of memory");
            return NULL;
        }
        c->size = size;
        c->next = arena->chunks;
        arena->chunks = c;
        v->used += sizeof(*c) + size;
        if (v->used > v->peak_used) v->peak_used = v->used;
        padding = 0;
    }
    c->cursor += padding + bytes;
    return c->data + (c->cursor - bytes);
}

char *sb_copy(sb_arena *arena, const char *bytes, size_t n) {
    if (n == SIZE_MAX) {
        sb_fail(arena->view, "string length overflow");
        return NULL;
    }
    char *s = sb_alloc(arena, n + 1);
    if (s && n) memcpy(s, bytes, n);
    return s;
}

void sb_release(sb_arena *arena) {
    while (arena->chunks) {
        sb_chunk *c = arena->chunks;
        arena->chunks = c->next;
        arena->view->used -= sizeof(*c) + c->size;
        free(c);
    }
}

static void *grow(sb_arena *arena, void *items, size_t *capacity, size_t limit, size_t unit) {
    size_t n = *capacity ? *capacity * 2 : 32;
    if (n > limit) n = limit;
    if (n <= *capacity || n > SIZE_MAX / unit) {
        sb_fail(arena->view, "array capacity overflow");
        return NULL;
    }
    void *next = sb_alloc(arena, n * unit);
    if (!next) return NULL;
    if (items) memcpy(next, items, *capacity * unit);
    *capacity = n;
    return next;
}

sb_node *sb_add_node(sb_document *doc, size_t parent, const char *tag) {
    sb_view *v = doc->arena.view;
    if (doc->count >= v->limits.nodes) {
        sb_fail(v, "node limit exceeded");
        return NULL;
    }
    if (doc->count == doc->capacity) {
        /* Avoid reserving most of a small view budget for unused DOM
         * slots. Later growth still observes the full configured node cap. */
        size_t limit = v->limits.nodes;
        if (!doc->capacity && limit > 16 && (v->limits.memory_bytes - v->used) / sizeof(sb_node) < 64)
            limit = 16;
        sb_node *nodes = grow(&doc->arena, doc->nodes, &doc->capacity, limit, sizeof(*nodes));
        if (!nodes) return NULL;
        doc->nodes = nodes;
    }
    size_t i = doc->count++;
    sb_node *node = &doc->nodes[i];
    *node = (sb_node){.parent = parent, .tag = tag, .text = "", .id = "",
                      .classes = "", .inline_css = ""};
    if (i) {
        sb_node *p = &doc->nodes[parent];
        if (p->last) doc->nodes[p->last].next = i;
        else p->first = i;
        p->last = i;
    }
    return node;
}

sb_command *sb_emit(sb_layout *layout, sb_op op) {
    sb_view *v = layout->arena.view;
    if (layout->count >= v->limits.commands) {
        sb_fail(v, "paint command limit exceeded");
        return NULL;
    }
    if (layout->count == layout->capacity) {
        sb_command *commands = grow(&layout->arena, layout->commands, &layout->capacity,
                                   v->limits.commands, sizeof(*commands));
        if (!commands) return NULL;
        layout->commands = commands;
    }
    sb_command *cmd = &layout->commands[layout->count++];
    cmd->op = op;
    return cmd;
}

sb_limits sb_default_limits(void) {
    return (sb_limits){1024 * 1024, 16384, 128, 1024, 65536, 32 * 1024 * 1024};
}

sb_view *sb_view_create(sb_measure_fn measure, void *context, const sb_limits *limits) {
    sb_limits bounds = limits ? *limits : sb_default_limits();
    if (!measure || bounds.depth > 128 || bounds.memory_bytes < sizeof(sb_view)) return NULL;
    sb_view *v = calloc(1, sizeof(*v));
    if (!v) return NULL;
    v->limits = bounds;
    v->replacements.view = v;
    v->layout.zoom = 100;
    v->peak_used = v->used = sizeof(*v);
    v->measure = measure;
    v->boundaries = sb_grapheme_boundaries;
    v->context = context;
    return v;
}

void sb_document_attach(sb_view *view, sb_document_ref *ref) {
    *ref = (sb_document_ref){.view = view, .next = view->references, .link = &view->references};
    if (ref->next) ref->next->link = &ref->next;
    view->references = ref;
}

void sb_document_detach(sb_document_ref *ref) {
    if (!ref->view) return;
    *ref->link = ref->next;
    if (ref->next) ref->next->link = ref->link;
    *ref = (sb_document_ref){0};
}

static void retire_document(sb_view *view) {
    while (view->references) sb_document_detach(view->references);
    sb_release(&view->replacements);
    sb_release(&view->doc.arena);
}

void sb_view_destroy(sb_view *v) {
    if (!v || v->dispatching) return;
    sb_release(&v->layout.ax.arena);
    sb_release(&v->layout.arena);
    retire_document(v);
    free(v);
}

static int prepare_layout(sb_layout *layout, const sb_document *doc) {
    /* CSS propagates the root background to the viewport, or the first
     * visible body background when the root background is transparent. */
    layout->canvas_source = 0;
    if (doc->count && doc->nodes[0].style.display != SB_NONE) {
        if (sb_paints_background(&doc->nodes[0].style)) {
            layout->canvas_source = 1;
        } else {
            for (size_t i = doc->nodes[0].first; i; i = doc->nodes[i].next) {
                const sb_node *n = &doc->nodes[i];
                if (n->tag && !strcmp(n->tag, "body")) {
                    if (n->style.display != SB_NONE && sb_paints_background(&n->style))
                        layout->canvas_source = i + 1;
                    break;
                }
            }
        }
    }
    if (sb_build_layout(layout, doc) || sb_order_layers(layout)) return -1;
    sb_view *v = layout->arena.view;
    if (v->boundaries) {
        size_t i = 0;
        /* A character reference in preformatted text can restore CRLF
         * after input normalization. GB3 keeps the pair together. */
        while (i < layout->text_length && (unsigned char)layout->plain_text[i] < 128 &&
               layout->plain_text[i] != '\r') ++i;
        if (i < layout->text_length) {
            layout->graphemes = sb_alloc(&layout->arena, layout->text_length + 1);
            if (!layout->graphemes) return -1;
            if (v->boundaries(layout->plain_text, layout->text_length, layout->graphemes))
                return sb_fail(v, "cannot segment text into grapheme clusters");
        }
    }
    return sb_index_interactions(layout, doc);
}

static int load_document(sb_view *v, const void *bytes, size_t length,
                         int (*parse)(sb_document *, const unsigned char *, size_t)) {
    if (!v || v->dispatching) return -1;
    v->error = NULL;
    if (!bytes && length) return sb_fail(v, parse == sb_parse ? "missing HTML bytes" : "missing XHTML bytes");
    if (length > v->limits.input_bytes) return sb_fail(v, "input byte limit exceeded");
    sb_document doc = {.arena.view = v, .title = ""};
    if (parse(&doc, bytes ? bytes : "", length)) {
        sb_release(&doc.arena);
        return sb_fail(v, "document parse failed");
    }
    return sb_commit_document(v, &doc, v->layout.width);
}

int sb_view_load_html(sb_view *v, const void *bytes, size_t length) {
    return load_document(v, bytes, length, sb_parse);
}
int sb_view_load_xhtml(sb_view *v, const void *bytes, size_t length) {
    return load_document(v, bytes, length, sb_parse_xhtml);
}

/* Consumes the candidate even on failure. No old view state is freed
 * until styles, layout and the interaction index are complete. */
int sb_commit_document(sb_view *v, sb_document *doc, int width) {
    sb_layout layout = {.arena.view = v, .width = width, .zoom = v->layout.zoom};
    if (v->dispatching || sb_style_for_viewport(doc, width, layout.zoom) ||
        (width && prepare_layout(&layout, doc)) || v->error) {
        sb_release(&layout.arena);
        sb_release(&doc->arena);
        return sb_fail(v, "document load failed");
    }
    sb_release(&v->layout.ax.arena);
    sb_release(&v->layout.arena);
    retire_document(v);
    v->doc = *doc;
    *doc = (sb_document){0};
    v->layout = layout;
    v->focused = v->pressed_button = 0;
    v->composing = false;
    v->field_scroll = 0;
    v->anchor = v->focus = 0;
    v->parses++;
    if (layout.width) v->reflows++;
    return 0;
}

/* If a selected run's source becomes hidden, identical replacement text in
 * another node must not silently inherit the old selection. */
static int selection_hidden(const sb_view *v, const sb_document *doc) {
    size_t begin = v->anchor < v->focus ? v->anchor : v->focus;
    size_t end = v->anchor < v->focus ? v->focus : v->anchor;
    if (begin == end) return 0;
    for (size_t i = 0; i < v->layout.count; i++) {
        const sb_command *c = &v->layout.commands[i];
        size_t length, node, steps = 0;
        if (c->op != SB_TEXT || !c->text || c->text_offset == SIZE_MAX ||
            c->text_offset >= end) continue;
        length = strlen(c->text);
        if (c->text_offset <= begin && length <= begin - c->text_offset) continue;
        node = c->node;
        if (node >= doc->count || doc->nodes[node].style.invisible) return 1;
        for (;;) {
            if (doc->nodes[node].style.display == SB_NONE) return 1;
            if (!node) break;
            if (++steps > doc->count) return 1;
            node = doc->nodes[node].parent;
            if (node >= doc->count) return 1;
        }
    }
    return 0;
}

/* Publish only after the candidate document styles have been installed.
 * The caller supplies whether visibility could have changed. */
static void publish_layout(sb_view *v, sb_layout next, bool check_visibility) {
    int clear_selection = check_visibility && selection_hidden(v, &v->doc);
    if (v->layout.text_length != next.text_length ||
        (next.text_length && memcmp(v->layout.plain_text, next.plain_text, next.text_length)))
        clear_selection = 1;
    if (clear_selection) v->anchor = v->focus = 0;
    sb_release(&v->layout.ax.arena);
    sb_release(&v->layout.arena);
    v->layout = next;
    v->pressed_button = 0;
    if (v->focused && sb_view_focus_y(v, v->focused) < 0) sb_change_focus(v, 0);
    sb_field_scroll(v);
    if (next.width) ++v->reflows;
}

/* Publish the candidate only after its style and layout succeed. A checkbox
 * click may still be cancelled. Text edits and choices always commit. */
static int control_state_begin(sb_view *v, size_t target, bool choice, size_t selected,
                               sb_field *edit, sb_control_transaction *tx) {
    *tx = (sb_control_transaction){.scratch = {.view = v}, .target = target, .choice = choice};
    tx->old_checked = v->doc.nodes[target].checked;
    if (choice) tx->old_selected = v->doc.nodes[target].choice->selected;
    if (!edit && !v->doc.has_checked && !v->doc.has_validity) {
        if (choice) v->doc.nodes[target].choice->selected = selected;
        else v->doc.nodes[target].checked = !tx->old_checked;
        return 0;
    }
    v->error = NULL;
    if (v->doc.count > SIZE_MAX / sizeof(*v->doc.nodes))
        return sb_fail(v, "document node array too large");
    sb_document shadow = v->doc;
    sb_layout next = {.arena.view = v, .width = v->layout.width, .zoom = v->layout.zoom};
    shadow.nodes = sb_alloc(&tx->scratch, v->doc.count * sizeof(*shadow.nodes));
    if (!shadow.nodes) goto fail;
    memcpy(shadow.nodes, v->doc.nodes, v->doc.count * sizeof(*shadow.nodes));
    sb_choice proposed;
    if (edit) shadow.nodes[target].field = edit;
    else if (choice) {
        proposed = *shadow.nodes[target].choice;
        proposed.selected = selected;
        shadow.nodes[target].choice = &proposed;
    } else shadow.nodes[target].checked = !tx->old_checked;
    if (sb_style_for_viewport(&shadow, next.width, next.zoom) ||
        (next.width && prepare_layout(&next, &shadow)) || v->error) goto fail;
    if (edit) shadow.nodes[target].field = v->doc.nodes[target].field;
    else if (choice) shadow.nodes[target].choice = v->doc.nodes[target].choice;
    tx->clear_selection = selection_hidden(v, &shadow) ||
        v->layout.text_length != next.text_length ||
        (next.text_length && memcmp(v->layout.plain_text, next.plain_text, next.text_length));
    tx->previous = v->layout;
    tx->old_nodes = shadow.nodes;
    tx->old_has_checked = v->doc.has_checked;
    tx->old_has_validity = v->doc.has_validity;
    tx->old_has_placeholder = v->doc.has_placeholder;
    tx->old_anchor = v->anchor;
    tx->old_focus = v->focus;
    if (tx->clear_selection) v->anchor = v->focus = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        sb_style old = v->doc.nodes[i].style;
        v->doc.nodes[i].style = shadow.nodes[i].style;
        shadow.nodes[i].style = old;
    }
    if (edit) *v->doc.nodes[target].field = *edit;
    else if (choice) v->doc.nodes[target].choice->selected = selected;
    else v->doc.nodes[target].checked = !tx->old_checked;
    v->doc.has_checked = shadow.has_checked;
    v->doc.has_validity = shadow.has_validity;
    v->doc.has_placeholder = shadow.has_placeholder;
    v->layout = next;
    tx->active = true;
    return 0;
fail:
    sb_release(&next.arena);
    sb_release(&tx->scratch);
    return sb_fail(v, "control style update failed");
}

int sb_checkbox_begin(sb_view *v, size_t target, sb_control_transaction *tx) {
    return control_state_begin(v, target, false, 0, NULL, tx);
}

int sb_choice_begin(sb_view *v, size_t target, size_t selected, sb_control_transaction *tx) {
    return control_state_begin(v, target, true, selected, NULL, tx);
}

int sb_field_begin(sb_view *v, sb_field *candidate, sb_control_transaction *tx) {
    return control_state_begin(v, v->focused, false, 0, candidate, tx);
}

void sb_control_end(sb_view *v, sb_control_transaction *tx, bool commit) {
    if (!tx->active) {
        if (!commit) {
            if (tx->choice) v->doc.nodes[tx->target].choice->selected = tx->old_selected;
            else v->doc.nodes[tx->target].checked = tx->old_checked;
        }
        return;
    }
    if (!commit) {
        sb_release(&v->layout.ax.arena);
        sb_release(&v->layout.arena);
        v->layout = tx->previous;
        for (size_t i = 0; i < v->doc.count; ++i)
            v->doc.nodes[i].style = tx->old_nodes[i].style;
        if (tx->choice) v->doc.nodes[tx->target].choice->selected = tx->old_selected;
        else v->doc.nodes[tx->target].checked = tx->old_checked;
        v->doc.has_checked = tx->old_has_checked;
        v->doc.has_validity = tx->old_has_validity;
        v->doc.has_placeholder = tx->old_has_placeholder;
        if (tx->clear_selection) {
            v->anchor = tx->old_anchor;
            v->focus = tx->old_focus;
        }
    } else {
        sb_release(&tx->previous.ax.arena);
        sb_release(&tx->previous.arena);
        v->pressed_button = 0;
        if (v->focused && sb_view_focus_y(v, v->focused) < 0) sb_change_focus(v, 0);
        sb_field_scroll(v);
        if (v->layout.width) ++v->reflows;
    }
    sb_release(&tx->scratch);
}

/* A first assignment of "" creates the class attribute. Its reflected
 * string was already empty, but [class] and [class=""] now match. */
static bool same_class(const sb_node *target, const char *classes, bool removed) {
    if (removed) {
        if (target->mutation_classes) return target->classes_removed;
        for (const sb_attr *a = target->attributes; a; a = a->next)
            if (!strcmp(a->name, "class")) return false;
        return true;
    }
    if (!classes) return true;
    if (target->mutation_classes && target->classes_removed) return false;
    if (strcmp(classes, target->classes)) return false;
    if (*classes || target->mutation_classes) return true;
    for (const sb_attr *a = target->attributes; a; a = a->next)
        if (!strcmp(a->name, "class")) return true;
    return false;
}

/* Replace an eligible element's class or its original sole text child. Stage
 * every owned replacement in a fresh arena so old and candidate layouts can
 * coexist until style, layout and interaction preparation have succeeded. */
int sb_document_update_many(sb_view *v, const sb_document_change *changes, size_t count) {
    if (!v || v->dispatching) return -1;
    v->error = NULL;
    for (sb_document_ref *ref = v->references; ref; ref = ref->next)
        if (ref->busy) return sb_fail(v, "document is busy");
    bool changed = false;
    for (size_t i = 0; i < count; ++i) {
        size_t element = changes[i].element;
        const char *classes = changes[i].classes, *text = changes[i].text;
        if (text ? !sb_text_update_target(&v->doc, element) :
                   !sb_class_update_target(&v->doc, element))
            return sb_fail(v, "unsupported document update");
        for (size_t j = 0; j < i; ++j)
            if (changes[j].element == element) return sb_fail(v, "duplicate document update");
        const sb_node *target = &v->doc.nodes[element];
        size_t child = target->mutation_text_node ? target->mutation_text_node : target->first;
        if (!same_class(target, classes, changes[i].classes_removed) ||
            (classes && changes[i].class_order_set && changes[i].classes_appended != target->classes_appended) ||
            (text && strcmp(text, v->doc.nodes[child].text))) changed = true;
    }
    if (!changed) return 0;
    if (v->doc.count > SIZE_MAX / sizeof(*v->doc.nodes))
        return sb_fail(v, "document node array too large");

    sb_arena scratch = {.view = v}, replacements = {.view = v};
    sb_layout next = {.arena.view = v, .width = v->layout.width, .zoom = v->layout.zoom};
    sb_document shadow = v->doc;
    v->dispatching = true;
    shadow.nodes = sb_alloc(&scratch, v->doc.count * sizeof(*shadow.nodes));
    if (!shadow.nodes) goto fail;
    memcpy(shadow.nodes, v->doc.nodes, v->doc.count * sizeof(*shadow.nodes));
    for (size_t i = 0; i < count; ++i) {
        size_t element = changes[i].element;
        const char *classes = changes[i].classes, *text = changes[i].text;
        if (classes || changes[i].classes_removed) {
            shadow.nodes[element].classes = changes[i].classes_removed ? "" : classes;
            shadow.nodes[element].mutation_classes = true;
            shadow.nodes[element].classes_removed = changes[i].classes_removed;
            if (changes[i].classes_removed) shadow.nodes[element].classes_appended = false;
            else if (changes[i].class_order_set) shadow.nodes[element].classes_appended = changes[i].classes_appended;
            else if (v->doc.nodes[element].classes_removed ||
                     (!v->doc.nodes[element].mutation_classes && !*v->doc.nodes[element].classes)) {
                bool found = false;
                for (const sb_attr *a = v->doc.nodes[element].attributes; a; a = a->next)
                    if (!strcmp(a->name, "class")) { found = true; break; }
                if (!found || v->doc.nodes[element].classes_removed) shadow.nodes[element].classes_appended = true;
            }
        }
        if (text) {
            size_t child = shadow.nodes[element].mutation_text_node ?
                           shadow.nodes[element].mutation_text_node : shadow.nodes[element].first;
            shadow.nodes[element].mutation_text_node = child;
            shadow.nodes[child].text = text;
            shadow.nodes[child].mutation_text = true;
            shadow.nodes[element].first = shadow.nodes[element].last = *text ? child : 0;
        }
    }
    for (size_t i = 0; i < shadow.count; ++i) {
        sb_node *node = &shadow.nodes[i];
        if (node->mutation_classes) {
            node->classes = sb_copy(&replacements, node->classes, strlen(node->classes));
            if (!node->classes) goto fail;
        }
        if (node->mutation_text) {
            node->text = sb_copy(&replacements, node->text, strlen(node->text));
            if (!node->text) goto fail;
        }
    }
    if (sb_style_for_viewport(&shadow, next.width, next.zoom) ||
        (next.width && prepare_layout(&next, &shadow)) || v->error) goto fail;
    memcpy(v->doc.nodes, shadow.nodes, v->doc.count * sizeof(*shadow.nodes));
    v->doc.has_media = shadow.has_media;
    v->doc.has_checked = shadow.has_checked;
    v->doc.has_validity = shadow.has_validity;
    v->doc.has_placeholder = shadow.has_placeholder;
    sb_release(&scratch);
    sb_arena previous = v->replacements;
    v->replacements = replacements;
    publish_layout(v, next, true);
    sb_release(&previous);
    v->dispatching = false;
    return 0;

fail:
    sb_release(&next.arena);
    sb_release(&replacements);
    sb_release(&scratch);
    v->dispatching = false;
    return sb_fail(v, "document update failed");
}

int sb_document_update(sb_view *v, size_t element, const char *classes, const char *text) {
    sb_document_change change = {.element = element, .classes = classes, .text = text};
    return sb_document_update_many(v, &change, 1);
}

static int reflow(sb_view *v, int width, int zoom) {
    sb_arena scratch = {.view = v};
    sb_document shadow;
    const sb_document *document;
    sb_layout next;
    if (!v || v->dispatching) return -1;
    v->error = NULL;
    if (!v->doc.count || width < 1) return sb_fail(v, "load a page and supply a positive width");
    if (width == v->layout.width && zoom == v->layout.zoom) return 0;
    next = (sb_layout){.arena.view = v, .width = width, .zoom = zoom};
    document = &v->doc;
    if (v->doc.has_media) {
        if (v->doc.count > SIZE_MAX / sizeof(*v->doc.nodes))
            return sb_fail(v, "document node array too large");
        shadow = v->doc;
        shadow.nodes = sb_alloc(&scratch, v->doc.count * sizeof(*shadow.nodes));
        if (!shadow.nodes) goto fail;
        memcpy(shadow.nodes, v->doc.nodes, v->doc.count * sizeof(*shadow.nodes));
        if (sb_style_for_viewport(&shadow, width, zoom)) goto fail;
        document = &shadow;
    }
    if (prepare_layout(&next, document) || v->error) goto fail;
    bool check_visibility = document == &shadow;
    if (check_visibility) {
        for (size_t i = 0; i < v->doc.count; i++) v->doc.nodes[i].style = shadow.nodes[i].style;
        v->doc.has_checked = shadow.has_checked;
        v->doc.has_validity = shadow.has_validity;
        v->doc.has_placeholder = shadow.has_placeholder;
    }
    sb_release(&scratch);
    publish_layout(v, next, check_visibility);
    return 0;
fail:
    sb_release(&next.arena);
    sb_release(&scratch);
    return sb_fail(v, "page layout failed");
}

int sb_view_zoom(const sb_view *v) { return v ? v->layout.zoom : 0; }
int sb_view_set_zoom(sb_view *v, int percent) {
    if (!v || v->dispatching) return -1;
    v->error = NULL;
    if (percent < 50 || percent > 300)
        return sb_fail(v, "zoom must be between 50 and 300 percent");
    if (!v->layout.width) {
        v->layout.zoom = percent;
        return 0;
    }
    return reflow(v, v->layout.width, percent);
}
int sb_view_layout(sb_view *v, int width) {
    return reflow(v, width, sb_view_zoom(v));
}
int sb_view_height(const sb_view *v) { return v ? v->layout.height : 0; }
const char *sb_view_title(const sb_view *v) { return v && v->doc.title ? v->doc.title : ""; }
const char *sb_view_error(const sb_view *v) {
    if (!v) return "missing view";
    return v->error ? v->error : "";
}
