#include <math.h>
#include "binding.h"
#include "core/utf8.h"
#include <stdlib.h>
#include <string.h>

static bool attach(program *p, void *owner) {
    sb_view *view = owner;
    if (!view || !view->doc.count)
        return js_fail(&p->s, SB_SCRIPT_INVALID, 0, "expected a committed document");
    dom_binding *dom = js_reserve(p, 1, sizeof(*dom), 0);
    if (!dom) return false;
    sb_document_attach(view, &dom->ref);
    p->host.context = dom;
    return true;
}

static void detach(void *context) {
    dom_binding *dom = context;
    sb_document_detach(&dom->ref);
    dom_free_listeners(dom);
    dom_free_timers(dom);
    dom_drop_jobs(dom);
    for (size_t i = 0; i < dom->change_count; ++i) {
        free(dom->changes[i].classes.bytes);
        free(dom->changes[i].text.bytes);
    }
    free(dom);
}

static bool valid(const void *context) {
    const dom_binding *dom = context;
    return dom->ref.view != NULL;
}

static const sb_document *document(const program *p) {
    return &binding_for(p)->ref.view->doc;
}

static dom_change *find_change(dom_binding *dom, size_t index) {
    for (size_t i = 0; i < dom->change_count; ++i)
        if (dom->changes[i].target == index) return &dom->changes[i];
    return NULL;
}

static dom_change *change_for(program *p, size_t index, size_t offset) {
    dom_binding *dom = binding_for(p);
    dom_change *change = find_change(dom, index);
    if (change) return change;
    if (dom->change_count == DOM_UPDATE_LIMIT) {
        js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "document update limit exceeded");
        return NULL;
    }
    change = &dom->changes[dom->change_count++];
    *change = (dom_change){.target = index};
    return change;
}

static const char *staged_classes(dom_binding *dom, size_t index, const sb_node *node) {
    dom_change *change = find_change(dom, index);
    return change && change->classes_removed ? "" :
           change && change->classes.bytes ? change->classes.bytes : node->classes;
}

static void discard(program *p) {
    dom_binding *dom = binding_for(p);
    for (size_t i = 0; i < dom->change_count; ++i) {
        dom_change *change = &dom->changes[i];
        p->live_bytes -= change->classes.capacity + change->text.capacity;
        free(change->classes.bytes);
        free(change->text.bytes);
        *change = (dom_change){0};
    }
    dom->change_count = 0;
}

static void export_changes(const dom_binding *dom, sb_document_change *changes) {
    for (size_t i = 0; i < dom->change_count; ++i)
        changes[i] = (sb_document_change){.element = dom->changes[i].target,
            .classes = dom->changes[i].classes.bytes, .text = dom->changes[i].text.bytes,
            .classes_removed = dom->changes[i].classes_removed,
            .classes_appended = dom->changes[i].classes_appended,
            .class_order_set = dom->changes[i].classes.bytes != NULL};
}

static void running(program *p, bool active) {
    binding_for(p)->ref.busy = active;
    if (!active && p->s.status != SB_SCRIPT_OK) {
        p->live_bytes -= dom_drop_jobs(binding_for(p));
        discard(p);
    }
}

/* During a task the caller owns its own busy flag. Other realms may
 * still be polling in the middle of a borrowed string. */
bool dom_busy(const dom_binding *dom) {
    sb_view *view = dom->ref.view;
    if (!view || view->dispatching) return true;
    for (sb_document_ref *r = view->references; r; r = r->next)
        if (r != &dom->ref && r->busy) return true;
    return false;
}

static bool can_eval(const void *context) {
    const dom_binding *dom = context;
    return !dom_busy(dom) && !dom->jobs;
}

static sb_script_status flush(program *p) {
    dom_binding *dom = binding_for(p);
    if (dom_busy(dom) || dom->jobs) return SB_SCRIPT_INVALID;
    sb_view *view = dom->ref.view;
    if (!dom->change_count) return SB_SCRIPT_OK;
    sb_document_change changes[DOM_UPDATE_LIMIT];
    export_changes(dom, changes);
    int failed = sb_document_update_many(view, changes, dom->change_count);
    discard(p);
    return failed ? SB_SCRIPT_LIMIT : SB_SCRIPT_OK;
}

/* Compare IDs directly against UTF-16 or size/fill a result. None of the
 * three operations need an intermediate copy of a potentially large tree. */
typedef struct {
    const js_string *expected;
    js_string *output;
    size_t length;
    bool mismatch;
} text_cursor;

static bool append_unit(program *p, text_cursor *c, uint16_t unit, size_t offset) {
    if (c->expected && (c->length >= c->expected->length || c->expected->units[c->length] != unit))
        c->mismatch = true;
    if (c->length == SIZE_MAX || (c->output && c->length >= c->output->length))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "document text too long");
    if (c->output) c->output->units[c->length] = unit;
    ++c->length;
    return true;
}

/* length may be SIZE_MAX for a NUL-terminated string. */
static bool append_text_n(program *p, text_cursor *c, const char *text,
                          size_t length, size_t offset) {
    size_t scalars = 0, pos = 0;
    while (pos < length && text[pos] && !c->mismatch) {
        if (!(scalars++ % 64) && !js_step(&p->s, offset)) return false;
        size_t available = 0, used = 0;
        while (available < 4 && available < length - pos && text[pos + available]) ++available;
        uint32_t cp;
        if (!js_utf8_next(text + pos, available, &used, &cp))
            return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document text");
        pos += used;
        if (cp > 0xffff) {
            cp -= 0x10000;
            if (!append_unit(p, c, (uint16_t)(0xd800 + (cp >> 10)), offset)) return false;
            cp = 0xdc00 + (cp & 0x3ff);
        }
        if (!append_unit(p, c, (uint16_t)cp, offset)) return false;
    }
    return true;
}
static bool append_text(program *p, text_cursor *c, const char *text, size_t offset) {
    return append_text_n(p, c, text, SIZE_MAX, offset);
}

static bool text_content(program *p, size_t root, text_cursor *c, size_t offset) {
    const sb_document *doc = document(p);
    dom_binding *dom = binding_for(p);
    dom_change *root_change = find_change(dom, root);
    if (root_change && root_change->text.bytes)
        return append_text(p, c, root_change->text.bytes, offset);
    for (size_t i = doc->nodes[root].first; i; i = sb_next_node(doc, root, i)) {
        if (!js_step(&p->s, offset)) return false;
        const sb_node *node = &doc->nodes[i];
        dom_change *change = find_change(dom, i);
        dom_change *parent = !node->tag ? find_change(dom, node->parent) : NULL;
        if (change && change->text.bytes) {
            if (!append_text(p, c, change->text.bytes, offset)) return false;
        } else if (!node->tag && !(parent && parent->text.bytes) &&
                   !append_text(p, c, node->text, offset)) return false;
    }
    return true;
}

/* A non-null string selects a borrowed attribute; otherwise read textContent. */
static bool string_result(program *p, const char *attribute, size_t index,
                          size_t offset, js_value *out) {
    text_cursor count = {0};
    if (!(attribute ? append_text(p, &count, attribute, offset)
                    : text_content(p, index, &count, offset))) return false;
    js_string *s = js_create_string(p, count.length, offset);
    if (!s) return false;
    js_value value = {.kind = SB_SCRIPT_STRING, .string = s};
    text_cursor copy = {.output = s};
    if (!(attribute ? append_text(p, &copy, attribute, offset)
                    : text_content(p, index, &copy, offset))) {
        js_release(p, value);
        return false;
    }
    *out = value;
    return true;
}

#define CHILDREN_BASE (SIZE_MAX / 4)
#define CLASSLIST_BASE (SIZE_MAX / 2)
#define DATASET_BASE (SIZE_MAX - SIZE_MAX / 4)
#define DOCUMENT_CHILDREN_ID (CLASSLIST_BASE - 1)

typedef struct {
    unsigned kind;
    size_t count;
    size_t nodes[];
} dom_node_list;

typedef enum { LIVE_BY_CLASS, LIVE_BY_TAG, LIVE_BY_NAME } live_filter;
typedef struct {
    unsigned kind;
    size_t root, length;
    bool document_root;
    live_filter filter;
    char names[];
} dom_live_collection;
typedef enum { LIVE_COLLECTION_COUNT, LIVE_COLLECTION_ITEM, LIVE_COLLECTION_NAMED } live_collection_op;
static bool live_collection_read(program *, const dom_live_collection *, size_t,
                                 live_collection_op, uint32_t, const js_string *, js_value *);

static bool payload_is(const void *payload, unsigned kind) {
    return payload && *(const unsigned *)payload == kind;
}
static bool node_list(js_value base) {
    void *payload = js_host_payload(base);
    if (payload_is(payload, DOM_PAYLOAD_NODELIST)) return true;
    return payload_is(payload, DOM_PAYLOAD_LIVE_COLLECTION) &&
           ((const dom_live_collection *)payload)->filter == LIVE_BY_NAME;
}

static bool class_length(program *p, size_t index, size_t offset, js_value *out);
static bool class_value(program *p, size_t index, size_t offset, js_value *out) {
    if (index >= document(p)->count || !document(p)->nodes[index].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList");
    const sb_node *node = &document(p)->nodes[index];
    dom_binding *dom = binding_for(p);
    const char *classes = staged_classes(dom, index, node);
    return string_result(p, classes, index, offset, out);
}

typedef enum { ELEMENT_FIRST, ELEMENT_LAST, ELEMENT_NEXT, ELEMENT_PREVIOUS, ELEMENT_COUNT, ELEMENT_ITEM } element_walk;

/* Follow the document's sibling links, never the backing array order. Each
 * visited node is charged so long lists can be interrupted or retired. */
static bool element_traversal(program *p, size_t index, size_t offset,
                              element_walk mode, uint32_t wanted, js_value *out) {
    const sb_document *doc = document(p);
    size_t cursor = 0, found = 0, count = 0, visited = 0;
    if (mode == ELEMENT_NEXT) cursor = doc->nodes[index].next;
    else if (mode == ELEMENT_PREVIOUS) {
        if (index) cursor = doc->nodes[doc->nodes[index].parent].first;
    } else cursor = doc->nodes[index].first;
    while (cursor) {
        if (!js_step(&p->s, offset)) return false;
        doc = document(p);
        if (cursor >= doc->count || ++visited > doc->count)
            return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document links");
        if (mode == ELEMENT_PREVIOUS && cursor == index) break;
        const sb_node *node = &doc->nodes[cursor];
        if (node->tag) {
            if (mode == ELEMENT_ITEM) {
                if (count++ == wanted) { found = cursor; break; }
            } else {
                ++count;
                found = cursor;
                if (mode == ELEMENT_FIRST || mode == ELEMENT_NEXT) break;
            }
        }
        cursor = node->next;
    }
    if (mode == ELEMENT_COUNT) {
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = (double)count};
        return true;
    }
    if (found) return js_host_object(p, found + 2, offset, out);
    *out = (js_value){.kind = SB_SCRIPT_NULL};
    return true;
}

