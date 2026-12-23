#include "core/internal.h"
#include "core/url.h"
#include "core/https_url.h"
#include <srvr_browser/site.h>
#include <stdlib.h>

enum { HISTORY = 64, RESOURCES = 64, REDIRECTS = 5, TOTAL_BYTES = 8 * 1024 * 1024 };
typedef struct {
    char path[1024], fragment[1024];
    sb_scroll_position position;
} entry;

typedef struct {
    sb_request request;
    size_t node;
    bool issued, complete;
} resource;

struct sb_site {
    sb_view *view;
    entry history[HISTORY], pending;
    int current, count, destination;
    sb_scroll_position old_position;
    bool push;
    uint64_t generation;
    sb_document candidate;
    sb_arena post_arena;
    const char *post_body;
    size_t post_length;
    uint64_t committed_parses;
    bool post_receipt;
    resource items[RESOURCES + 1];
    unsigned port, total, waiting;
    size_t bytes;
    const char *message;
    sb_cancel_fn cancel;
    void *cancel_context;
};

sb_site *sb_site_create(sb_view *view) {
    if (!view) return NULL;
    sb_site *site = calloc(1, sizeof(*site));
    if (site) {
        site->view = view;
        site->current = -1;
    }
    return site;
}

sb_site *sb_site_create_loopback(sb_view *view, unsigned port) {
    if (!port || port > 65535) return NULL;
    sb_site *site = sb_site_create(view);
    if (site) site->port = port;
    return site;
}

unsigned sb_site_https_port(const sb_site *s) {
    return s ? s->port : 0;
}

void sb_site_set_cancel_handler(sb_site *s, sb_cancel_fn cancel, void *context) {
    if (s) {
        s->cancel = cancel;
        s->cancel_context = context;
    }
}

static void release_post(sb_site *s) {
    sb_release(&s->post_arena);
    s->post_arena = (sb_arena){0};
    s->post_body = NULL;
    s->post_length = 0;
}

void sb_site_cancel(sb_site *s) {
    if (!s) return;
    if (s->cancel) {
        for (unsigned i = 0; i < s->total; ++i) {
            resource *r = &s->items[i];
            if (r->issued && !r->complete) s->cancel(s->cancel_context, &r->request);
        }
    }
    release_post(s);
    s->post_receipt = false;
    sb_release(&s->candidate.arena);
    s->candidate = (sb_document){.arena.view = s->view, .title = ""};
    s->total = s->waiting = 0;
    s->bytes = 0;
    ++s->generation;
    s->message = NULL;
}

void sb_site_destroy(sb_site *s) {
    sb_site_cancel(s);
    free(s);
}

static int error(sb_site *s, const char *reason) {
    sb_site_cancel(s);
    s->message = reason;
    return -1;
}

int sb_site_can_move(const sb_site *s, int dir) {
    return s && s->current >= 0 && (dir == 1 || dir == -1) &&
           s->current + dir >= 0 && s->current + dir < s->count;
}

const char *sb_site_path(const sb_site *s) {
    return s && s->current >= 0 ? s->history[s->current].path : "";
}

const char *sb_site_message(const sb_site *s) {
    return s && s->message ? s->message : "";
}

int sb_site_scroll(const sb_site *s) {
    if (!s || s->current < 0) return 0;
    const entry *page = &s->history[s->current];
    if (page->position.offset >= 0)
        return sb_view_restore_scroll(s->view, page->position);
    int y = sb_view_fragment_y(s->view, page->fragment);
    return y > 0 ? y : 0;
}

static void commit_history(sb_site *s) {
    if (s->current >= 0) s->history[s->current].position = s->old_position;
    if (s->push) {
        if (s->current == HISTORY - 1) {
            memmove(s->history, s->history + 1, sizeof(entry) * (HISTORY - 1));
            --s->current;
        }
        s->destination = s->current + 1;
        s->count = s->destination + 1;
        if (*s->pending.fragment) {
            /* The initial page may be committed before the first layout. */
            s->pending.position.offset = -1;
        }
    }
    s->current = s->destination;
    s->history[s->current] = s->pending;
    s->total = s->waiting = 0;
    s->post_receipt = false;
}

