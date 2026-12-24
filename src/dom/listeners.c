#include "binding.h"
#include <stdlib.h>

/* Evaluation can produce distinct functions with the same routine body.
 * Only registration needs the instance ID. All bodies use script globals. */
struct dom_listener {
    dom_listener *next;
    size_t node, function, instance, offset;
    sb_event_type type;
    bool removed;
};

void dom_free_listeners(dom_binding *dom) {
    while (dom->first) {
        dom_listener *next = dom->first->next;
        free(dom->first);
        dom->first = next;
    }
}

static void unlink_listener(program *p, dom_listener *previous, dom_listener *item) {
    dom_binding *dom = binding_for(p);
    if (previous) previous->next = item->next;
    else dom->first = item->next;
    if (dom->last == item) dom->last = previous;
    p->live_bytes -= sizeof(*item);
    free(item);
}

static const char *const event_names[] = {
    [SB_CLICK] = "click", [SB_INPUT] = "input", [SB_CHANGE] = "change", [SB_SUBMIT] = "submit",
    [SB_INVALID] = "invalid"
};
#define EVENT_COUNT (sizeof event_names / sizeof event_names[0])

static bool matches(const js_string *s, const char *name) {
    if (s->length != strlen(name)) return false;
    for (size_t i = 0; i < s->length; ++i)
        if (s->units[i] != (unsigned char)name[i]) return false;
    return true;
}

bool dom_listen(program *p, js_value callee, const js_value *args, size_t argc,
                size_t offset, js_value *out) {
    if (argc < 2) return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "missing listener argument");
    if (argc != 2 || args[0].kind != SB_SCRIPT_STRING)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "expected event name and listener");
    size_t index = 0;
    while (index < EVENT_COUNT && !matches(args[0].string, event_names[index])) ++index;
    if (index == EVENT_COUNT) return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "unsupported event type");
    sb_event_type type = (sb_event_type)index;

    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    if (args[1].kind == SB_SCRIPT_NULL || args[1].kind == SB_SCRIPT_UNDEFINED) return true;
    if (args[1].kind != SB_SCRIPT_FUNCTION || args[1].function >= p->function_count)
        return js_raise(&p->s, SB_SCRIPT_TYPE, offset, "expected a script function");
    size_t node = callee.receiver - 2, function = args[1].function;
    dom_binding *dom = binding_for(p);
    dom_listener *previous = NULL;
    for (dom_listener *item = dom->first; item; previous = item, item = item->next) {
        if (!js_step(&p->s, offset)) return false;
        if (item->removed || item->node != node || item->type != type ||
            item->function != function || item->instance != args[1].instance) continue;
        if (callee.method == DOM_REMOVE_LISTENER) {
            if (dom->delivering) item->removed = true;
            else unlink_listener(p, previous, item);
        }
        return true;
    }
    if (callee.method == DOM_REMOVE_LISTENER) return true;
    dom_listener *item = js_reserve(p, 1, sizeof(*item), offset);
    if (!item) return false;
    *item = (dom_listener){.node = node, .function = function, .instance = args[1].instance,
                           .type = type, .offset = offset};
    if (dom->last) dom->last->next = item;
    else dom->first = item;
    dom->last = item;
    return true;
}

typedef struct {
    const sb_view *view;
    const sb_event *event;
    unsigned flags;
    js_exception first_error;
} delivery;