/* Document is represented outside the element array; its only element child
 * in the supported HTML/XHTML documents is node zero. */
static bool collection_valid(program *p, size_t id) {
    if (id == DOCUMENT_CHILDREN_ID) return true;
    return id >= CHILDREN_BASE && id < DOCUMENT_CHILDREN_ID &&
           id - CHILDREN_BASE < document(p)->count && document(p)->nodes[id - CHILDREN_BASE].tag;
}
static bool collection_read(program *p, size_t id, size_t offset, element_walk mode,
                            uint32_t index, js_value *out) {
    if (!collection_valid(p, id))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid HTMLCollection receiver");
    if (id != DOCUMENT_CHILDREN_ID)
        return element_traversal(p, id - CHILDREN_BASE, offset, mode, index, out);
    if (mode == ELEMENT_COUNT) {
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = 1};
        return true;
    }
    if (index == 0) return js_host_object(p, 2, offset, out);
    *out = (js_value){.kind = SB_SCRIPT_NULL};
    return true;
}

/* Match a UTF-8 attribute name to a computed UTF-16 dataset property,
 * transforming ASCII dash-lowercase pairs without allocating another key. */
static bool dataset_key_match(program *p, const unsigned char *name, const js_string *key,
                              size_t offset, bool *equal) {
    size_t i = 0, j = 0, scalars = 0;
    *equal = false;
    while (name[i]) {
        if (!(scalars++ % 64) && !js_step(&p->s, offset)) return false;
        uint32_t cp;
        if (name[i] == '-' && name[i+1] >= 'a' && name[i+1] <= 'z') {
            cp = name[i+1] - ('a' - 'A');
            i += 2;
        } else {
            size_t available = 0, used = 0;
            while (available < 4 && name[i+available]) ++available;
            if (!js_utf8_next((const char *)name+i, available, &used, &cp))
                return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid attribute name");
            i += used;
        }
        if (cp > 0xffff) {
            cp -= 0x10000;
            if (j >= key->length || key->units[j++] != 0xd800 + (cp >> 10)) return true;
            cp = 0xdc00 + (cp & 0x3ff);
        }
        if (j >= key->length || key->units[j++] != cp) return true;
    }
    *equal = j == key->length;
    return true;
}

/* HTML data-* names map ASCII dash-lowercase pairs to camel case. */
static bool dataset_read(program *p, size_t index, const instruction *key,
                         const js_string *computed, js_value *out) {
    if (index >= document(p)->count || !document(p)->nodes[index].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, key->offset, "invalid dataset");
    const char *wanted = p->s.source + key->offset;
    size_t length = key->name.length;
    const sb_node *node = &document(p)->nodes[index];
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (!js_step(&p->s, key->offset)) return false;
        if (strncmp(a->name, "data-", 5)) continue;
        const unsigned char *name = (const unsigned char *)a->name + 5;
        if (computed) {
            bool equal;
            if (!dataset_key_match(p, name, computed, key->offset, &equal)) return false;
            if (equal) return string_result(p, a->value, index, key->offset, out);
            continue;
        }
        size_t i = 0, j = 0; bool equal = true;
        while (name[i]) {
            if (!(i % 64) && !js_step(&p->s, key->offset)) return false;
            unsigned char c = name[i++];
            if (c == '-' && name[i] >= 'a' && name[i] <= 'z') c = name[i++] - ('a' - 'A');
            if (j >= length || (unsigned char)wanted[j] != c) equal = false;
            ++j;
        }
        if (equal && j == length) return string_result(p, a->value, index, key->offset, out);
    }
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}

static bool key_is(const js_string *key, const char *ascii) {
    size_t length = strlen(ascii);
    if (key->length != length) return false;
    for (size_t i = 0; i < length; ++i)
        if (key->units[i] != (unsigned char)ascii[i]) return false;
    return true;
}
static bool read_key(program *p, size_t offset, size_t id, const js_string *key,
                     js_value *out, bool *handled) {
    *handled = id >= DATASET_BASE && id != SIZE_MAX;
    if (*handled) {
        const instruction property = {.offset = offset};
        return dataset_read(p, id - DATASET_BASE, &property, key, out);
    }
    if (id >= CLASSLIST_BASE && id < DATASET_BASE) {
        if (key_is(key, "value")) {
            *handled = true;
            return class_value(p, id - CLASSLIST_BASE, offset, out);
        }
        if (key_is(key, "length")) {
            *handled = true;
            return class_length(p, id - CLASSLIST_BASE, offset, out);
        }
    }
    return true;
}

