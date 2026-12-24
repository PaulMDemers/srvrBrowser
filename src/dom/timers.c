#include "binding.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>

/* A test host advances a realm-local clock explicitly. The queue is sorted
 * by deadline, inserting after older entries with the same deadline. */
struct dom_timer {
    dom_timer *next;
    uint64_t due;
    size_t function, offset;
    int32_t id;
    unsigned nesting;
};

void dom_free_timers(dom_binding *dom) {
    while (dom->timers) {
        dom_timer *next = dom->timers->next;
        free(dom->timers);
        dom->timers = next;
    }
}

static void remove_timer(program *p, dom_timer **link) {
    dom_timer *timer = *link;
    *link = timer->next;
    p->live_bytes -= sizeof(*timer);
    free(timer);
}

static bool integer_arg(program *p, js_value arg, size_t offset, int32_t *value) {
    if (arg.kind != SB_SCRIPT_NUMBER || !isfinite(arg.number) || arg.number < INT32_MIN ||
        arg.number > INT32_MAX || trunc(arg.number) != arg.number)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "expected a signed 32-bit integer");
    *value = (int32_t)arg.number;
    return true;
}

bool dom_timeout(program *p, js_value callee, const js_value *args, size_t argc,
                 size_t offset, js_value *out) {
    dom_binding *dom = binding_for(p);
    dom_timer **link = &dom->timers;
    if (callee.method == DOM_CLEAR_TIMEOUT) {
        if (argc > 1) return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "expected at most one timer ID");
        int32_t id = 0;
        if (argc && !integer_arg(p, args[0], offset, &id)) return false;
        while (id > 0 && *link) {
            if (!js_step(&p->s, offset)) return false;
            if ((*link)->id == id) {
                remove_timer(p, link);
                break;
            }
            link = &(*link)->next;
        }
        *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
        return true;
    }

    if (!argc || argc > 2 || args[0].kind != SB_SCRIPT_FUNCTION || args[0].function >= p->function_count)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "expected a script function and optional delay");
    int32_t delay = 0;
    if (argc == 2 && !integer_arg(p, args[1], offset, &delay)) return false;
    if (delay < 0) delay = 0;
    if (dom->nesting > 5 && delay < 4) delay = 4;
    if (dom->last_timer_id == INT32_MAX || UINT64_MAX - dom->now < (uint64_t)delay)
        return js_fail(&p->s, SB_SCRIPT_LIMIT, offset, "timer ID or deadline exhausted");
    uint64_t due = dom->now + (uint64_t)delay;
    while (*link && (*link)->due <= due) {
        if (!js_step(&p->s, offset)) return false;
        link = &(*link)->next;
    }
    dom_timer *timer = js_reserve(p, 1, sizeof(*timer), offset);
    if (!timer) return false;
    *timer = (dom_timer){.next = *link, .due = due, .function = args[0].function,
                         .offset = offset, .id = ++dom->last_timer_id, .nesting = dom->nesting + 1};
    *link = timer;
    *out = (js_value){.kind = SB_SCRIPT_NUMBER, .number = timer->id};
    return true;
}

typedef struct {
    uint64_t now;
    int fired;
    js_exception error;
} pump;

static bool advance_clock(dom_binding *dom, uint64_t now, js_exception *error) {
    if (dom_busy(dom) || dom->jobs || now < dom->now) {
        *error = (js_exception){SB_SCRIPT_INVALID, 0, "busy view, pending jobs or backward clock"};
        return false;
    }
    dom->now = now;
    return true;
}

static void run_due(program *p, void *context) {
    pump *request = context;
    dom_binding *dom = binding_for(p);
    if (!advance_clock(dom, request->now, &request->error)) return;
    if (!dom->timers || dom->timers->due > dom->now) return;

    /* Consume before polling or invoking user code. Interruptions cannot
     * replay this callback, and nested timers wait for another host turn. */
    dom_timer timer = *dom->timers;
    remove_timer(p, &dom->timers);
    request->fired = 1;
    dom->nesting = timer.nesting;
    if (js_step(&p->s, timer.offset))
        dom_invoke(p, timer.function, timer.offset, NULL, &request->error);
    dom->nesting = 0;
    dom_drain(p, &request->error);
}

sb_script_status sb_script_dom_pump(sb_script_realm *realm, uint64_t now_ms,
                                    int *fired, sb_script_result *result) {
    pump request = {.now = now_ms};
    sb_script_status status = js_realm_enter(realm, fired ? run_due : NULL, &request,
                                             &request.error, result);
    if (fired) *fired = request.fired;
    return status;
}

typedef struct {
    uint64_t now;
    int wait;
    js_exception error;
} clock_query;

static void set_clock(program *p, void *context) {
    clock_query *request = context;
    dom_binding *dom = binding_for(p);
    if (!advance_clock(dom, request->now, &request->error)) return;
    if (dom->timers) {
        if (dom->timers->due <= dom->now) request->wait = 0;
        else {
            uint64_t delay = dom->timers->due - dom->now;
            request->wait = delay > INT_MAX ? INT_MAX : (int)delay;
        }
    }
}

sb_script_status sb_script_dom_clock(sb_script_realm *realm, uint64_t now_ms, int *wait_ms) {
    clock_query request = {.now = now_ms, .wait = -1};
    sb_script_result result = {0};
    sb_script_status status = js_realm_enter(realm, wait_ms ? set_clock : NULL, &request,
                                             &request.error, &result);
    if (wait_ms) *wait_ms = request.wait;
    sb_script_result_dispose(&result);
    return status;
}
