#include "core/https_url.h"
#include "core/url.h"
#include <stdio.h>
#include <string.h>

/* This deliberately supports only one canonical loopback origin and file
 * targets. It is not a general URL parser. */
enum { PATH_LIMIT = 4096, ORIGIN_LIMIT = 32 };

static int bounded(const char *text, size_t *length) {
    if (!text)
        return 0;
    size_t n = 0;
    while (n <= PATH_LIMIT && text[n])
        ++n;
    if (n > PATH_LIMIT)
        return 0;
    *length = n;
    return 1;
}
static int no_controls(const char *text, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x20 || c == 0x7f || c == '\\')
            return 0;
        if (c == 0xc2 && i + 1 < length && (unsigned char)text[i + 1] >= 0x80 &&
            (unsigned char)text[i + 1] <= 0x9f)
            return 0;
    }
    return 1;
}
static int valid_path(const char *path, char *copy) {
    size_t n;
    if (!bounded(path, &n) || !n || !no_controls(path, n) || !sb_normalized_base(path, n))
        return 0;
    memcpy(copy, path, n + 1);
    return 1;
}
/* A final dot segment denotes a directory even when encoded. */
static int dot_segment(const char *path, size_t length) {
    size_t start = length, count = 0;
    while (start && path[start - 1] != '/')
        --start;
    for (size_t i = start; i < length; ++i) {
        if (path[i] == '.') {
            ++count;
        } else if (path[i] == '%' && i + 2 < length && path[i + 1] == '2' &&
                   (path[i + 2] == 'e' || path[i + 2] == 'E')) {
            i += 2;
            ++count;
        } else {
            return 0;
        }
    }
    return count == 1 || count == 2;
}
static int origin(unsigned port, char *buffer) {
    if (!port || port > 65535)
        return -1;
    int n = snprintf(buffer, ORIGIN_LIMIT, "https://127.0.0.1:%u", port);
    return n > 0 && n < ORIGIN_LIMIT ? n : -1;
}
int sb_https_resolve(unsigned port, const char *base, const char *href, char *out,
                     size_t capacity) {
    char host[ORIGIN_LIMIT], tmp[PATH_LIMIT + 1];
    size_t base_length, href_length;
    int prefix = origin(port, host);
    if (prefix < 0 || !out || !capacity || !bounded(base, &base_length) ||
        !bounded(href, &href_length) || !href_length || !no_controls(href, href_length))
        return -1;
    if (!no_controls(base, base_length))
        return -1;
    const char *path = href;
    if (!strncmp(href, "https://", 8)) {
        if (strncmp(href, host, (size_t)prefix) || href[prefix] != '/')
            return -1;
        path = href + prefix;
    }
    const char *fragment = strchr(path, '#');
    size_t path_length = fragment ? (size_t)(fragment - path) : strlen(path);
    if (memchr(path, '?', path_length))
        return -1;
    if (!path_length) {
        if (!fragment || !base_length)
            return -1;
    } else {
        if (path[path_length - 1] == '/' || dot_segment(path, path_length))
            return -1;
        for (size_t i = 1; i < path_length; ++i)
            if (path[i - 1] == '/' && path[i] == '/')
                return -1;
    }
    if (sb_resolve_path(base, path, tmp, sizeof(tmp)))
        return -1;
    size_t length = strlen(tmp);
    if (!length || !no_controls(tmp, length) || length >= capacity)
        return -1;
    memmove(out, tmp, length + 1);
    return 0;
}
static int unreserved(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
           c == '.' || c == '_' || c == '~' || c == '/';
}
int sb_https_format(unsigned port, const char *path, char *out, size_t capacity) {
    static const char digits[] = "0123456789ABCDEF";
    char host[ORIGIN_LIMIT], tmp[PATH_LIMIT + 1];
    int prefix = origin(port, host);
    if (prefix < 0 || !out || !valid_path(path, tmp))
        return -1;
    size_t needed = (size_t)prefix + 1;
    for (const unsigned char *p = (const unsigned char *)tmp; *p; ++p)
        needed += unreserved(*p) ? 1 : 3;
    if (needed >= capacity)
        return -1;
    memcpy(out, host, (size_t)prefix);
    size_t i = (size_t)prefix;
    out[i++] = '/';
    for (const unsigned char *p = (const unsigned char *)tmp; *p; ++p) {
        if (unreserved(*p))
            out[i++] = (char)*p;
        else {
            out[i++] = '%';
            out[i++] = digits[*p >> 4];
            out[i++] = digits[*p & 15];
        }
    }
    out[i] = 0;
    return 0;
}