static bool read_property(program *p, const instruction *key, size_t id, js_value base,
                          void *payload, js_value *out) {
    if (payload) {
        if (payload_is(payload, DOM_PAYLOAD_EVENT)) return dom_read_event(p, key, base, payload, out);
        if (payload_is(payload, DOM_PAYLOAD_LIVE_COLLECTION)) {
            const dom_live_collection *list = payload;
            if (list->filter == LIVE_BY_NAME && js_matches(p, key->offset, key->name.length, "forEach")) {
                *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                                  .method = JS_INTRINSIC_NODELIST_FOR_EACH, .instance = JS_INTRINSIC_NODELIST_FOR_EACH};
                if (key->token == JS_LPAREN) { out->object_receiver = true; out->object = base.object; }
                return true;
            }
            if (js_matches(p, key->offset, key->name.length, "length"))
                return live_collection_read(p, list, key->offset, LIVE_COLLECTION_COUNT, 0, NULL, out);
            if (js_matches(p, key->offset, key->name.length, "item") ||
                (list->filter != LIVE_BY_NAME && js_matches(p, key->offset, key->name.length, "namedItem"))) {
                unsigned method = js_matches(p, key->offset, key->name.length, "item") ?
                                  DOM_LIVE_COLLECTION_ITEM : DOM_LIVE_COLLECTION_NAMED_ITEM;
                *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX, .method = method};
                if (key->token == JS_LPAREN) { out->object_receiver = true; out->object = base.object; }
                return true;
            }
            return js_fail(&p->s, SB_SCRIPT_TYPE, key->offset, "unsupported HTMLCollection property");
        }
        if (!payload_is(payload, DOM_PAYLOAD_NODELIST))
            return js_fail(&p->s, SB_SCRIPT_TYPE, key->offset, "invalid host payload");
        const dom_node_list *list = payload;
        if (js_matches(p, key->offset, key->name.length, "forEach")) {
            *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = JS_INTRINSIC_FUNCTION,
                              .method = JS_INTRINSIC_NODELIST_FOR_EACH, .instance = JS_INTRINSIC_NODELIST_FOR_EACH};
            if (key->token == JS_LPAREN) { out->object_receiver = true; out->object = base.object; }
            return true;
        }
        if (js_matches(p, key->offset, key->name.length, "length")) {
            *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = (double)list->count};
            return true;
        }
        if (js_matches(p, key->offset, key->name.length, "item")) {
            *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX, .method = DOM_NODELIST_ITEM};
            if (key->token == JS_LPAREN) { out->object_receiver = true; out->object = base.object; }
            return true;
        }
        return js_fail(&p->s, SB_SCRIPT_TYPE, key->offset, "unsupported NodeList property");
    }
    size_t offset = key->offset, length = key->name.length;
    unsigned method = 0;
    if (id >= DATASET_BASE && id != SIZE_MAX)
        return dataset_read(p, id - DATASET_BASE, key, NULL, out);
    if (id >= CHILDREN_BASE && id < CLASSLIST_BASE) {
        if (!collection_valid(p, id))
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid HTMLCollection");
        if (js_matches(p, offset, length, "length"))
            return collection_read(p, id, offset, ELEMENT_COUNT, 0, out);
        if (js_matches(p, offset, length, "item") || js_matches(p, offset, length, "namedItem")) {
            unsigned method = js_matches(p, offset, length, "item") ? DOM_CHILDREN_ITEM : DOM_CHILDREN_NAMED_ITEM;
            *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX, .method = method,
                              .receiver = key->token == JS_LPAREN ? id : 0};
            return true;
        }
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported HTMLCollection property");
    }
    if (id >= CLASSLIST_BASE && id < DATASET_BASE) {
        if (id - CLASSLIST_BASE >= document(p)->count)
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList");
        if (js_matches(p, offset, length, "value"))
            return class_value(p, id - CLASSLIST_BASE, offset, out);
        if (js_matches(p, offset, length, "length"))
            return class_length(p, id - CLASSLIST_BASE, offset, out);
        if (js_matches(p, offset, length, "add")) method = DOM_CLASS_ADD;
        else if (js_matches(p, offset, length, "remove")) method = DOM_CLASS_REMOVE;
        else if (js_matches(p, offset, length, "contains")) method = DOM_CLASS_CONTAINS;
        else if (js_matches(p, offset, length, "toggle")) method = DOM_CLASS_TOGGLE;
        else if (js_matches(p, offset, length, "replace")) method = DOM_CLASS_REPLACE;
        else if (js_matches(p, offset, length, "item")) method = DOM_CLASS_ITEM;
        else if (js_matches(p, offset, length, "toString")) method = DOM_CLASS_STRING;
        if (!method) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported classList property");
        *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX, .method = method,
                          .receiver = key->token == JS_LPAREN ? id : 0};
        return true;
    }
    if (id == 1) {
        if (js_matches(p, offset, length, "parentNode") ||
            js_matches(p, offset, length, "ownerDocument")) {
            *out = (js_value){.kind = SB_SCRIPT_NULL}; return true;
        }
        if (js_matches(p, offset, length, "isConnected")) {
            *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 1}; return true;
        }
        if (js_matches(p, offset, length, "nodeType")) {
            *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = 9};
            return true;
        }
        if (js_matches(p, offset, length, "nodeName"))
            return string_result(p, "#document", 0, offset, out);
        if (js_matches(p, offset, length, "parentElement")) {
            *out = (js_value){.kind = SB_SCRIPT_NULL};
            return true;
        }
        if (js_matches(p, offset, length, "documentElement") ||
            js_matches(p, offset, length, "firstElementChild") ||
            js_matches(p, offset, length, "lastElementChild"))
            return js_host_object(p, 2, offset, out);
        if (js_matches(p, offset, length, "childElementCount")) {
            *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = 1};
            return true;
        }
        if (js_matches(p, offset, length, "children"))
            return js_host_object(p, DOCUMENT_CHILDREN_ID, offset, out);
    }
    if (id == 1 && js_matches(p, offset, length, "getElementById")) method = DOM_GET_ELEMENT;
    if (js_matches(p, offset, length, "querySelector")) method = DOM_QUERY_SELECTOR;
    if (js_matches(p, offset, length, "querySelectorAll")) method = DOM_QUERY_ALL;
    if (js_matches(p, offset, length, "getElementsByClassName")) method = DOM_GET_BY_CLASS;
    if (js_matches(p, offset, length, "getElementsByTagName")) method = DOM_GET_BY_TAG;
    if (id == 1 && js_matches(p, offset, length, "getElementsByName")) method = DOM_GET_BY_NAME;
    if (js_matches(p, offset, length, "contains")) method = DOM_NODE_CONTAINS;
    if (js_matches(p, offset, length, "getRootNode")) method = DOM_GET_ROOT_NODE;
    if (id >= 2 && js_matches(p, offset, length, "matches")) method = DOM_MATCHES;
    if (id >= 2 && js_matches(p, offset, length, "closest")) method = DOM_CLOSEST;
    if (id >= 2 && js_matches(p, offset, length, "addEventListener")) method = DOM_ADD_LISTENER;
    if (id >= 2 && js_matches(p, offset, length, "removeEventListener")) method = DOM_REMOVE_LISTENER;
    if (id >= 2 && js_matches(p, offset, length, "toggleAttribute")) method = DOM_TOGGLE_ATTRIBUTE;
    if (id >= 2 && js_matches(p, offset, length, "removeAttribute")) method = DOM_REMOVE_ATTRIBUTE;
    if (id >= 2 && js_matches(p, offset, length, "setAttribute")) method = DOM_SET_ATTRIBUTE;
    if (id >= 2 && js_matches(p, offset, length, "getAttributeNames")) method = DOM_GET_ATTRIBUTE_NAMES;
    if (id >= 2 && js_matches(p, offset, length, "hasAttributes")) method = DOM_HAS_ATTRIBUTES;
    if (id >= 2 && js_matches(p, offset, length, "getAttribute")) method = DOM_GET_ATTRIBUTE;
    if (id >= 2 && js_matches(p, offset, length, "getAttributeNS")) method = DOM_GET_ATTRIBUTE_NS;
    if (id >= 2 && js_matches(p, offset, length, "hasAttribute")) method = DOM_HAS_ATTRIBUTE;
    if (id >= 2 && js_matches(p, offset, length, "hasAttributeNS")) method = DOM_HAS_ATTRIBUTE_NS;
    if (method) {
        /* Carry the receiver across argument evaluation, which can itself
         * call another method or look up a different node. */
        *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX, .method = method,
                          .receiver = key->token == JS_LPAREN ? id : 0};
        return true;
    }
    if (id < 2 || id - 2 >= document(p)->count)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported document property");
    size_t index = id - 2;
    const sb_node *node = &document(p)->nodes[index];
    if (node->tag) {
        /* Only connected document elements have host wrappers. */
        if (js_matches(p, offset, length, "ownerDocument"))
            return js_host_object(p, 1, offset, out);
        if (js_matches(p, offset, length, "isConnected")) {
            *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 1}; return true;
        }
        if (js_matches(p, offset, length, "parentNode")) {
            if (!index) return js_host_object(p, 1, offset, out);
            size_t parent = node->parent;
            if (parent >= document(p)->count || !document(p)->nodes[parent].tag)
                return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document parent");
            return js_host_object(p, parent + 2, offset, out);
        }
        if (js_matches(p, offset, length, "nodeType")) {
            *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = 1};
            return true;
        }
        bool local_name = js_matches(p, offset, length, "localName");
        if (local_name || js_matches(p, offset, length, "tagName") ||
            js_matches(p, offset, length, "nodeName")) {
            js_value name;
            if (!string_result(p, node->tag, index, offset, &name)) return false;
            if (!local_name && !node->xml_attributes) {
                for (size_t i = 0; i < name.string->length; ++i) {
                    if (!(i % 64) && !js_step(&p->s, offset)) {
                        js_release(p, name); return false;
                    }
                    uint16_t c = name.string->units[i];
                    if (c >= 'a' && c <= 'z') name.string->units[i] = c - ('a' - 'A');
                }
            }
            *out = name;
            return true;
        }
        if (js_matches(p, offset, length, "parentElement")) {
            if (!index) { *out = (js_value){.kind = SB_SCRIPT_NULL}; return true; }
            size_t parent = node->parent;
            if (parent >= document(p)->count || !document(p)->nodes[parent].tag)
                return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document parent");
            return js_host_object(p, parent + 2, offset, out);
        }
        if (js_matches(p, offset, length, "firstElementChild"))
            return element_traversal(p, index, offset, ELEMENT_FIRST, 0, out);
        if (js_matches(p, offset, length, "lastElementChild"))
            return element_traversal(p, index, offset, ELEMENT_LAST, 0, out);
        if (js_matches(p, offset, length, "nextElementSibling"))
            return element_traversal(p, index, offset, ELEMENT_NEXT, 0, out);
        if (js_matches(p, offset, length, "previousElementSibling"))
            return element_traversal(p, index, offset, ELEMENT_PREVIOUS, 0, out);
        if (js_matches(p, offset, length, "childElementCount"))
            return element_traversal(p, index, offset, ELEMENT_COUNT, 0, out);
    }
    if (node->tag && js_matches(p, offset, length, "children")) {
        if (index >= DOCUMENT_CHILDREN_ID - CHILDREN_BASE)
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many elements");
        return js_host_object(p, CHILDREN_BASE + index, offset, out);
    }
    if (node->tag && js_matches(p, offset, length, "dataset")) {
        if (index >= SIZE_MAX - DATASET_BASE)
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many elements");
        return js_host_object(p, DATASET_BASE + index, offset, out);
    }
    if (node->tag && js_matches(p, offset, length, "classList")) {
        if (index >= DATASET_BASE - CLASSLIST_BASE)
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many elements");
        return js_host_object(p, CLASSLIST_BASE + index, offset, out);
    }
    /* Reflect attribute presence even when the control is disabled. */
    if (node->tag && js_matches(p, offset, length, "readOnly") && !strcmp(node->tag, "input")) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = node->readonly};
        return true;
    }
    if (node->tag && js_matches(p, offset, length, "required") &&
        (!strcmp(node->tag, "input") || !strcmp(node->tag, "select"))) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = node->required};
        return true;
    }
    if (node->tag &&
        ((js_matches(p, offset, length, "noValidate") && !strcmp(node->tag, "form")) ||
         (js_matches(p, offset, length, "formNoValidate") &&
          (!strcmp(node->tag, "button") || !strcmp(node->tag, "input"))))) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = node->novalidate};
        return true;
    }
    if (node->field && (js_matches(p, offset, length, "minLength") ||
                        js_matches(p, offset, length, "maxLength"))) {
        int value = js_matches(p, offset, length, "minLength")
                        ? node->field->min_length : node->field->max_length;
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = value};
        return true;
    }
    if (node->checkbox && js_matches(p, offset, length, "checked")) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = node->checked};
        return true;
    }
    if (node->choice && js_matches(p, offset, length, "selectedIndex")) {
        size_t selected = node->choice->selected;
        *out = (js_value){.kind = SB_SCRIPT_NUMBER,
                          .number = selected < node->choice->count ? (double)selected : -1};
        return true;
    }
    char field[SB_FIELD_CAPACITY];
    const char *attribute = NULL;
    if (js_matches(p, offset, length, "id")) attribute = node->id;
    else if (sb_control_node(node) && js_matches(p, offset, length, "value")) {
        attribute = sb_control_value(node);
        /* A host poll between conversion passes can edit the field in place.
         * The other control strings live unchanged in the document arena. */
        if (node->field) {
            memcpy(field, attribute, strlen(attribute) + 1);
            attribute = field;
        }
    } else if (js_matches(p, offset, length, "className")) {
        attribute = staged_classes(binding_for(p), index, node);
    } else if (!js_matches(p, offset, length, "textContent"))
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported element property");

    return string_result(p, attribute, index, offset, out);
}

/* Three bytes per UTF-16 unit also covers a four-byte surrogate pair.
 * Reject values the core cannot store losslessly before handing them off. */
static bool copy_string(program *p, replacement *slot, const js_string *s, size_t offset) {
    if (s->length > (SIZE_MAX - 1) / 3)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "document string too long");
    p->live_bytes -= slot->capacity;
    free(slot->bytes);
    *slot = (replacement){0};
    size_t capacity = 3 * s->length + 1;
    char *bytes = js_reserve(p, 1, capacity, offset);
    if (!bytes) return false;
    *slot = (replacement){bytes, capacity};
    size_t used = 0, scalars = 0;
    for (size_t i = 0; i < s->length; ++i) {
        if (!(scalars++ % 64) && !js_step(&p->s, offset)) return false;
        uint32_t cp = s->units[i];
        if (cp >= 0xd800 && cp <= 0xdbff && i + 1 < s->length &&
            s->units[i + 1] >= 0xdc00 && s->units[i + 1] <= 0xdfff)
            cp = 0x10000 + ((cp - 0xd800) << 10) + (s->units[++i] - 0xdc00);
        if (!cp || (cp >= 0xd800 && cp <= 0xdfff))
            return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "invalid document string");
        used += sb_encode_utf8(bytes + used, cp);
    }
    bytes[used] = 0;
    return true;
}

static bool class_attribute_present(program *, size_t, size_t, bool *);
static bool class_set_order(program *p, size_t index, size_t offset, bool *appended) {
    bool present;
    if (!class_attribute_present(p, index, offset, &present)) return false;
    const dom_change *change = find_change(binding_for(p), index);
    *appended = !present || (change && change->classes.bytes ? change->classes_appended :
                             document(p)->nodes[index].classes_appended);
    return true;
}

static bool update_element_value(program *p, size_t index, size_t offset, js_value value, bool classes) {
    if (classes ? !sb_class_update_target(document(p), index) :
                  !sb_text_update_target(document(p), index))
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported element update");
    js_value converted;
    if (!classes && (value.kind == SB_SCRIPT_NULL || value.kind == SB_SCRIPT_UNDEFINED)) {
        if (!js_ascii_string(p, "", offset, &converted)) return false;
    } else if (!js_property_key(p, value, offset, &converted)) return false;
    bool appended = false;
    bool ok = !classes || class_set_order(p, index, offset, &appended);
    dom_change *change = ok ? change_for(p, index, offset) : NULL;
    ok = change && copy_string(p, classes ? &change->classes : &change->text, converted.string, offset);
    js_release(p, converted);
    if (!ok) return false;
    if (classes) { change->classes_removed = false; change->classes_appended = appended; }
    return true;
}

