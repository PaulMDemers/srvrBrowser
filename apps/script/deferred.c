#include "deferred.h"
#include "local.h"
#include "core/url.h"
#include "html/deferred.h"
#include <stdlib.h>
#include <string.h>

static sb_script_status invalid(sb_script_result *result, const char *reason) {
    if (result) *result = (sb_script_result){.message = reason};
    return SB_SCRIPT_INVALID;
}

static void account(const sb_script_result *result, size_t *steps, size_t *peak) {
    *steps = *steps > SIZE_MAX - result->steps ? SIZE_MAX : *steps + result->steps;
    if (*peak < result->memory_bytes) *peak = result->memory_bytes;
}

static sb_script_status initialize(sb_view *view, int root_fd, const char *base,
                                   const sb_deferred *scripts, const sb_script_options *limits,
                                   sb_script_realm **out, sb_script_result *result) {
    size_t remaining = limits->source_bytes, steps = 0, peak = 0;
    sb_script_status status = SB_SCRIPT_OK;
    sb_script_realm *realm = NULL;
    /* A poll can close the view or replace its document between any two
     * reads, including before the first realm exists. */
    sb_document_ref ref;
    sb_document_attach(view, &ref);
    for (size_t i = 0; i < scripts->count; ++i) {
        *result = (sb_script_result){.source_index = i, .message = ""};
        char path[1024];
        if (sb_resolve_path(base, scripts->src[i], path, sizeof(path)) ||
            !*path || !strcmp(path, base)) {
            result->message = "invalid local script path";
            status = SB_SCRIPT_INVALID;
            break;
        }
        if (limits->cancelled && limits->cancelled(limits->context)) {
            result->message = "script load cancelled";
            status = SB_SCRIPT_CANCELLED;
            break;
        }
        if (!ref.view) {
            result->message = "document retired before script load";
            status = SB_SCRIPT_INVALID;
            break;
        }
        unsigned char *bytes;
        size_t length;
        if (local_read(root_fd, path, remaining, &bytes, &length)) {
            result->message = "cannot read local script within limit";
            status = SB_SCRIPT_INVALID;
            break;
        }
        remaining -= length;
        if (!realm)
            status = sb_script_dom_create(ref.view, (const char *)bytes, length,
                                          limits, &realm, result);
        else
            status = sb_script_realm_eval(realm, (const char *)bytes, length, result);
        free(bytes);
        account(result, &steps, &peak);
        if (status != SB_SCRIPT_OK) break;

        /* Discard the top-level completion before running this script's
         * jobs. Later scripts see staged writes through the same realm. */
        sb_script_result_dispose(result);
        status = sb_script_dom_checkpoint(realm, result);
        account(result, &steps, &peak);
        if (status != SB_SCRIPT_OK) break;
        result->source_index = i;
    }
    sb_document_detach(&ref);
    result->steps = steps;
    result->memory_bytes = peak;
    if (status == SB_SCRIPT_OK) {
        status = sb_script_dom_flush(realm);
        if (status != SB_SCRIPT_OK) result->message = "cannot publish script initialization";
    }
    if (status != SB_SCRIPT_OK) {
        sb_script_realm_destroy(realm);
        return status;
    }
    *out = realm;
    return SB_SCRIPT_OK;
}

sb_script_status sb_script_local_load(sb_view *view, int root_fd, const char *entry, int width,
                                      const sb_script_options *options, sb_script_realm **out,
                                      sb_script_result *result) {
    if (out) *out = NULL;
    if (!out || !result || !view || view->dispatching || root_fd < 0 || width < 1 ||
        !entry || !*entry)
        return invalid(result, "invalid local script load");
    char base[1024];
    size_t n = strlen(entry);
    if (n >= sizeof(base) || !sb_normalized_base(entry, n))
        return invalid(result, "invalid local entry path");
    /* The caller may have borrowed the entry from the previous page. */
    memcpy(base, entry, n + 1);
    sb_script_options limits = options ? *options : sb_script_defaults();
    unsigned char *bytes;
    size_t length;
    if (local_read(root_fd, base, view->limits.input_bytes, &bytes, &length))
        return invalid(result, "cannot read local page within limit");

    view->error = NULL;
    sb_document candidate = {.arena.view = view, .title = ""};
    sb_deferred script;
    int failed = sb_parse_deferred(&candidate, bytes, length, &script);
    free(bytes);
    if (failed) {
        sb_release(&candidate.arena);
        sb_fail(view, "document parse failed");
        return invalid(result, sb_view_error(view));
    }
    if (sb_commit_document(view, &candidate, width))
        return invalid(result, sb_view_error(view));
    if (script.error) return invalid(result, script.error);
    return initialize(view, root_fd, base, &script, &limits, out, result);
}