bool dom_read_event(program *p, const instruction *key, js_value base, const dom_event *event,
                    js_value *out) {
    size_t at = key->offset, length = key->name.length;
    if (js_matches(p, at, length, "type"))
        return js_ascii_string(p, event_names[event->type], at, out);
    if (event->type == SB_SUBMIT && js_matches(p, at, length, "submitter")) {
        if (event->submitter) return js_host_object(p, event->submitter + 2, at, out);
        *out = (js_value){.kind = SB_SCRIPT_NULL};
        return true;
    }
    if (js_matches(p, at, length, "target"))
        return js_host_object(p, event->target + 2, at, out);
    if (js_matches(p, at, length, "currentTarget")) {
        if (event->active) return js_host_object(p, event->target + 2, at, out);
        *out = (js_value){.kind = SB_SCRIPT_NULL};
    } else if (js_matches(p, at, length, "cancelable"))
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = event->cancelable};
    else if (js_matches(p, at, length, "defaultPrevented"))
        *out = (js_value){.kind = SB_SCRIPT_BOOLEAN, .number = event->prevented};
    else if (js_matches(p, at, length, "preventDefault")) {
        *out = (js_value){.kind = SB_SCRIPT_FUNCTION, .function = SIZE_MAX,
                          .method = DOM_PREVENT_DEFAULT, .receiver = 0};
        if (key->token == JS_LPAREN) {
            out->object_receiver = true;
            out->object = base.object;
        }
    } else return js_fail(&p->s, SB_SCRIPT_TYPE, at, "unsupported event property");
    return true;
}

static void deliver(program *p, void *context) {
    delivery *d = context;
    dom_binding *dom = binding_for(p);
    const sb_event *event = d->event;
    if (dom->jobs) {
        d->first_error = (js_exception){SB_SCRIPT_INVALID, 0, "microtask checkpoint required"};
        return;
    }
    if (!event || d->view != dom->ref.view || d->view->current_event != event ||
        event->phase != SB_AT_TARGET || (size_t)event->type >= EVENT_COUNT) {
        d->first_error = (js_exception){SB_SCRIPT_INVALID, 0, "expected an active target event"};
        return;
    }

    /* Snapshot the tail, not the records. Removals take effect immediately
     * but keep their links until iteration ends. New records wait. */
    dom->delivering = true;
    dom_event *shared = NULL;
    dom_listener *last = dom->last;
    for (dom_listener *item = dom->first; item; item = item->next) {
        if (!js_step(&p->s, item->offset)) break;
        if (!item->removed && item->node == event->target && item->type == event->type) {
            if (!shared) {
                /* No borrowed view or event pointer escapes this call. The
                 * shared root spans the gaps between listeners and jobs. */
                shared = js_new_host_payload(p, sizeof(*shared), item->offset, &p->host_root);
                if (!shared) break;
                *shared = (dom_event){.kind = DOM_PAYLOAD_EVENT, .target = event->target, .type = event->type,
                                      .submitter = event->submitter, .active = true,
                                      .cancelable = event->cancelable,
                                      .prevented = event->default_prevented};
            }
            dom_invoke(p, item->function, item->offset, &p->host_root, &d->first_error);
            dom_drain(p, &d->first_error);
            if (p->s.status != SB_SCRIPT_OK) break;
        }
        if (item == last) break;
    }
    if (shared) {
        shared->active = false;
        if (shared->cancelable && shared->prevented) d->flags = SB_PREVENT_DEFAULT;
        p->host_root = (js_value){0};
    }
    dom->delivering = false;
    dom_listener *previous = NULL;
    for (dom_listener *item = dom->first; item; ) {
        dom_listener *next = item->next;
        if (item->removed) unlink_listener(p, previous, item);
        else previous = item;
        item = next;
    }
}

sb_script_status sb_script_dom_dispatch(sb_script_realm *realm, const sb_view *view,
                                        const sb_event *event, sb_script_result *result) {
    unsigned ignored;
    return sb_script_dom_dispatch_with_flags(realm, view, event, &ignored, result);
}

sb_script_status sb_script_dom_dispatch_with_flags(sb_script_realm *realm, const sb_view *view,
                                                   const sb_event *event, unsigned *flags,
                                                   sb_script_result *result) {
    delivery d = {.view = view, .event = event};
    sb_script_status status = js_realm_enter(realm, flags ? deliver : NULL, &d,
                                             &d.first_error, result);
    if (flags) *flags = d.flags;
    return status;
}