static bool write_property(program *p, const instruction *key, size_t id, js_value value) {
    size_t offset = key->offset, length = key->name.length;
    if (id == SIZE_MAX) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "read-only event");
    if (id >= DATASET_BASE) return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "read-only dataset");
    if (id >= CHILDREN_BASE && id < CLASSLIST_BASE)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "read-only HTMLCollection");
    bool list = id >= CLASSLIST_BASE;
    if (list ? id - CLASSLIST_BASE >= document(p)->count :
               id < 2 || id - 2 >= document(p)->count)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "expected an element");
    size_t index = list ? id - CLASSLIST_BASE : id - 2;
    if (!document(p)->nodes[index].tag)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "invalid element update");
    bool classes = list ? js_matches(p, offset, length, "value") :
                   (js_matches(p, offset, length, "className") || js_matches(p, offset, length, "classList"));
    bool text = !list && js_matches(p, offset, length, "textContent");
    if (!classes && !text)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported element write");
    return update_element_value(p, index, offset, value, classes);
}

static bool write_key(program *p, size_t offset, size_t id, const js_string *key,
                      js_value value, bool *handled) {
    *handled = id >= CLASSLIST_BASE && id < DATASET_BASE && key_is(key, "value");
    if (!*handled) return true;
    size_t index = id - CLASSLIST_BASE;
    if (index >= document(p)->count || !document(p)->nodes[index].tag)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "invalid element update");
    return update_element_value(p, index, offset, value, true);
}

static bool global(program *p, const instruction *key, bool write, js_value *value, bool *found) {
    size_t offset = key->offset, length = key->name.length;
    unsigned method = 0;
    if (js_matches(p, offset, length, "setTimeout")) method = DOM_SET_TIMEOUT;
    else if (js_matches(p, offset, length, "clearTimeout")) method = DOM_CLEAR_TIMEOUT;
    else if (js_matches(p, offset, length, "queueMicrotask")) method = DOM_QUEUE_MICROTASK;
    else if (!js_matches(p, offset, length, "document")) return true;
    *found = true;
    if (write) return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "read-only host global");
    if (!method) return js_host_object(p, 1, offset, value);
    *value = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX,
                        .method = method, .receiver = 1};
    return true;
}

/* Attribute names are stored as UTF-8; only ASCII letters in an HTML query
 * fold. Compare directly against UTF-16 without allocating a temporary. */
static bool attribute_name(program *p, const char *name, const js_string *query,
                           bool xml, size_t offset, bool *match) {
    size_t index = 0, scalars = 0;
    *match = false;
    while (*name) {
        if (!(scalars++ % 64) && !js_step(&p->s, offset)) return false;
        size_t available = 0, used = 0;
        while (available < 4 && name[available]) ++available;
        uint32_t cp;
        if (!js_utf8_next(name, available, &used, &cp))
            return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid attribute name");
        name += used;
        if (cp > 0xffff) {
            cp -= 0x10000;
            if (index >= query->length || query->units[index++] != 0xd800 + (cp >> 10)) return true;
            cp = 0xdc00 + (cp & 0x3ff);
        }
        if (index >= query->length) return true;
        uint16_t unit = query->units[index++];
        if (!xml && unit >= 'A' && unit <= 'Z') unit += 'a' - 'A';
        if (unit != cp) return true;
    }
    *match = index == query->length;
    return true;
}

/* Class-only writes share the staged className transaction and target policy. */
static bool set_class_attribute(program *p, js_value callee, const js_value *args,
                                size_t argc, size_t offset, js_value *out) {
    if (callee.receiver < 2 || callee.receiver >= CHILDREN_BASE ||
        callee.receiver - 2 >= document(p)->count || !document(p)->nodes[callee.receiver - 2].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    if (argc < 2) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing attribute arguments");
    size_t index = callee.receiver - 2;
    js_value name;
    if (!js_property_key(p, args[0], offset, &name)) return false;
    bool is_class;
    bool ok = attribute_name(p, "class", name.string, document(p)->nodes[index].xml_attributes,
                             offset, &is_class);
    js_release(p, name);
    if (!ok) return false;
    if (!is_class || !sb_class_update_target(document(p), index))
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported attribute update");
    js_value value;
    if (!js_property_key(p, args[1], offset, &value)) return false;
    bool appended;
    if (!class_set_order(p, index, offset, &appended)) { js_release(p, value); return false; }
    dom_change *change = change_for(p, index, offset);
    ok = change && copy_string(p, &change->classes, value.string, offset);
    js_release(p, value);
    if (!ok) return false;
    change->classes_removed = false;
    change->classes_appended = appended;
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}

static bool remove_class_attribute(program *p, js_value callee, const js_value *args,
                                   size_t argc, size_t offset, js_value *out) {
    if (callee.receiver < 2 || callee.receiver >= CHILDREN_BASE ||
        callee.receiver - 2 >= document(p)->count || !document(p)->nodes[callee.receiver - 2].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing attribute name");
    size_t index = callee.receiver - 2;
    js_value name;
    if (!js_property_key(p, args[0], offset, &name)) return false;
    bool is_class;
    bool ok = attribute_name(p, "class", name.string, document(p)->nodes[index].xml_attributes,
                             offset, &is_class);
    js_release(p, name);
    if (!ok) return false;
    if (!is_class || !sb_class_update_target(document(p), index))
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported attribute update");
    dom_change *change = change_for(p, index, offset);
    if (!change) return false;
    p->live_bytes -= change->classes.capacity;
    free(change->classes.bytes);
    change->classes = (replacement){0};
    change->classes_removed = true;
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}

static bool class_attribute_present(program *p, size_t index, size_t offset, bool *present) {
    const sb_node *node = &document(p)->nodes[index];
    const dom_change *change = find_change(binding_for(p), index);
    if (change && change->classes_removed) { *present = false; return true; }
    if (change && change->classes.bytes) { *present = true; return true; }
    if (node->mutation_classes) { *present = !node->classes_removed; return true; }
    *present = false;
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (!js_step(&p->s, offset)) return false;
        if (!strcmp(a->name, "class")) { *present = true; break; }
    }
    return true;
}

static bool toggle_class_attribute(program *p, js_value callee, const js_value *args,
                                   size_t argc, size_t offset, js_value *out) {
    if (callee.receiver < 2 || callee.receiver >= CHILDREN_BASE ||
        callee.receiver - 2 >= document(p)->count || !document(p)->nodes[callee.receiver - 2].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing attribute name");
    size_t index = callee.receiver - 2;
    js_value name;
    if (!js_property_key(p, args[0], offset, &name)) return false;
    bool is_class;
    bool ok = attribute_name(p, "class", name.string, document(p)->nodes[index].xml_attributes,
                             offset, &is_class);
    js_release(p, name);
    if (!ok) return false;
    if (!is_class || !sb_class_update_target(document(p), index))
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported attribute update");
    bool present;
    if (!class_attribute_present(p, index, offset, &present)) return false;
    bool desired = argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED ? js_truthy(args[1]) : !present;
    if (desired != present) {
        js_value ignored;
        if (desired) {
            js_string *empty = js_create_string(p, 0, offset);
            if (!empty) return false;
            js_value value = {.kind = SB_SCRIPT_STRING, .string = empty};
            js_value set_args[2] = {args[0], value};
            ok = set_class_attribute(p, callee, set_args, 2, offset, &ignored);
            js_release(p, value);
        } else ok = remove_class_attribute(p, callee, args, argc, offset, &ignored);
        if (!ok) return false;
    }
    *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = desired};
    return true;
}

static bool same_attribute_name(program *p, const char *a, const char *b,
                                size_t offset, bool *equal) {
    size_t i = 0;
    for (;;) {
        if (!(i % 64) && !js_step(&p->s, offset)) return false;
        if (a[i] != b[i]) { *equal = false; return true; }
        if (!a[i]) { *equal = true; return true; }
        ++i;
    }
}

static bool append_attribute_name(program *p, js_value array, size_t index, const char *name,
                                  size_t offset, size_t *count) {
    if (*count >= UINT32_MAX) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many attributes");
    js_value value;
    if (!string_result(p, name, index, offset, &value)) return false;
    js_value key = {.kind = SB_SCRIPT_NUMBER, .number = (double)*count};
    bool ok = js_write_computed(p, offset, array, key, value);
    js_release(p, value);
    if (ok) ++*count;
    return ok;
}

/* Each call returns an independent array rooted while its fields allocate. */
static bool attribute_names(program *p, js_value callee, size_t offset, js_value *out) {
    if (callee.receiver < 2 || callee.receiver >= CHILDREN_BASE ||
        callee.receiver - 2 >= document(p)->count || !document(p)->nodes[callee.receiver - 2].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    size_t index = callee.receiver - 2;
    bool present;
    if (!class_attribute_present(p, index, offset, &present)) return false;
    const sb_node *node = &document(p)->nodes[index];
    const dom_change *change = find_change(binding_for(p), index);
    bool appended = change && change->classes.bytes ? change->classes_appended : node->classes_appended;
    js_value array;
    if (!js_new_array(p, offset, &array)) return false;
    frame root = {.caller = p->active, .stack = &array, .top = 1};
    p->active = &root;
    bool ok = true; size_t count = 0;
    for (const sb_attr *a = node->attributes; a && ok; a = a->next) {
        if (!js_step(&p->s, offset)) { ok = false; break; }
        bool class_name;
        if (!same_attribute_name(p, a->name, "class", offset, &class_name)) { ok = false; break; }
        if (class_name && (!present || appended)) continue;
        bool duplicate = false;
        for (const sb_attr *earlier = node->attributes; earlier != a; earlier = earlier->next) {
            if (!js_step(&p->s, offset) ||
                !same_attribute_name(p, earlier->name, a->name, offset, &duplicate)) { ok = false; break; }
            if (duplicate) break;
        }
        if (ok && !duplicate) ok = append_attribute_name(p, array, index, a->name, offset, &count);
    }
    if (ok && present && appended) ok = append_attribute_name(p, array, index, "class", offset, &count);
    p->active = root.caller;
    if (ok) *out = array;
    return ok;
}

static bool attribute_method(program *p, js_value callee, const js_value *args, size_t argc,
                             size_t offset, js_value *out) {
    if (callee.receiver < 2 || callee.receiver - 2 >= document(p)->count)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    bool namespaced = callee.method == DOM_GET_ATTRIBUTE_NS || callee.method == DOM_HAS_ATTRIBUTE_NS;
    if (argc < (namespaced ? 2u : 1u)) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing attribute name");
    size_t index = callee.receiver - 2;
    const sb_node *node = &document(p)->nodes[index];
    if (!node->tag) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    /* The parser represents ordinary null-namespace attributes and the
     * XHTML root's default xmlns declaration; it rejects other XML namespaces. */
    enum { NS_NULL, NS_XMLNS, NS_OTHER } ns = NS_NULL;
    if (namespaced && args[0].kind != SB_SCRIPT_NULL && args[0].kind != SB_SCRIPT_UNDEFINED) {
        static const char xmlns[] = "http://www.w3.org/2000/xmlns/";
        js_value uri;
        if (!js_property_key(p, args[0], offset, &uri)) return false;
        if (uri.string->length) {
            ns = uri.string->length == sizeof xmlns - 1 ? NS_XMLNS : NS_OTHER;
            for (size_t i = 0; ns == NS_XMLNS && i < sizeof xmlns - 1; ++i)
                if (uri.string->units[i] != (unsigned char)xmlns[i]) ns = NS_OTHER;
        }
        js_release(p, uri);
    }
    js_value name;
    if (!js_property_key(p, args[namespaced ? 1 : 0], offset, &name)) return false;
    bool is_class;
    if (!attribute_name(p, "class", name.string, namespaced || node->xml_attributes, offset, &is_class)) {
        js_release(p, name);
        return false;
    }
    if (namespaced && ns != NS_NULL) is_class = false;
    dom_change *change = find_change(binding_for(p), index);
    const char *value = NULL;
    bool absent = is_class && ((change && change->classes_removed) ||
        ((!change || !change->classes.bytes) && node->mutation_classes && node->classes_removed));
    if (!absent && (!namespaced || ns != NS_OTHER)) {
        if (is_class && change && change->classes.bytes) value = change->classes.bytes;
        else if (is_class && node->mutation_classes) value = node->classes;
        else for (const sb_attr *a = node->attributes; a; a = a->next) {
            bool matches;
            if (!js_step(&p->s, offset)) { js_release(p, name); return false; }
            bool attr_xmlns = node->xml_attributes && !strcmp(a->name, "xmlns");
            if (namespaced && (attr_xmlns != (ns == NS_XMLNS))) continue;
            if (!attribute_name(p, a->name, name.string, namespaced || node->xml_attributes, offset, &matches)) {
                js_release(p, name);
                return false;
            }
            if (matches) { value = a->value; break; }
        }
    }
    js_release(p, name);
    if (callee.method == DOM_HAS_ATTRIBUTE || callee.method == DOM_HAS_ATTRIBUTE_NS) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = value != NULL};
        return true;
    }
    if (!value) { *out = (js_value){.kind = SB_SCRIPT_NULL}; return true; }
    return string_result(p, value, index, offset, out);
}

