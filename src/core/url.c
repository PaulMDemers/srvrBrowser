#include "core/url.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int hex(unsigned char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}
static int valid_utf8(const unsigned char *s, size_t n) {
    size_t i = 0;
    while (i < n) {
        unsigned char c = s[i++];
        unsigned count;
        uint32_t cp;
        if (c < 0x80) {
            if (!c)
                return 0;
            continue;
        }
        if (c >= 0xc2 && c <= 0xdf) {
            count = 1;
            cp = c & 31;
        } else if (c >= 0xe0 && c <= 0xef) {
            count = 2;
            cp = c & 15;
        } else if (c >= 0xf0 && c <= 0xf4) {
            count = 3;
            cp = c & 7;
        } else
            return 0;
        if (count > n - i)
            return 0;
        for (unsigned j = 0; j < count; j++) {
            c = s[i++];
            if ((c & 0xc0) != 0x80)
                return 0;
            cp = (cp << 6) | (c & 63);
        }
        if ((count == 2 && cp < 0x800) || (count == 3 && cp < 0x10000) || cp > 0x10ffff ||
            (cp >= 0xd800 && cp <= 0xdfff))
            return 0;
    }
    return 1;
}
int sb_normalized_base(const char *s, size_t n) {
    if (!s)
        return 0;
    size_t start = 0;
    if (!valid_utf8((const unsigned char *)s, n) || (n && (s[0] == '/' || s[n - 1] == '/')))
        return 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && s[i] == '\\')
            return 0;
        if (i == n || s[i] == '/') {
            size_t len = i - start;
            if ((!len && n) || (len == 1 && s[start] == '.') ||
                (len == 2 && s[start] == '.' && s[start + 1] == '.'))
                return 0;
            start = i + 1;
        }
    }
    return 1;
}
int sb_resolve_path(const char *base, const char *href, char *out, size_t capacity) {
    size_t base_len, path_len, used = 0, i;
    char *tmp, *segment;
    if (!base || !href || !out || !capacity)
        return -1;
    base_len = strlen(base);
    if (!sb_normalized_base(base, base_len))
        return -1;
    path_len = strcspn(href, "?#");
    if (path_len && href[0] == '/' && path_len > 1 && href[1] == '/')
        return -1;
    /* A colon before a slash denotes an unsupported scheme (including file:). */
    for (i = 0; i < path_len && href[i] != '/'; i++)
        if (href[i] == ':')
            return -1;
    if (base_len > SIZE_MAX - path_len - 2)
        return -1;
    tmp = malloc(base_len + path_len + 2);
    segment = malloc(path_len + 1);
    if (!tmp || !segment) {
        free(tmp);
        free(segment);
        return -1;
    }
    if (!path_len) {
        memcpy(tmp, base, base_len);
        used = base_len;
    } else if (href[0] != '/') {
        const char *slash = strrchr(base, '/');
        if (slash) {
            used = (size_t)(slash - base);
            memcpy(tmp, base, used);
        }
    }
    i = href[0] == '/' ? 1 : 0;
    while (i < path_len) {
        size_t len = 0;
        while (i < path_len && href[i] != '/') {
            unsigned char c = (unsigned char)href[i++];
            if (c == '%') {
                int a, b;
                if (i + 1 >= path_len || (a = hex((unsigned char)href[i])) < 0 ||
                    (b = hex((unsigned char)href[i + 1])) < 0)
                    goto fail;
                c = (unsigned char)((a << 4) | b);
                i += 2;
                if (c == '/' || c == '\\')
                    goto fail;
            }
            if (!c || c == '\\')
                goto fail;
            segment[len++] = (char)c;
        }
        if (!valid_utf8((const unsigned char *)segment, len))
            goto fail;
        if (len == 1 && segment[0] == '.') { /* no-op */
        } else if (len == 2 && segment[0] == '.' && segment[1] == '.') {
            if (!used)
                goto fail;
            while (used && tmp[used - 1] != '/')
                used--;
            if (used)
                used--;
        } else if (len) {
            if (used)
                tmp[used++] = '/';
            memcpy(tmp + used, segment, len);
            used += len;
        }
        if (i < path_len)
            i++;
    }
    if (used >= capacity)
        goto fail;
    memcpy(out, tmp, used);
    out[used] = 0;
    free(segment);
    free(tmp);
    return 0;
fail:
    free(segment);
    free(tmp);
    return -1;
}
