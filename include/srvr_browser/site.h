#ifndef SRVR_BROWSER_SITE_H
#define SRVR_BROWSER_SITE_H
#include <srvr_browser/view.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A site borrows one view, which must outlive it. All calls run on its
 * owner's thread. The provider owns transport and may reply in any order. */
typedef struct sb_site sb_site;
typedef enum { SB_HTML, SB_STYLESHEET, SB_BITMAP } sb_resource_kind;
typedef struct {
    uint64_t generation;
    unsigned id;
    sb_resource_kind kind;
    size_t limit;
    char path[1024]; /* decoded, relative to the directory or HTTPS origin */
    unsigned hop; /* zero for the initial request, incremented on redirect */
} sb_request;

sb_site *sb_site_create(sb_view *view);
/* Controlled HTTPS only. The origin is exactly https://127.0.0.1:port.
 * The caller supplies a transport that verifies TLS, disables proxies and
 * automatic redirects, and requests only the URL returned below. */
sb_site *sb_site_create_loopback(sb_view *view, unsigned port);
unsigned sb_site_https_port(const sb_site *site); /* zero for local sites */
void sb_site_destroy(sb_site *site);
/* Called once for each outstanding provider request discarded on stop,
 * replacement or destruction. Borrowed during this call. Never re-enter the site. */
typedef void (*sb_cancel_fn)(void *context, const sb_request *request);
void sb_site_set_cancel_handler(sb_site *site, sb_cancel_fn cancel, void *context);
void sb_site_cancel(sb_site *site);
/* Pass current scroll, not the desired destination. Return -1 on failure,
 * 0 on immediate commit, 1 when the host should service pending requests. */
int sb_site_open(sb_site *site, const char *href, int scroll);
/* Explicit opt-in after SB_SUBMIT_FORM. Snapshot a visible submitter's
 * form from this site's committed page. Recheck required values without
 * sending events, honoring novalidate and formnovalidate. Only a same-origin loopback POST
 * with an explicit action is eligible. A 303 leads to a GET receipt.
 * Returns 1 queued or -1 refused. Never retry a POST automatically. */
enum { SB_POST_LIMIT = 65536 };
int sb_site_submit(sb_site *site, size_t submitter, int scroll);
int sb_site_history(sb_site *site, int direction, int scroll); /* -1 back or +1 forward */
int sb_site_reload(sb_site *site, int scroll);
int sb_site_can_move(const sb_site *site, int direction);
/* Return 1 for the next undispatched request, or 0 if none is ready.
 * Local completions borrow the bytes for one call. NULL denotes a failed read.
 * Return -1 on failure, 0 committed, 1 pending, 2 stale or duplicate. */
int sb_site_next(sb_site *site, sb_request *out);
int sb_site_complete(sb_site *site, const sb_request *request, const void *data, size_t length);
/* HTTPS only. Format a current request for transport (3200 bytes suffice).
 * Returns -1 on failure. Never use the decoded path directly as a URL. */
int sb_site_request_url(const sb_site *site, const sb_request *request, char *out, size_t capacity);
/* Query every dispatched HTTPS hop before starting it. Returns 1 for
 * POST with a borrowed application/x-www-form-urlencoded body, 0 for
 * GET with NULL/zero, or -1 on error. Length excludes the terminator.
 * Finish reading before responding or returning from cancellation. */
int sb_site_request_post(const sb_site *site, const sb_request *request,
                         const char **body, size_t *length);
/* Format the committed HTTPS document URL, excluding the fragment. */
int sb_site_current_url(const sb_site *site, char *out, size_t capacity);
enum { SB_HTTPS_FAILED = -1, SB_HTTPS_TLS = -2, SB_HTTPS_TIMEOUT = -3, SB_HTTPS_TOO_LARGE = -4 };
/* Submit one hop. Supply the HTTP status or one of the transport failures
 * above. Metadata and body are borrowed. Successful bodies must be non-NULL.
 * Same return codes as sb_site_complete. A redirect queues a new request. */
int sb_site_respond(sb_site *site, const sb_request *request, int status,
                    const char *content_type, const char *location, const void *data, size_t length);
const char *sb_site_path(const sb_site *site);  /* borrowed through next operation */
const char *sb_site_message(const sb_site *site);
int sb_site_scroll(const sb_site *site); /* clamp to viewport after commit */
#ifdef __cplusplus
}
#endif
#endif