static bool has_attributes(program *p, js_value callee, size_t offset, js_value *out) {
    if (callee.receiver < 2 || callee.receiver >= CHILDREN_BASE ||
        callee.receiver - 2 >= document(p)->count || !document(p)->nodes[callee.receiver - 2].tag)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid element receiver");
    size_t index = callee.receiver - 2;
    const sb_node *node = &document(p)->nodes[index];
    const dom_change *change = find_change(binding_for(p), index);
    bool class_staged = change && (change->classes_removed || change->classes.bytes);
    bool removed = class_staged ? change->classes_removed : node->mutation_classes && node->classes_removed;
    if ((class_staged && change->classes.bytes) ||
        (!class_staged && node->mutation_classes && !node->classes_removed)) {
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 1};
        return true;
    }
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (!js_step(&p->s, offset)) return false;
        if (!removed || strcmp(a->name, "class")) {
            *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 1};
            return true;
        }
    }
    *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = 0};
    return true;
}

/* Token lists borrow the current class string until a complete replacement has
 * been prepared. This keeps caught validation errors atomic. */
typedef struct { const char *bytes; size_t length; bool keep; } class_token;

static bool class_space(unsigned c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static void free_replacement(program *p, replacement *r) {
    p->live_bytes -= r->capacity;
    free(r->bytes);
    *r = (replacement){0};
}

static bool token_equal(program *p, const class_token *token, const char *bytes,
                        size_t length, size_t offset, bool *equal) {
    *equal = false;
    if (token->length != length) return true;
    for (size_t i = 0; i < length; ++i) {
        if (!(i % 64) && !js_step(&p->s, offset)) return false;
        if (token->bytes[i] != bytes[i]) return true;
    }
    *equal = true;
    return true;
}

/* Scan token starts and collect unique tokens with the same work accounting
 * for read-only length and class-list mutations. */
static bool class_scan(program *p, const char *source, size_t offset,
                       size_t *length, size_t *starts) {
    *length = *starts = 0;
    bool in_token = false;
    while (source[*length]) {
        if (!(*length % 64) && !js_step(&p->s, offset)) return false;
        bool space = class_space((unsigned char)source[*length]);
        if (!space && !in_token) ++*starts;
        in_token = !space;
        ++*length;
    }
    return true;
}
static bool class_collect(program *p, const char *source, size_t length, size_t offset,
                          class_token *tokens, size_t *count) {
    size_t pos = 0;
    *count = 0;
    while (pos < length) {
        if (!js_step(&p->s, offset)) return false;
        while (pos < length && class_space((unsigned char)source[pos])) {
            if (!(pos % 64) && !js_step(&p->s, offset)) return false;
            ++pos;
        }
        size_t start = pos;
        while (pos < length && !class_space((unsigned char)source[pos])) {
            if (!(pos % 64) && !js_step(&p->s, offset)) return false;
            ++pos;
        }
        if (pos == start) break;
        bool duplicate = false;
        for (size_t j = 0; j < *count; ++j) {
            if (!js_step(&p->s, offset) ||
                !token_equal(p, &tokens[j], source + start, pos - start, offset, &duplicate)) return false;
            if (duplicate) break;
        }
        if (!duplicate) tokens[(*count)++] = (class_token){source + start, pos - start, true};
    }
    return true;
}

/* Read either length or an item from the current live class value. */
static bool class_read(program *p, size_t index, size_t offset, bool item,
                       uint32_t wanted, js_value *out) {
    const sb_node *node = &document(p)->nodes[index];
    if (!node->tag) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList");
    dom_binding *dom = binding_for(p);
    const char *source = staged_classes(dom, index, node);
    size_t length, starts;
    if (!class_scan(p, source, offset, &length, &starts)) return false;
    if (starts > SIZE_MAX / sizeof(class_token))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many class tokens");
    class_token *tokens = starts ? js_reserve(p, starts, sizeof(*tokens), offset) : NULL;
    if (starts && !tokens) return false;
    /* Allocation may collect script objects; re-read the live document value. */
    node = &document(p)->nodes[index];
    dom = binding_for(p);
    source = staged_classes(dom, index, node);
    size_t count;
    bool ok = false;
    if (!class_collect(p, source, length, offset, tokens, &count)) goto done;
    if (!item) *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = (double)count};
    else if (wanted >= count) *out = (js_value){.kind = SB_SCRIPT_NULL};
    else {
        size_t token_offset = (size_t)(tokens[wanted].bytes - source);
        size_t token_length = tokens[wanted].length;
        text_cursor size = {0};
        if (!append_text_n(p, &size, source + token_offset, token_length, offset)) goto done;
        js_string *string = js_create_string(p, size.length, offset);
        if (!string) goto done;
        js_value value = {.kind = SB_SCRIPT_STRING, .string = string};
        node = &document(p)->nodes[index];
        dom = binding_for(p);
        source = staged_classes(dom, index, node);
        text_cursor copy = {.output = string};
        if (!append_text_n(p, &copy, source + token_offset, token_length, offset)) {
            js_release(p, value);
            goto done;
        }
        *out = value;
    }
    ok = true;
done:
    p->live_bytes -= starts * sizeof(*tokens);
    free(tokens);
    return ok;
}

static bool class_length(program *p, size_t index, size_t offset, js_value *out) {
    return class_read(p, index, offset, false, 0, out);
}
static bool read_index(program *p, size_t offset, size_t id, js_value base, uint32_t index, js_value *out) {
    if (id == SIZE_MAX) {
        void *payload = js_host_payload(base);
        if (payload_is(payload, DOM_PAYLOAD_LIVE_COLLECTION)) {
            if (!live_collection_read(p, payload, offset, LIVE_COLLECTION_ITEM, index, NULL, out)) return false;
            if (out->kind == SB_SCRIPT_NULL) out->kind = SB_SCRIPT_UNDEFINED;
            return true;
        }
        if (!payload_is(payload, DOM_PAYLOAD_NODELIST))
            return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported computed property receiver");
        const dom_node_list *list = payload;
        if (index < list->count) return js_host_object(p, list->nodes[index] + 2, offset, out);
        *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        return true;
    }
    if (id >= CHILDREN_BASE && id < CLASSLIST_BASE) {
        if (!collection_read(p, id, offset, ELEMENT_ITEM, index, out)) return false;
        if (out->kind == SB_SCRIPT_NULL) out->kind = SB_SCRIPT_UNDEFINED;
        return true;
    }
    if (id < CLASSLIST_BASE || id >= DATASET_BASE || id - CLASSLIST_BASE >= document(p)->count)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported computed property receiver");
    if (!class_read(p, id - CLASSLIST_BASE, offset, true, index, out)) return false;
    if (out->kind == SB_SCRIPT_NULL) out->kind = SB_SCRIPT_UNDEFINED;
    return true;
}
/* Array.from accepts only collections already exposed as indexed DOM objects. */
static bool indexed_length(program *p, js_value base, size_t offset, uint32_t *out) {
    size_t id = js_host_id(base);
    js_value length;
    if (id == SIZE_MAX) {
        void *payload = js_host_payload(base);
        if (payload_is(payload, DOM_PAYLOAD_NODELIST)) {
            const dom_node_list *list = payload;
            if (list->count > UINT32_MAX) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "collection too large");
            *out = (uint32_t)list->count; return true;
        }
        if (!payload_is(payload, DOM_PAYLOAD_LIVE_COLLECTION))
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported indexed collection");
        if (!live_collection_read(p, payload, offset, LIVE_COLLECTION_COUNT, 0, NULL, &length)) return false;
    } else if (id >= CHILDREN_BASE && id < CLASSLIST_BASE) {
        if (!collection_read(p, id, offset, ELEMENT_COUNT, 0, &length)) return false;
    } else if (id >= CLASSLIST_BASE && id < DATASET_BASE && id - CLASSLIST_BASE < document(p)->count) {
        if (!class_length(p, id - CLASSLIST_BASE, offset, &length)) return false;
    } else return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported indexed collection");
    if (length.kind != SB_SCRIPT_NUMBER || length.number < 0 || length.number > UINT32_MAX)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "collection too large");
    *out = (uint32_t)length.number;
    return true;
}