static int resolve(const sb_site *s, const char *base, const char *href, char *path, size_t size) {
    return s->port ? sb_https_resolve(s->port, base, href, path, size)
                   : sb_resolve_path(base, href, path, size);
}

static int enqueue(sb_site *s, size_t node, sb_resource_kind kind, const char *href) {
    if (s->total >= RESOURCES + 1) return sb_fail(s->view, "Site resource limit exceeded");
    resource *r = &s->items[s->total];
    *r = (resource){.node = node};
    if (kind == SB_HTML) {
        memcpy(r->request.path, s->pending.path, sizeof(s->pending.path));
    } else if (!*href || resolve(s, s->pending.path, href, r->request.path,
                                 sizeof(r->request.path))) return -1;
    r->request.kind = kind;
    r->request.limit = kind == SB_BITMAP ? 4 * 1024 * 1024 : s->view->limits.input_bytes;
    r->request.generation = s->generation;
    r->request.id = ++s->total;
    ++s->waiting;
    return 0;
}

static int start(sb_site *s, int dest, int scroll, bool push, bool same_document) {
    s->destination = dest;
    s->old_position = s->current >= 0 ? sb_view_capture_scroll(s->view, scroll)
                                      : (sb_scroll_position){0};
    if (!push && dest == s->current && s->current >= 0)
        s->pending.position = s->old_position;
    s->push = push;
    s->view->error = NULL;
    if (same_document) {
        if (push && sb_view_fragment_y(s->view, s->pending.fragment) < 0)
            return error(s, "Section not found");
        commit_history(s);
        return 0;
    }
    if (enqueue(s, 0, SB_HTML, NULL)) return error(s, "Cannot queue page");
    return 1;
}

int sb_site_open(sb_site *s, const char *href, int scroll) {
    if (!s || !href || scroll < 0) return -1;
    sb_site_cancel(s);
    s->pending = (entry){0};
    const char *fragment = strchr(href, '#');
    if (resolve(s, sb_site_path(s), href, s->pending.path, sizeof(s->pending.path)) ||
        (fragment && strlen(fragment) >= sizeof(s->pending.fragment)))
        return error(s, "Link outside this site or invalid path");
    if (fragment) strcpy(s->pending.fragment, fragment);
    return start(s, -1, scroll, true, fragment && s->current >= 0 &&
                 !strcmp(s->pending.path, sb_site_path(s)));
}

int sb_site_submit(sb_site *s, size_t submitter, int scroll) {
    sb_form_data data, written;
    sb_arena snapshot;
    char path[sizeof(s->pending.path)], *body;
    if (!s) return -1;
    if (s->total || s->view->dispatching) return -1;
    if (!s->port || s->current < 0 || scroll < 0 ||
        s->view->parses != s->committed_parses || !sb_view_button_label(s->view, submitter) ||
        sb_view_focus_y(s->view, submitter) < 0 || sb_form_invalid(s->view, submitter) ||
        sb_view_encode_form(s->view, submitter, &data, NULL, 0) || !data.post ||
        !data.action || !*data.action || strchr(data.action, '?') || strchr(data.action, '#') ||
        resolve(s, sb_site_path(s), data.action, path, sizeof(path))) {
        s->message = "Cannot submit this form";
        return -1;
    }
    if (data.length > SB_POST_LIMIT) { s->message = "POST body limit exceeded"; return -1; }
    snapshot = (sb_arena){.view = s->view};
    body = sb_alloc(&snapshot, data.length + 1);
    if (!body) { s->message = "Cannot allocate POST body"; return -1; }
    if (sb_view_encode_form(s->view, submitter, &written, body, data.length + 1) ||
        written.length != data.length) {
        sb_release(&snapshot);
        s->message = "Cannot encode form";
        return -1;
    }
    sb_site_cancel(s);
    s->post_arena = snapshot;
    s->post_body = body;
    s->post_length = data.length;
    s->pending = (entry){0};
    memcpy(s->pending.path, path, strlen(path) + 1);
    return start(s, -1, scroll, true, false);
}

int sb_site_history(sb_site *s, int dir, int scroll) {
    if (!sb_site_can_move(s, dir) || scroll < 0) return -1;
    sb_site_cancel(s);
    int dest = s->current + dir;
    s->pending = s->history[dest];
    return start(s, dest, scroll, false, !strcmp(s->pending.path, sb_site_path(s)));
}

