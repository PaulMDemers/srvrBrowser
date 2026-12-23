#include <srvr_browser/curl.h>

#include <curl/curl.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SB_HEADER_LIMIT 32768u
#define SB_TYPE_CAP 1024u
#define SB_LOCATION_CAP 3200u

struct sb_curl {
    sb_site *site;
    CURLM *multi;
    CURL *easy;
    char *ca_file;
    unsigned timeout_ms;
    sb_request request;
    unsigned char *body;
    size_t length, capacity, header_bytes;
    char content_type[SB_TYPE_CAP], location[SB_LOCATION_CAP];
    int has_type, has_location, has_encoding, has_disposition;
    int headers_complete, bad_header, too_large, allocation_failed;
};

static int ascii_equal(const char *a, size_t n, const char *b) {
    size_t i;
    if (strlen(b) != n) return 0;
    for (i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)a[i];
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c != (unsigned char)b[i]) return 0;
    }
    return 1;
}
static void reset_transfer(sb_curl *a) {
    free(a->body);
    a->body = NULL; a->length = a->capacity = a->header_bytes = 0;
    a->content_type[0] = a->location[0] = 0;
    a->has_type = a->has_location = a->has_encoding = a->has_disposition = 0;
    a->headers_complete = a->bad_header = a->too_large = a->allocation_failed = 0;
    memset(&a->request, 0, sizeof a->request);
}
static void drain_messages(sb_curl *a) {
    int pending;
    while (curl_multi_info_read(a->multi, &pending)) { }
}
static void detach(sb_curl *a) {
    if (!a->easy) return;
    curl_multi_remove_handle(a->multi, a->easy);
    curl_easy_cleanup(a->easy);
    a->easy = NULL;
    drain_messages(a);
}
static void canceled(void *context, const sb_request *request) {
    sb_curl *a = context;
    if (a->easy && a->request.generation == request->generation &&
        a->request.id == request->id && a->request.hop == request->hop) {
        detach(a);
        reset_transfer(a);
    }
}
static size_t write_body(char *data, size_t size, size_t count, void *context) {
    sb_curl *a = context;
    size_t length, needed, capacity;
    unsigned char *next;
    if (size && count > SIZE_MAX / size) { a->too_large = 1; return 0; }
    length = size * count;
    if (a->length > a->request.limit || length > a->request.limit - a->length) {
        a->too_large = 1; return 0;
    }
    needed = a->length + length;
    if (needed > a->capacity) {
        capacity = a->capacity ? a->capacity : (a->request.limit < 4096 ? a->request.limit : 4096);
        while (capacity < needed) {
            if (capacity > a->request.limit / 2) { capacity = a->request.limit; break; }
            capacity *= 2;
        }
        next = realloc(a->body, capacity);
        if (!next) { a->allocation_failed = 1; return 0; }
        a->body = next; a->capacity = capacity;
    }
    if (length) memcpy(a->body + a->length, data, length);
    a->length = needed;
    return length;
}
static int valid_value(const char *value, size_t length, int no_space) {
    size_t i;
    if (!length) return 0;
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)value[i];
        if (c == 127 || (c < 32 && c != '\t') || (no_space && (c == ' ' || c == '\t'))) return 0;
    }
    return 1;
}
static int copy_header(char *dest, size_t cap, const char *value, size_t length, int no_space) {
    if (length >= cap || !valid_value(value, length, no_space)) return -1;
    memcpy(dest, value, length); dest[length] = 0;
    return 0;
}
static size_t read_header(char *data, size_t size, size_t count, void *context) {
    sb_curl *a = context;
    size_t length, end, colon, value, value_end;
    if (size && count > SIZE_MAX / size) { a->bad_header = 1; return 0; }
    length = size * count;
    if (a->header_bytes > SB_HEADER_LIMIT || length > SB_HEADER_LIMIT - a->header_bytes) {
        a->bad_header = 1; return 0;
    }
    a->header_bytes += length;
    end = length;
    while (end && (data[end - 1] == '\r' || data[end - 1] == '\n')) --end;
    if (!end) { a->headers_complete = 1; return length; }
    if (end >= 5 && !memcmp(data, "HTTP/", 5)) {
        a->has_type = a->has_location = a->has_encoding = a->has_disposition = 0;
        a->content_type[0] = a->location[0] = 0;
        a->headers_complete = 0;
        return length;
    }
    if (data[0] == ' ' || data[0] == '\t') { a->bad_header = 1; return 0; }
    for (colon = 0; colon < end && data[colon] != ':'; ++colon) { }
    if (!colon || colon == end) { a->bad_header = 1; return 0; }
    value = colon + 1;
    while (value < end && (data[value] == ' ' || data[value] == '\t')) ++value;
    value_end = end;
    while (value_end > value && (data[value_end - 1] == ' ' || data[value_end - 1] == '\t')) --value_end;
    if (ascii_equal(data, colon, "content-type")) {
        if (a->headers_complete || a->has_type++ ||
            copy_header(a->content_type, sizeof a->content_type, data + value, value_end - value, 0))
            a->bad_header = 1;
    } else if (ascii_equal(data, colon, "location")) {
        if (a->headers_complete || a->has_location++ ||
            copy_header(a->location, sizeof a->location, data + value, value_end - value, 1))
            a->bad_header = 1;
    } else if (ascii_equal(data, colon, "content-encoding")) {
        if (a->headers_complete || a->has_encoding++ ||
            !ascii_equal(data + value, value_end - value, "identity")) a->bad_header = 1;
    } else if (ascii_equal(data, colon, "content-disposition")) {
        size_t token_end = value;
        while (token_end < value_end && data[token_end] != ';' &&
               data[token_end] != ' ' && data[token_end] != '\t') ++token_end;
        if (a->headers_complete || a->has_disposition++ ||
            !valid_value(data + value, value_end - value, 0) ||
            !ascii_equal(data + value, token_end - value, "inline")) a->bad_header = 1;
    }
    return a->bad_header ? 0 : length;
}
static int transport_status(CURLcode code, const sb_curl *a) {
    if (a->too_large) return SB_HTTPS_TOO_LARGE;
    if (a->bad_header || a->allocation_failed) return SB_HTTPS_FAILED;
    if (code == CURLE_OK) return 0;
    if (code == CURLE_OPERATION_TIMEDOUT) return SB_HTTPS_TIMEOUT;
    if (code == CURLE_PEER_FAILED_VERIFICATION || code == CURLE_SSL_CACERT_BADFILE ||
        code == CURLE_SSL_CONNECT_ERROR || code == CURLE_SSL_CERTPROBLEM ||
        code == CURLE_SSL_ISSUER_ERROR || code == CURLE_SSL_CRL_BADFILE)
        return SB_HTTPS_TLS;
    return SB_HTTPS_FAILED;
}
static int respond_error(sb_curl *a, const sb_request *request, int status) {
    int result = sb_site_respond(a->site, request, status, NULL, NULL, NULL, 0);
    return result < 0 ? -1 : result == 1 ? 1 : 0;
}
static int start_transfer(sb_curl *a, const sb_request *request) {
    char url[3200];
    const char *post_body = NULL;
    size_t post_length = 0;
    int post;
    CURL *easy;
    CURLMcode multi_result;
    if (sb_site_request_url(a->site, request, url, sizeof url)) return -1;
    post = sb_site_request_post(a->site, request, &post_body, &post_length);
    if ((post != 0 && post != 1) || (post == 1 && (!post_body || post_length > SB_POST_LIMIT))) return -1;
    easy = curl_easy_init();
    if (!easy) return -1;
#define SET(option, value) do { if (curl_easy_setopt(easy, option, value) != CURLE_OK) goto fail; } while (0)
    SET(CURLOPT_URL, url);
    SET(CURLOPT_PROTOCOLS_STR, "https");
    SET(CURLOPT_PROXY, "");
    SET(CURLOPT_NOPROXY, "*");
    SET(CURLOPT_NETRC, (long)CURL_NETRC_IGNORED);
    SET(CURLOPT_HTTPAUTH, (long)CURLAUTH_NONE);
    SET(CURLOPT_SSL_VERIFYPEER, 1L);
    SET(CURLOPT_SSL_VERIFYHOST, 2L);
    if (a->ca_file) SET(CURLOPT_CAINFO, a->ca_file);
    SET(CURLOPT_FOLLOWLOCATION, 0L);
    if (post == 1) {
        /* The site retains the body through cancellation or response; the
         * easy handle is detached before either can release that storage. */
        SET(CURLOPT_POSTFIELDS, post_body);
        SET(CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)post_length);
        SET(CURLOPT_FRESH_CONNECT, 1L);
        SET(CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    }
    SET(CURLOPT_TIMEOUT_MS, (long)a->timeout_ms);
    SET(CURLOPT_CONNECTTIMEOUT_MS, (long)a->timeout_ms);
    SET(CURLOPT_NOSIGNAL, 1L);
    SET(CURLOPT_WRITEFUNCTION, write_body);
    SET(CURLOPT_WRITEDATA, a);
    SET(CURLOPT_HEADERFUNCTION, read_header);
    SET(CURLOPT_HEADERDATA, a);
#undef SET
    a->request = *request;
    multi_result = curl_multi_add_handle(a->multi, easy);
    if (multi_result != CURLM_OK) goto fail;
    a->easy = easy;
    return 0;
fail:
    curl_easy_cleanup(easy);
    return -1;
}
sb_curl *sb_curl_create(sb_site *site, const char *ca_file, unsigned timeout_ms) {
    sb_curl *a;
    size_t n;
    if (!site || !sb_site_https_port(site) || !timeout_ms ||
        (uint64_t)timeout_ms > (uint64_t)LONG_MAX || (ca_file && !*ca_file)) return NULL;
    a = calloc(1, sizeof *a);
    if (!a) return NULL;
    if (ca_file) {
        n = strlen(ca_file);
        if (n == SIZE_MAX || !(a->ca_file = malloc(n + 1))) { free(a); return NULL; }
        memcpy(a->ca_file, ca_file, n + 1);
    }
    a->multi = curl_multi_init();
    if (!a->multi) { free(a->ca_file); free(a); return NULL; }
    a->site = site; a->timeout_ms = timeout_ms;
    sb_site_set_cancel_handler(site, canceled, a);
    return a;
}
void sb_curl_destroy(sb_curl *a) {
    if (!a) return;
    sb_site_set_cancel_handler(a->site, NULL, NULL);
    detach(a);
    sb_site_cancel(a->site);
    reset_transfer(a);
    curl_multi_cleanup(a->multi);
    free(a->ca_file);
    free(a);
}
int sb_curl_pump(sb_curl *a) {
    int running = 0, messages = 0;
    CURLMcode result;
    CURLMsg *message;
    if (!a || !a->multi) return -1;
    if (!a->easy) {
        sb_request request;
        if (!sb_site_next(a->site, &request)) return 0;
        if (start_transfer(a, &request)) return respond_error(a, &request, SB_HTTPS_FAILED);
    }
    result = curl_multi_perform(a->multi, &running);
    if (result != CURLM_OK && result != CURLM_CALL_MULTI_PERFORM) {
        sb_request request = a->request;
        detach(a); reset_transfer(a);
        return respond_error(a, &request, SB_HTTPS_FAILED);
    }
    while ((message = curl_multi_info_read(a->multi, &messages)) != NULL) {
        if (message->msg == CURLMSG_DONE && message->easy_handle == a->easy) {
            static const unsigned char empty = 0;
            CURLcode code = message->data.result;
            long http_status = 0;
            sb_request request = a->request;
            int status = transport_status(code, a), site_result;
            if (!status && (!a->headers_complete ||
                            curl_easy_getinfo(a->easy, CURLINFO_RESPONSE_CODE, &http_status) != CURLE_OK ||
                            http_status < 100 || http_status > 999)) status = SB_HTTPS_FAILED;
            if (!status) status = (int)http_status;
            detach(a);
            site_result = sb_site_respond(a->site, &request, status,
                status >= 0 && a->has_type ? a->content_type : NULL,
                status >= 0 && a->has_location ? a->location : NULL,
                status >= 0 ? (a->body ? a->body : &empty) : NULL,
                status >= 0 ? a->length : 0);
            reset_transfer(a);
            return site_result < 0 ? -1 : site_result == 1 ? 1 : 0;
        }
    }
    if (!running && result == CURLM_OK) {
        sb_request request = a->request;
        detach(a); reset_transfer(a);
        return respond_error(a, &request, SB_HTTPS_FAILED);
    }
    return 1;
}