static bool item_index(program *p, const js_value *args, size_t argc, size_t offset, uint32_t *out) {
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing index");
    double n;
    switch (args[0].kind) {
        case SB_SCRIPT_NUMBER: n = args[0].number; break;
        case SB_SCRIPT_BOOLEAN: n = args[0].number ? 1 : 0; break;
        case SB_SCRIPT_NULL: n = 0; break;
        case SB_SCRIPT_UNDEFINED: n = NAN; break;
        case SB_SCRIPT_STRING:
            if (!js_string_number(p, args[0].string, offset, &n)) return false;
            break;
        default: return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported index conversion");
    }
    *out = js_uint32_number(n);
    return true;
}
static bool class_item(program *p, js_value callee, const js_value *args, size_t argc,
                       size_t offset, js_value *out) {
    if (callee.receiver < CLASSLIST_BASE || callee.receiver >= DATASET_BASE ||
        callee.receiver - CLASSLIST_BASE >= document(p)->count)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList receiver");
    uint32_t index;
    if (!item_index(p, args, argc, offset, &index)) return false;
    return class_read(p, callee.receiver - CLASSLIST_BASE, offset, true, index, out);
}

static bool children_item(program *p, js_value callee, const js_value *args, size_t argc,
                          size_t offset, js_value *out) {
    if (!collection_valid(p, callee.receiver))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid HTMLCollection receiver");
    uint32_t index;
    if (!item_index(p, args, argc, offset, &index)) return false;
    return collection_read(p, callee.receiver, offset, ELEMENT_ITEM, index, out);
}

static bool children_named_item(program *p, js_value callee, const js_value *args, size_t argc,
                                size_t offset, js_value *out) {
    if (!collection_valid(p, callee.receiver))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid HTMLCollection receiver");
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing name");
    js_value key;
    if (!js_property_key(p, args[0], offset, &key)) return false;
    size_t found = SIZE_MAX;
    bool ok = true;
    if (key.string->length) {
        bool root = callee.receiver == DOCUMENT_CHILDREN_ID;
        size_t cursor = root ? 0 : document(p)->nodes[callee.receiver - CHILDREN_BASE].first;
        size_t visited = 0;
        while (root || cursor) {
            if (!js_step(&p->s, offset)) { ok = false; break; }
            const sb_document *doc = document(p);
            if (cursor >= doc->count || ++visited > doc->count) {
                ok = js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document links"); break;
            }
            const sb_node *node = &doc->nodes[cursor];
            if (node->tag) {
                text_cursor compare = {.expected = key.string};
                if (!append_text(p, &compare, node->id, offset)) { ok = false; break; }
                if (!compare.mismatch && compare.length == key.string->length) { found = cursor; break; }
                for (const sb_attr *attr = node->attributes; attr; attr = attr->next) {
                    if (!js_step(&p->s, offset)) { ok = false; break; }
                    if (strcmp(attr->name, "name")) continue;
                    compare = (text_cursor){.expected = key.string};
                    if (!append_text(p, &compare, attr->value, offset)) { ok = false; break; }
                    if (!compare.mismatch && compare.length == key.string->length) found = cursor;
                    break;
                }
                if (!ok || found != SIZE_MAX) break;
            }
            if (root) break;
            cursor = node->next;
        }
    }
    js_release(p, key);
    if (!ok) return false;
    if (found != SIZE_MAX) return js_host_object(p, found + 2, offset, out);
    *out = (js_value){.kind = SB_SCRIPT_NULL};
    return true;
}

/* Test all ASCII-whitespace-separated requested classes against one node.
 * Strings remain UTF-8 byte sequences, so comparison is case-sensitive. */
static bool class_collection_matches(program *p, const dom_live_collection *list,
                                     const char *classes, size_t offset, bool *matched) {
    size_t q = 0; bool any = false;
    *matched = false;
    while (q < list->length) {
        while (q < list->length && class_space((unsigned char)list->names[q])) {
            if (!(q % 64) && !js_step(&p->s, offset)) return false;
            ++q;
        }
        size_t start = q;
        while (q < list->length && !class_space((unsigned char)list->names[q])) {
            if (!(q % 64) && !js_step(&p->s, offset)) return false;
            ++q;
        }
        if (q == start) break;
        any = true; bool found = false; size_t pos = 0;
        while (classes[pos]) {
            while (classes[pos] && class_space((unsigned char)classes[pos])) {
                if (!(pos % 64) && !js_step(&p->s, offset)) return false;
                ++pos;
            }
            size_t first = pos;
            while (classes[pos] && !class_space((unsigned char)classes[pos])) {
                if (!(pos % 64) && !js_step(&p->s, offset)) return false;
                ++pos;
            }
            if (first == pos) break;
            class_token token = {classes + first, pos - first, true};
            if (!token_equal(p, &token, list->names + start, q - start, offset, &found)) return false;
            if (found) break;
        }
        if (!found) return true;
    }
    *matched = any;
    return true;
}
/* HTML tag names use ASCII folding; XHTML names retain exact case. */
static bool tag_collection_matches(program *p, const dom_live_collection *list,
                                   const sb_node *node, size_t offset, bool *matched) {
    if (list->length == 1 && list->names[0] == '*') { *matched = true; return true; }
    *matched = false;
    for (size_t i = 0; i < list->length; ++i) {
        if (!(i % 64) && !js_step(&p->s, offset)) return false;
        unsigned char actual = (unsigned char)node->tag[i], wanted = (unsigned char)list->names[i];
        if (!actual) return true;
        if (!node->xml_attributes) {
            if (actual >= 'A' && actual <= 'Z') actual += 'a' - 'A';
            if (wanted >= 'A' && wanted <= 'Z') wanted += 'a' - 'A';
        }
        if (actual != wanted) return true;
    }
    *matched = node->tag[list->length] == 0;
    return true;
}
static bool name_collection_matches(program *p, const dom_live_collection *list,
                                    const sb_node *node, size_t offset, bool *matched) {
    *matched = false;
    for (const sb_attr *attr = node->attributes; attr; attr = attr->next) {
        if (!js_step(&p->s, offset)) return false;
        if (strcmp(attr->name, "name")) continue;
        for (size_t i = 0; i < list->length; ++i) {
            if (!(i % 64) && !js_step(&p->s, offset)) return false;
            if (!attr->value[i] || attr->value[i] != list->names[i]) return true;
        }
        *matched = attr->value[list->length] == 0;
        break;
    }
    return true;
}
static bool live_collection_name(program *p, const sb_node *node, const js_string *key,
                                  size_t offset, bool *matched) {
    *matched = false;
    text_cursor compare = {.expected = key};
    if (!append_text(p, &compare, node->id, offset)) return false;
    if (!compare.mismatch && compare.length == key->length) { *matched = true; return true; }
    for (const sb_attr *attr = node->attributes; attr; attr = attr->next) {
        if (!js_step(&p->s, offset)) return false;
        if (strcmp(attr->name, "name")) continue;
        compare = (text_cursor){.expected = key};
        if (!append_text(p, &compare, attr->value, offset)) return false;
        *matched = !compare.mismatch && compare.length == key->length;
        break;
    }
    return true;
}
static bool live_collection_read(program *p, const dom_live_collection *list, size_t offset,
                                 live_collection_op op, uint32_t wanted, const js_string *key, js_value *out) {
    const sb_document *doc = document(p);
    if (list->root >= doc->count || !doc->nodes[list->root].tag)
        return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid collection root");
    size_t cursor = list->document_root ? 0 : doc->nodes[list->root].first;
    size_t count = 0, visited = 0, found = SIZE_MAX;
    if ((list->document_root || cursor) && !(op == LIVE_COLLECTION_NAMED && !key->length)) {
        for (;;) {
            if (!js_step(&p->s, offset)) return false;
            doc = document(p);
            if (cursor >= doc->count || ++visited > doc->count)
                return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document links");
            const sb_node *node = &doc->nodes[cursor];
            if (node->tag) {
                bool match;
                if (list->filter == LIVE_BY_TAG) {
                    if (!tag_collection_matches(p, list, node, offset, &match)) return false;
                } else if (list->filter == LIVE_BY_NAME) {
                    if (!name_collection_matches(p, list, node, offset, &match)) return false;
                } else if (!class_collection_matches(p, list, staged_classes(binding_for(p), cursor, node), offset, &match))
                    return false;
                if (match) {
                    if (op == LIVE_COLLECTION_ITEM && count == wanted) { found = cursor; break; }
                    if (op == LIVE_COLLECTION_NAMED) {
                        if (!live_collection_name(p, node, key, offset, &match)) return false;
                        if (match) { found = cursor; break; }
                    }
                    ++count;
                }
            }
            /* Bound and charge upward walks, including empty ancestors. */
            if (node->first) cursor = node->first;
            else {
                while (cursor != list->root && !doc->nodes[cursor].next) {
                    if (!js_step(&p->s, offset)) return false;
                    doc = document(p);
                    cursor = doc->nodes[cursor].parent;
                    if (cursor >= doc->count) return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid parent");
                }
                cursor = cursor == list->root ? 0 : doc->nodes[cursor].next;
            }
            if (!cursor) break;
        }
    }
    if (op == LIVE_COLLECTION_COUNT) {
        *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = (double)count}; return true;
    }
    if (found != SIZE_MAX) return js_host_object(p, found + 2, offset, out);
    *out = (js_value){.kind = SB_SCRIPT_NULL}; return true;
}
static bool live_collection_item(program *p, js_value callee, const js_value *args, size_t argc,
                                  size_t offset, bool named, js_value *out) {
    void *payload = js_host_payload(callee);
    if (!payload_is(payload, DOM_PAYLOAD_LIVE_COLLECTION))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid HTMLCollection receiver");
    if (named) {
        if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing name");
        js_value key;
        if (!js_property_key(p, args[0], offset, &key)) return false;
        bool ok = live_collection_read(p, payload, offset, LIVE_COLLECTION_NAMED, 0, key.string, out);
        js_release(p, key); return ok;
    }
    uint32_t index;
    if (!item_index(p, args, argc, offset, &index)) return false;
    return live_collection_read(p, payload, offset, LIVE_COLLECTION_ITEM, index, NULL, out);
}

static bool node_list_item(program *p, js_value callee, const js_value *args, size_t argc,
                           size_t offset, js_value *out) {
    void *payload = js_host_payload(callee);
    if (!payload_is(payload, DOM_PAYLOAD_NODELIST))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid NodeList receiver");
    const dom_node_list *list = payload;
    uint32_t index;
    if (!item_index(p, args, argc, offset, &index)) return false;
    if (index < list->count) return js_host_object(p, list->nodes[index] + 2, offset, out);
    *out = (js_value){.kind = SB_SCRIPT_NULL};
    return true;
}

