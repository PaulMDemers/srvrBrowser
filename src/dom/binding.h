#ifndef SB_DOM_BINDING_H
#define SB_DOM_BINDING_H
#include <srvr_browser/script_dom.h>
#include "core/internal.h"
#include "script/program.h"

/* Pending values belong to the realm until the host publishes them. */
typedef struct {
    char *bytes;
    size_t capacity;
} replacement;

enum {
    DOM_GET_ELEMENT = 1, DOM_ADD_LISTENER, DOM_REMOVE_LISTENER,
    DOM_SET_TIMEOUT, DOM_CLEAR_TIMEOUT, DOM_QUEUE_MICROTASK, DOM_PREVENT_DEFAULT,
    DOM_GET_ATTRIBUTE, DOM_GET_ATTRIBUTE_NS, DOM_GET_ATTRIBUTE_NAMES, DOM_HAS_ATTRIBUTE, DOM_HAS_ATTRIBUTE_NS, DOM_HAS_ATTRIBUTES, DOM_SET_ATTRIBUTE, DOM_REMOVE_ATTRIBUTE, DOM_TOGGLE_ATTRIBUTE, DOM_QUERY_SELECTOR, DOM_QUERY_ALL, DOM_MATCHES, DOM_CLOSEST, DOM_NODE_CONTAINS, DOM_GET_ROOT_NODE, DOM_GET_BY_CLASS, DOM_GET_BY_TAG, DOM_GET_BY_NAME,
    DOM_NODELIST_ITEM, DOM_CHILDREN_ITEM, DOM_CHILDREN_NAMED_ITEM,
    DOM_LIVE_COLLECTION_ITEM, DOM_LIVE_COLLECTION_NAMED_ITEM,
    DOM_CLASS_ADD, DOM_CLASS_REMOVE, DOM_CLASS_CONTAINS, DOM_CLASS_TOGGLE, DOM_CLASS_REPLACE, DOM_CLASS_ITEM, DOM_CLASS_STRING
};
enum { DOM_PAYLOAD_EVENT = 1, DOM_PAYLOAD_NODELIST, DOM_PAYLOAD_LIVE_COLLECTION };
typedef struct {
    unsigned kind;
    size_t target, submitter;
    sb_event_type type;
    bool active, cancelable, prevented;
} dom_event;
typedef struct dom_listener dom_listener;
typedef struct dom_timer dom_timer;
typedef struct dom_job dom_job;

enum { DOM_UPDATE_LIMIT = 32 };
typedef struct {
    size_t target;
    replacement classes, text;
    bool classes_removed, classes_appended;
} dom_change;

typedef struct {
    sb_document_ref ref;
    dom_listener *first, *last;
    bool delivering;
    dom_timer *timers;
    dom_job *jobs, *last_job;
    uint64_t now;
    int32_t last_timer_id;
    unsigned nesting;
    size_t change_count;
    dom_change changes[DOM_UPDATE_LIMIT];
} dom_binding;

static inline dom_binding *binding_for(const program *p) { return p->host.context; }

bool dom_listen(program *p, js_value callee, const js_value *args, size_t argc,
                size_t offset, js_value *out);
void dom_free_listeners(dom_binding *dom);
bool dom_timeout(program *p, js_value callee, const js_value *args, size_t argc,
                 size_t offset, js_value *out);
void dom_free_timers(dom_binding *dom);
bool dom_busy(const dom_binding *dom);
bool dom_enqueue(program *p, const js_value *args, size_t argc, size_t offset, js_value *out);
size_t dom_drop_jobs(dom_binding *dom);
void dom_drain(program *p, js_exception *error);
void dom_invoke(program *p, size_t function, size_t offset, const js_value *argument,
                js_exception *first_error);
bool dom_read_event(program *p, const instruction *key, js_value base, const dom_event *event,
                    js_value *out);
#endif