int sb_site_reload(sb_site *s, int scroll) {
    if (!s || s->current < 0 || scroll < 0) return -1;
    sb_site_cancel(s);
    s->pending = s->history[s->current];
    return start(s, s->current, scroll, false, false);
}

int sb_site_next(sb_site *s, sb_request *out) {
    if (!s || !out) return 0;
    /* A redirect can requeue an earlier resource while later ones are in flight. */
    for (unsigned i = 0; i < s->total; ++i) {
        resource *r = &s->items[i];
        if (r->issued) continue;
        r->issued = true;
        if (r->request.limit > TOTAL_BYTES - s->bytes)
            r->request.limit = TOTAL_BYTES - s->bytes;
        *out = r->request;
        return 1;
    }
    return 0;
}

static bool current(const sb_site *s, const sb_request *request) {
    if (!request || request->generation != s->generation ||
        !request->id || request->id > s->total) return false;
    const resource *r = &s->items[request->id - 1];
    return r->issued && !r->complete && request->hop == r->request.hop;
}

int sb_site_request_url(const sb_site *s, const sb_request *request, char *out, size_t capacity) {
    if (!s || !s->port || !current(s, request)) return -1;
    return sb_https_format(s->port, s->items[request->id - 1].request.path, out, capacity);
}

int sb_site_request_post(const sb_site *s, const sb_request *request, const char **body,
                         size_t *length) {
    if (body) *body = NULL;
    if (length) *length = 0;
    if (!s || !s->port || !body || !length || !current(s, request)) return -1;
    if (s->post_body && request->id == 1 && request->hop == 0) {
        *body = s->post_body;
        *length = s->post_length;
        return 1;
    }
    return 0;
}

int sb_site_current_url(const sb_site *s, char *out, size_t capacity) {
    if (!s || !s->port || s->current < 0) return -1;
    return sb_https_format(s->port, sb_site_path(s), out, capacity);
}

static bool stylesheet(const char *rel) {
    if (!rel) return false;
    const char *ws = " \r\n\t\f";
    while (*rel) {
        rel += strspn(rel, ws);
        size_t n = strcspn(rel, ws);
        if (n == 10) {
            size_t i = 0;
            while (i < n && (rel[i] | 32) == "stylesheet"[i]) ++i;
            if (i == n) return true;
        }
        rel += n;
    }
    return false;
}

static int discover(sb_site *s, const void *data, size_t length) {
    if (sb_parse(&s->candidate, data, length)) return -1;
    for (size_t i = 0; i < s->candidate.count; ++i) {
        sb_node *n = &s->candidate.nodes[i];
        if (!n->tag) continue;
        if (!strcmp(n->tag, "link") && n->href && stylesheet(n->rel)) {
            if (enqueue(s, i, SB_STYLESHEET, n->href)) s->message = "Stylesheet unavailable";
        } else if (!strcmp(n->tag, "img") && n->src) {
            if (enqueue(s, i, SB_BITMAP, n->src)) s->message = "Image unavailable";
        }
        if (s->view->error) return -1;
    }
    return 0;
}

static int finish(sb_site *s, resource *r, const void *data, size_t length, const char *failure) {
    r->complete = true;
    --s->waiting;
    s->view->error = NULL;
    if (r->request.kind == SB_HTML) {
        if (!data) return error(s, failure);
        if (discover(s, data, length)) return error(s, sb_view_error(s->view));
    } else {
        sb_node *node = &s->candidate.nodes[r->node];
        if (r->request.kind == SB_STYLESHEET) {
            if (data && !memchr(data, 0, length))
                node->sheet = sb_copy(&s->candidate.arena, data, length);
            else s->message = "Stylesheet unavailable";
        } else if (!data || sb_decode_bmp(&s->candidate, node, data, length)) {
            s->message = "Image unavailable";
        }
        if (s->view->error) return error(s, sb_view_error(s->view));
    }
    if (s->waiting) return 1;
    int width = s->view->layout.width;
    if (sb_commit_document(s->view, &s->candidate, width)) return error(s, sb_view_error(s->view));
    s->committed_parses = s->view->parses;
    commit_history(s);
    return 0;
}