static bool class_method(program *p, js_value callee, const js_value *args, size_t argc,
                         size_t offset, js_value *out) {
    if (callee.receiver < CLASSLIST_BASE || callee.receiver >= DATASET_BASE ||
        callee.receiver - CLASSLIST_BASE >= document(p)->count)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList receiver");
    size_t index = callee.receiver - CLASSLIST_BASE;
    dom_binding *dom = binding_for(p);
    const sb_node *node = &document(p)->nodes[index];
    if (!node->tag) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList receiver");
    bool contains = callee.method == DOM_CLASS_CONTAINS;
    bool toggle = callee.method == DOM_CLASS_TOGGLE;
    bool replace = callee.method == DOM_CLASS_REPLACE;
    if (replace && argc < 2) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing token");
    if ((contains || toggle) && !argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing token");
    size_t arguments = replace ? 2 : (contains || toggle) ? 1 : argc;
    if (!contains && !toggle && !replace && !sb_class_update_target(document(p), index))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported element update");
    if (arguments > SIZE_MAX / sizeof(replacement))
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many tokens");
    replacement *values = arguments ? js_reserve(p, arguments, sizeof(*values), offset) : NULL;
    if (arguments && !values) return false;
    bool ok = false;
    /* Convert every argument before token validation, as the DOMString
     * arguments are converted before the DOMTokenList operation runs. */
    for (size_t a = 0; a < arguments; ++a) {
        js_value token;
        if (!js_property_key(p, args[a], offset, &token)) goto done;
        bool copied = copy_string(p, &values[a], token.string, offset);
        js_release(p, token);
        if (!copied) goto done;
    }
    /* DOMTokenList.replace checks both empty tokens before whitespace. */
    if (replace && (!values[0].bytes[0] || !values[1].bytes[0])) {
        js_raise(&p->s, SB_SCRIPT_SYNTAX, offset, "empty token");
        goto done;
    }
    for (size_t a = 0; a < arguments; ++a) {
        if (!replace && !contains && !values[a].bytes[0]) {
            js_raise(&p->s, SB_SCRIPT_SYNTAX, offset, "empty token");
            goto done;
        }
        for (size_t i = 0; values[a].bytes[i]; ++i) {
            if (!(i % 64) && !js_step(&p->s, offset)) goto done;
            if (!contains && class_space((unsigned char)values[a].bytes[i])) {
                js_raise(&p->s, SB_SCRIPT_INVALID_CHARACTER, offset, "whitespace in token");
                goto done;
            }
        }
    }
    /* Polls above can invalidate a document; a successful poll preserves it. */
    node = &document(p)->nodes[index];
    const char *source = staged_classes(dom, index, node);
    bool present;
    if (!class_attribute_present(p, index, offset, &present)) goto done;
    size_t count = 0, source_length, starts;
    if (!class_scan(p, source, offset, &source_length, &starts)) goto done;
    if (contains) {
        size_t wanted = strlen(values[0].bytes), pos = 0;
        bool found = false;
        while (pos < source_length) {
            while (pos < source_length && class_space((unsigned char)source[pos])) {
                if (!(pos % 64) && !js_step(&p->s, offset)) goto done;
                ++pos;
            }
            size_t start = pos;
            while (pos < source_length && !class_space((unsigned char)source[pos])) {
                if (!(pos % 64) && !js_step(&p->s, offset)) goto done;
                ++pos;
            }
            if (pos == start) break;
            class_token token = {source + start, pos - start, true};
            if (!token_equal(p, &token, values[0].bytes, wanted, offset, &found)) goto done;
            if (found) break;
        }
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = found};
        ok = true;
        goto done;
    }
    if (starts > SIZE_MAX - arguments - 1) {
        js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many class tokens");
        goto done;
    }
    size_t capacity = starts + arguments + 1;
    if (capacity > SIZE_MAX / sizeof(class_token)) {
        js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "too many class tokens");
        goto done;
    }
    class_token *tokens = js_reserve(p, capacity, sizeof(*tokens), offset);
    if (!tokens) goto done;
    if (!class_collect(p, source, source_length, offset, tokens, &count)) goto tokens_done;
    bool result = false;
    if (replace) {
        size_t old = count, next = count;
        size_t old_length = strlen(values[0].bytes), next_length = strlen(values[1].bytes);
        for (size_t j = 0; j < count; ++j) {
            bool equal;
            if (!js_step(&p->s, offset) ||
                !token_equal(p, &tokens[j], values[0].bytes, old_length, offset, &equal)) goto tokens_done;
            if (equal) old = j;
            if (!token_equal(p, &tokens[j], values[1].bytes, next_length, offset, &equal)) goto tokens_done;
            if (equal) next = j;
        }
        if (old == count) {
            *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = false};
            ok = true;
            goto tokens_done;
        }
        if (!sb_class_update_target(document(p), index)) {
            js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported element update");
            goto tokens_done;
        }
        result = true;
        if (next < old) tokens[old].keep = false;
        else if (next != old) {
            if (next < count) tokens[next].keep = false;
            tokens[old] = (class_token){values[1].bytes, next_length, true};
        }
    }
    for (size_t a = 0; !replace && a < arguments; ++a) {
        size_t length = strlen(values[a].bytes), found = count;
        for (size_t j = 0; j < count; ++j) {
            bool equal;
            if (!js_step(&p->s, offset) ||
                !token_equal(p, &tokens[j], values[a].bytes, length, offset, &equal)) goto tokens_done;
            if (equal) { found = j; break; }
        }
        if (toggle) {
            bool exists = found != count;
            bool force_given = argc > 1 && args[1].kind != SB_SCRIPT_UNDEFINED;
            result = force_given ? js_truthy(args[1]) : !exists;
            if (result == exists) {
                *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = result};
                ok = true;
                goto tokens_done;
            }
            if (!sb_class_update_target(document(p), index)) {
                js_raise(&p->s, SB_SCRIPT_TYPE, offset, "unsupported element update");
                goto tokens_done;
            }
            if (exists) tokens[found].keep = false;
            else tokens[count++] = (class_token){values[a].bytes, length, true};
        } else if (callee.method == DOM_CLASS_REMOVE) {
            if (found != count) tokens[found].keep = false;
        } else if (found == count) tokens[count++] = (class_token){values[a].bytes, length, true};
    }
    size_t total = 0, kept = 0;
    for (size_t j = 0; j < count; ++j) if (tokens[j].keep) {
        if (tokens[j].length > SIZE_MAX - total - (kept != 0)) {
            js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "class string too long");
            goto tokens_done;
        }
        total += tokens[j].length + (kept++ != 0);
    }
    if (present || total) {
        if (total == SIZE_MAX) { js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "class string too long"); goto tokens_done; }
        replacement next = {js_reserve(p, 1, total + 1, offset), total + 1};
        if (!next.bytes) goto tokens_done;
        size_t pos = 0;
        for (size_t j = 0; j < count; ++j) if (tokens[j].keep) {
            if (pos) next.bytes[pos++] = ' ';
            memcpy(next.bytes + pos, tokens[j].bytes, tokens[j].length);
            pos += tokens[j].length;
        }
        next.bytes[pos] = 0;
        bool appended;
        if (!class_set_order(p, index, offset, &appended)) { free_replacement(p, &next); goto tokens_done; }
        dom_change *change = change_for(p, index, offset);
        if (!change) { free_replacement(p, &next); goto tokens_done; }
        free_replacement(p, &change->classes);
        change->classes = next;
        change->classes_removed = false;
        change->classes_appended = appended;
    }
    *out = (toggle || replace) ? (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = result}
                               : (js_value){.kind = SB_SCRIPT_UNDEFINED};
    ok = true;
tokens_done:
    p->live_bytes -= capacity * sizeof(*tokens);
    free(tokens);
done:
    for (size_t a = 0; a < arguments; ++a) free_replacement(p, &values[a]);
    p->live_bytes -= arguments * sizeof(*values);
    free(values);
    return ok;
}

/* Charge one script step per unit of selector work. A poll can replace or
 * destroy the view, so cleanup uses an independent scratch arena. */
typedef struct {
    sb_style_budget budget;
    program *p;
    size_t offset;
} query_work;
static bool query_cancelled(void *context) {
    query_work *work = context;
    work->budget.until_poll = 1;
    return !js_step(&work->p->s, work->offset);
}

static bool query_method(program *p, js_value callee, const js_value *args, size_t argc,
                         size_t offset, js_value *out) {
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing selector");
    bool root = callee.receiver == 1;
    size_t scope = root ? 0 : callee.receiver - 2;
    if (scope >= document(p)->count || (root && callee.method != DOM_QUERY_SELECTOR &&
                                      callee.method != DOM_QUERY_ALL))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid selector receiver");
    sb_query_mode mode = callee.method == DOM_CLOSEST ? SB_QUERY_CLOSEST :
                         callee.method == DOM_MATCHES ? SB_QUERY_MATCHES :
                         root ? SB_QUERY_DOCUMENT : SB_QUERY_DESCENDANTS;
    replacement selector = {0};
    size_t found = SIZE_MAX, match_count = 0, capacity = 0;
    size_t *matches = NULL;
    bool all = callee.method == DOM_QUERY_ALL;
    int status = -1;
    js_value converted;
    if (!js_property_key(p, args[0], offset, &converted)) return false;
    bool prepared = copy_string(p, &selector, converted.string, offset);
    js_release(p, converted);
    if (prepared && all) {
        size_t needed = document(p)->count;
        matches = js_reserve(p, needed, sizeof(*matches), offset);
        if (matches) capacity = needed;
        else prepared = false;
    }
    if (prepared) {
        query_work work = {.p = p, .offset = offset};
        work.budget = (sb_style_budget){.remaining = SIZE_MAX, .until_poll = 1,
                                       .cancelled = query_cancelled, .context = &work};
        sb_view owner = {.style_budget = &work.budget};
        owner.limits.memory_bytes = p->s.limits.memory_bytes - p->live_bytes;
        sb_arena scratch = {.view = &owner};
        const dom_binding *dom = binding_for(p);
        sb_document_change changes[DOM_UPDATE_LIMIT];
        export_changes(dom, changes);
        sb_selector_query query = {.mode = mode, .scope = scope, .count = dom->change_count, .changes = changes,
                                   .matches = matches, .match_capacity = capacity,
                                   .match_count = all ? &match_count : NULL};
        sb_document doc = *document(p);
        doc.arena = scratch;
        status = sb_css_query(&doc, &scratch, selector.bytes, &query, &found);
        if (p->live_bytes + owner.peak_used > p->s.result->memory_bytes)
            p->s.result->memory_bytes = p->live_bytes + owner.peak_used;
        sb_release(&scratch);
    }
    p->live_bytes -= selector.capacity;
    free(selector.bytes);
    if (p->s.status != SB_SCRIPT_OK || status <= 0) {
        p->live_bytes -= capacity * sizeof(*matches);
        free(matches);
        if (p->s.status != SB_SCRIPT_OK) return false;
        if (status < 0) return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "selector resource limit exceeded");
        return js_raise(&p->s, SB_SCRIPT_SYNTAX, offset, "invalid selector");
    }
    if (all) {
        if (match_count > (SIZE_MAX - sizeof(dom_node_list)) / sizeof(*matches)) {
            p->live_bytes -= capacity * sizeof(*matches); free(matches);
            return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "NodeList too large");
        }
        dom_node_list *list = js_new_host_payload(p, sizeof(*list) + match_count * sizeof(*matches), offset, out);
        if (list) {
            list->kind = DOM_PAYLOAD_NODELIST;
            list->count = match_count;
            memcpy(list->nodes, matches, match_count * sizeof(*matches));
        }
        p->live_bytes -= capacity * sizeof(*matches); free(matches);
        return list != NULL;
    }
    if (mode == SB_QUERY_MATCHES)
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = found != SIZE_MAX};
    else if (found == SIZE_MAX)
        *out = (js_value){.kind = SB_SCRIPT_NULL};
    else return js_host_object(p, found + 2, offset, out);
    return true;
}

