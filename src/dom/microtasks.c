#include "binding.h"
#include <stdlib.h>

struct dom_job {
    dom_job *next;
    size_t function, offset;
};

static void pop(dom_binding *dom) {
    dom_job *job = dom->jobs;
    dom->jobs = job->next;
    if (!dom->jobs) dom->last_job = NULL;
    free(job);
}

size_t dom_drop_jobs(dom_binding *dom) {
    size_t bytes = 0;
    while (dom->jobs) {
        pop(dom);
        bytes += sizeof(dom_job);
    }
    return bytes;
}

bool dom_enqueue(program *p, const js_value *args, size_t argc, size_t offset, js_value *out) {
    if (argc != 1 || args[0].kind != SB_SCRIPT_FUNCTION || args[0].function >= p->function_count)
        return js_fail(&p->s, SB_SCRIPT_TYPE, offset, "expected one script function");
    dom_job *job = js_reserve(p, 1, sizeof(*job), offset);
    if (!job) return false;
    dom_binding *dom = binding_for(p);
    *job = (dom_job){.function = args[0].function, .offset = offset};
    if (dom->last_job) dom->last_job->next = job;
    else dom->jobs = job;
    dom->last_job = job;
    *out = (js_value){.kind = SB_SCRIPT_UNDEFINED};
    return true;
}

/* New jobs append to the same queue. A recursive producer cannot reset
 * the execution budget or grow the native stack by scheduling itself. */
void dom_drain(program *p, js_exception *error) {
    dom_binding *dom = binding_for(p);
    while (p->s.status == SB_SCRIPT_OK && dom->jobs) {
        dom_job job = *dom->jobs;
        pop(dom);
        p->live_bytes -= sizeof(job);
        if (!js_step(&p->s, job.offset)) break;
        dom_invoke(p, job.function, job.offset, NULL, error);
    }
}

static void checkpoint(program *p, void *context) {
    js_exception *error = context;
    if (dom_busy(binding_for(p))) {
        *error = (js_exception){SB_SCRIPT_INVALID, 0, "document is busy"};
        return;
    }
    dom_drain(p, error);
}

sb_script_status sb_script_dom_checkpoint(sb_script_realm *realm, sb_script_result *result) {
    js_exception error = {0};
    return js_realm_enter(realm, checkpoint, &error, &error, result);
}