/* The controlled server sends UTF-8 or omits the charset. Keep other media
 * types, parameters and ambiguous combined header values out of the parsers. */
static const char *consume(const char *text, const char *lower) {
    if (!text) return NULL;
    text += strspn(text, " \t");
    while (*lower) {
        char c = *text++;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != *lower++) return NULL;
    }
    return text + strspn(text, " \t");
}

static bool supported_type(sb_resource_kind kind, const char *type) {
    const char *rest = consume(type, kind == SB_HTML ? "text/html" :
                                    kind == SB_STYLESHEET ? "text/css" : "image/bmp");
    if (!rest || !*rest) return rest != NULL;
    if (kind == SB_BITMAP || *rest != ';') return false;
    rest = consume(consume(rest + 1, "charset"), "=");
    if (!rest) return false;
    rest = consume(rest, *rest == '"' ? "\"utf-8\"" : "utf-8");
    return rest && !*rest;
}

static int redirect(sb_site *s, resource *r, const char *location) {
    char next[sizeof(r->request.path)];
    const char *fragment = location ? strchr(location, '#') : NULL;
    if (r->request.hop >= REDIRECTS)
        return finish(s, r, NULL, 0, "Too many redirects");
    if (!location || !*location || resolve(s, r->request.path, location, next, sizeof(next)) ||
        (fragment && strlen(fragment) >= sizeof(s->pending.fragment)))
        return finish(s, r, NULL, 0, "Redirect outside this site or invalid path");
    if (s->post_receipt && r->request.kind == SB_HTML && !strcmp(next, sb_site_path(s)))
        return finish(s, r, NULL, 0, "POST receipt cannot replace the current page");
    if (r->request.kind == SB_HTML) {
        strcpy(s->pending.path, next);
        /* A missing fragment inherits the previous target across a redirect. */
        if (fragment) strcpy(s->pending.fragment, fragment);
    }
    strcpy(r->request.path, next);
    ++r->request.hop;
    r->issued = false;
    return 1;
}

static int respond(sb_site *s, const sb_request *request, int status, const char *type,
                   const char *location, const void *data, size_t length) {
    if (!current(s, request)) return 2;
    resource *r = &s->items[request->id - 1];
    if (status == SB_HTTPS_TOO_LARGE || length > r->request.limit || length > TOTAL_BYTES - s->bytes) {
        r->complete = true;
        return error(s, "Site byte limit exceeded");
    }
    s->bytes += length;
    if (s->post_body && request->id == 1 && request->hop == 0) {
        release_post(s);
        if (status == 303) {
            s->post_receipt = true;
            return redirect(s, r, location);
        }
        if (status >= 0) return finish(s, r, NULL, 0, "POST requires a 303 redirect");
    }
    if (!s->port) return finish(s, r, data, length, "Cannot open page");
    switch (status) {
        case 301: case 302: case 303: case 307: case 308:
            return redirect(s, r, location);
        case 200:
            if (!supported_type(r->request.kind, type))
                return finish(s, r, NULL, 0, "Unsupported content type");
            return finish(s, r, data, length, "Missing response body");
        case SB_HTTPS_TLS: return finish(s, r, NULL, 0, "TLS verification failed");
        case SB_HTTPS_TIMEOUT: return finish(s, r, NULL, 0, "Request timed out");
        case SB_HTTPS_FAILED: return finish(s, r, NULL, 0, "HTTPS request failed");
        case 404: return finish(s, r, NULL, 0, "404 Page not found");
        case 503: return finish(s, r, NULL, 0, "503 Service unavailable");
        default: return finish(s, r, NULL, 0, "HTTP status rejected");
    }
}

int sb_site_complete(sb_site *s, const sb_request *request, const void *data, size_t length) {
    if (!s || !request || s->port) return -1;
    return respond(s, request, 0, NULL, NULL, data, length);
}

int sb_site_respond(sb_site *s, const sb_request *request, int status,
                    const char *type, const char *location, const void *data, size_t length) {
    if (!s || !request || !s->port) return -1;
    return respond(s, request, status, type, location, data, length);
}