/* Keep the query in a GC-managed native payload; membership is always live. */
static bool get_live_collection(program *p, js_value callee, const js_value *args, size_t argc,
                                size_t offset, js_value *out) {
    bool root = callee.receiver == 1;
    if ((callee.method == DOM_GET_BY_NAME && !root) || (!root && (callee.receiver < 2 || callee.receiver >= CHILDREN_BASE ||
        callee.receiver - 2 >= document(p)->count || !document(p)->nodes[callee.receiver - 2].tag)))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid collection receiver");
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing collection query");
    js_value key;
    if (!js_property_key(p, args[0], offset, &key)) return false;
    replacement value = {0};
    bool ok = copy_string(p, &value, key.string, offset);
    js_release(p, key);
    if (!ok) { free_replacement(p, &value); return false; }
    size_t length = strlen(value.bytes);
    if (length > SIZE_MAX - sizeof(dom_live_collection) - 1) {
        free_replacement(p, &value);
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "collection query too large");
    }
    dom_live_collection *list = js_new_host_payload(p, sizeof(*list) + length + 1, offset, out);
    if (list) {
        list->kind = DOM_PAYLOAD_LIVE_COLLECTION;
        list->root = root ? 0 : callee.receiver - 2;
        list->document_root = root; list->length = length;
        list->filter = callee.method == DOM_GET_BY_TAG ? LIVE_BY_TAG :
                       callee.method == DOM_GET_BY_NAME ? LIVE_BY_NAME : LIVE_BY_CLASS;
        memcpy(list->names, value.bytes, length + 1);
    }
    free_replacement(p, &value); return list != NULL;
}

/* Parent links are walked rather than assuming array order. */
static bool node_contains(program *p, js_value callee, const js_value *args, size_t argc,
                          size_t offset, js_value *out) {
    size_t receiver = callee.receiver;
    if (receiver != 1 && (receiver < 2 || receiver >= CHILDREN_BASE ||
        receiver - 2 >= document(p)->count || !document(p)->nodes[receiver - 2].tag))
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid Node receiver");
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing Node argument");
    bool result = false;
    if (args[0].kind != SB_SCRIPT_NULL && args[0].kind != SB_SCRIPT_UNDEFINED) {
        size_t target = js_host_id(args[0]);
        if (target == 1) result = receiver == 1;
        else {
            if (target < 2 || target >= CHILDREN_BASE || target - 2 >= document(p)->count ||
                !document(p)->nodes[target - 2].tag)
                return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "expected a Node or null");
            size_t cursor = target - 2, visited = 0;
            for (;;) {
                if (!js_step(&p->s, offset)) return false;
                const sb_document *doc = document(p);
                if (cursor >= doc->count || ++visited > doc->count)
                    return js_fail(&p->s, SB_SCRIPT_INVALID, offset, "invalid document parent links");
                if ((receiver == 1 && cursor == 0) || (receiver >= 2 && cursor == receiver - 2)) {
                    result = true; break;
                }
                if (!cursor) break;
                cursor = doc->nodes[cursor].parent;
            }
        }
    }
    *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = result};
    return true;
}

static bool call_method(program *p, js_value callee, const js_value *args, size_t argc,
                        size_t offset, js_value *out) {
    if (callee.method == DOM_GET_BY_CLASS || callee.method == DOM_GET_BY_TAG || callee.method == DOM_GET_BY_NAME)
        return get_live_collection(p, callee, args, argc, offset, out);
    if (callee.method == DOM_LIVE_COLLECTION_ITEM || callee.method == DOM_LIVE_COLLECTION_NAMED_ITEM)
        return live_collection_item(p, callee, args, argc, offset, callee.method == DOM_LIVE_COLLECTION_NAMED_ITEM, out);
    if (callee.method == DOM_NODE_CONTAINS) return node_contains(p, callee, args, argc, offset, out);
    if (callee.method == DOM_GET_ROOT_NODE) {
        size_t receiver = callee.receiver;
        if (receiver != 1 && (receiver < 2 || receiver >= CHILDREN_BASE ||
            receiver - 2 >= document(p)->count || !document(p)->nodes[receiver - 2].tag))
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid Node receiver");
        return js_host_object(p, 1, offset, out);
    }
    if (callee.method == DOM_CHILDREN_NAMED_ITEM) return children_named_item(p, callee, args, argc, offset, out);
    if (callee.method == DOM_CHILDREN_ITEM) return children_item(p, callee, args, argc, offset, out);
    if (callee.method == DOM_NODELIST_ITEM) return node_list_item(p, callee, args, argc, offset, out);
    if (callee.method == DOM_CLASS_STRING) {
        if (callee.receiver < CLASSLIST_BASE || callee.receiver >= DATASET_BASE ||
            callee.receiver - CLASSLIST_BASE >= document(p)->count)
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid classList receiver");
        return class_value(p, callee.receiver - CLASSLIST_BASE, offset, out);
    }
    if (callee.method == DOM_CLASS_ITEM)
        return class_item(p, callee, args, argc, offset, out);
    if (callee.method == DOM_CLASS_ADD || callee.method == DOM_CLASS_REMOVE ||
        callee.method == DOM_CLASS_CONTAINS || callee.method == DOM_CLASS_TOGGLE ||
        callee.method == DOM_CLASS_REPLACE)
        return class_method(p, callee, args, argc, offset, out);
    if (callee.method == DOM_PREVENT_DEFAULT) {
        void *payload = js_host_payload(callee);
        if (!payload_is(payload, DOM_PAYLOAD_EVENT))
            return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "invalid event receiver");
        dom_event *event = payload;
        if (event->cancelable) event->prevented = true;
        *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        return true;
    }
    if (callee.method == DOM_QUEUE_MICROTASK)
        return dom_enqueue(p, args, argc, offset, out);
    if (callee.method == DOM_SET_TIMEOUT || callee.method == DOM_CLEAR_TIMEOUT)
        return dom_timeout(p, callee, args, argc, offset, out);
    if (callee.method == DOM_GET_ATTRIBUTE_NAMES) return attribute_names(p, callee, offset, out);
    if (callee.method == DOM_HAS_ATTRIBUTES) return has_attributes(p, callee, offset, out);
    if (callee.method == DOM_TOGGLE_ATTRIBUTE) return toggle_class_attribute(p, callee, args, argc, offset, out);
    if (callee.method == DOM_SET_ATTRIBUTE) return set_class_attribute(p, callee, args, argc, offset, out);
    if (callee.method == DOM_REMOVE_ATTRIBUTE) return remove_class_attribute(p, callee, args, argc, offset, out);
    if (callee.method == DOM_GET_ATTRIBUTE || callee.method == DOM_HAS_ATTRIBUTE ||
        callee.method == DOM_GET_ATTRIBUTE_NS || callee.method == DOM_HAS_ATTRIBUTE_NS)
        return attribute_method(p, callee, args, argc, offset, out);
    if (callee.method == DOM_QUERY_SELECTOR || callee.method == DOM_QUERY_ALL || callee.method == DOM_MATCHES || callee.method == DOM_CLOSEST)
        return query_method(p, callee, args, argc, offset, out);
    if (callee.method != DOM_GET_ELEMENT)
        return dom_listen(p, callee, args, argc, offset, out);
    if (!argc) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing element ID");
    js_value converted;
    if (!js_property_key(p, args[0], offset, &converted)) return false;
    const js_string *name = converted.string;
    size_t found = SIZE_MAX;
    bool ok = true;
    if (name->length) {
        const sb_document *doc = document(p);
        size_t i = 0;
        do {
            if (!js_step(&p->s, offset)) { ok = false; break; }
            const sb_node *node = &doc->nodes[i];
            if (!node->tag || !*node->id) continue;
            text_cursor c = {.expected = name};
            if (!append_text(p, &c, node->id, offset)) { ok = false; break; }
            if (!c.mismatch && c.length == name->length) { found = i; break; }
        } while ((i = sb_next_node(doc, 0, i)) != 0);
    }
    js_release(p, converted);
    if (!ok) return false;
    if (found != SIZE_MAX) return js_host_object(p, found + 2, offset, out);
    *out = (js_value){.kind = SB_SCRIPT_NULL};
    return true;
}

sb_script_status sb_script_dom_create(sb_view *view, const char *source, size_t length,
                                      const sb_script_options *options,
                                      sb_script_realm **out, sb_script_result *result) {
    static const js_host host = {
        .global = global, .attach = attach, .detach = detach,
        .valid = valid, .can_eval = can_eval, .running = running, .flush = flush,
        .read = read_property, .read_key = read_key, .read_index = read_index, .indexed_length = indexed_length,
        .iterable_length = indexed_length, .node_list = node_list,
        .write = write_property, .write_key = write_key, .call = call_method
    };
    return js_realm_create(source, length, options, &host, view, out, result);
}

sb_script_status sb_script_dom_flush(sb_script_realm *realm) {
    return js_realm_flush(realm);
}

/* An escaping exception is reported to the host after delivery. Resource
 * failures remain terminal, take precedence and roll back staged writes. */
void dom_invoke(program *p, size_t function, size_t offset, const js_value *argument,
                js_exception *first_error) {
    js_invoke_callback(p, function, offset, argument);
    if (!p->s.uncaught) return;
    sb_script_result *result = p->s.result;
    if (first_error->status == SB_SCRIPT_OK)
        *first_error = (js_exception){p->s.status, result->offset, result->message};
    p->s.status = SB_SCRIPT_OK;
    p->s.uncaught = false;
    result->offset = 0;
    result->message = "";
}
