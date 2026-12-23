#include <errno.h>
#include <srvr_browser/accessibility.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Keep untrusted document text from writing terminal control sequences. */
static void quoted(FILE *out, const char *text) {
    const unsigned char *p = (const unsigned char *)text;
    fputc('"', out);
    while (*p) {
        unsigned char c = *p++;
        if (c < 0x20 || c == 0x7f) {
            fprintf(out, "\\x%02X", (unsigned)c);
        } else if (c == 0xc2 && *p >= 0x80 && *p <= 0x9f) {
            fprintf(out, "\\u00%02X", (unsigned)*p++);
        } else if (c == '"' || c == '\\') {
            fputc('\\', out);
            fputc(c, out);
        } else if (c >= 0x80) {
            unsigned following = c >= 0xc2 && c <= 0xdf   ? 1
                                 : c >= 0xe0 && c <= 0xef ? 2
                                 : c >= 0xf0 && c <= 0xf4 ? 3
                                                          : 0;
            unsigned i = 0;
            while (i < following && p[i] && (p[i] & 0xc0) == 0x80)
                ++i;
            if (!following || i != following || (c == 0xe0 && p[0] < 0xa0) ||
                (c == 0xed && p[0] >= 0xa0) || (c == 0xf0 && p[0] < 0x90) ||
                (c == 0xf4 && p[0] >= 0x90)) {
                fprintf(out, "\\x%02X", (unsigned)c);
            } else {
                fputc(c, out);
                for (i = 0; i < following; ++i)
                    fputc(*p++, out);
            }
        } else {
            fputc(c, out);
        }
    }
    fputc('"', out);
}
static const char *role_name(sb_ax_role role) {
    switch (role) {
    case SB_AX_DOCUMENT:
        return "document";
    case SB_AX_HEADING:
        return "heading";
    case SB_AX_TEXT:
        return "text";
    case SB_AX_LINK:
        return "link";
    case SB_AX_IMAGE:
        return "image";
    case SB_AX_CHECKBOX:
        return "checkbox";
    case SB_AX_FIELD:
        return "field";
    case SB_AX_SELECT:
        return "select";
    case SB_AX_BUTTON:
        return "button";
    case SB_AX_NONE:
        return "none";
    }
    return "unknown";
}
static void actions(unsigned flags) {
    static const struct {
        unsigned flag;
        const char *name;
    } names[] = {{SB_AX_FOCUS, "focus"},
                 {SB_AX_PRESS, "press"},
                 {SB_AX_EDIT, "edit"},
                 {SB_AX_CHOOSE, "choose"}};
    int emitted = 0;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (!(flags & names[i].flag))
            continue;
        printf("%s%s", emitted ? "," : "", names[i].name);
        emitted = 1;
    }
    if (!emitted)
        fputc('-', stdout);
}
static int load_file(sb_view *view, const char *path) {
    size_t limit = sb_default_limits().input_bytes, length;
    unsigned char *data;
    FILE *file;
    int result = 0;
    if (limit == SIZE_MAX) {
        fputs("Input limit cannot be represented.\n", stderr);
        return 4;
    }
    file = fopen(path, "rb");
    if (!file) {
        int saved_errno = errno;
        fputs("Cannot open ", stderr);
        quoted(stderr, path);
        fprintf(stderr, ": %s\n", strerror(saved_errno));
        return 3;
    }
    data = malloc(limit + 1);
    if (!data) {
        fputs("Cannot allocate input buffer.\n", stderr);
        fclose(file);
        return 4;
    }
    length = fread(data, 1, limit + 1, file);
    if (ferror(file)) {
        fputs("Cannot read ", stderr);
        quoted(stderr, path);
        fputs(".\n", stderr);
        result = 3;
    } else if (length > limit) {
        fprintf(stderr, "Input exceeds the %zu-byte limit.\n", limit);
        result = 3;
    } else if (sb_view_load_html(view, data, length)) {
        fputs("Cannot load document: ", stderr);
        quoted(stderr, sb_view_error(view));
        fputc('\n', stderr);
        result = 5;
    }
    free(data);
    fclose(file);
    return result;
}
int main(int argc, char **argv) {
    int width = 800, result;
    sb_view *view;
    if (argc < 2 || argc > 3) {
        fputs("Usage: inspect_page FILE [WIDTH]\n", stderr);
        return 2;
    }
    if (argc == 3) {
        char *end;
        long value;
        errno = 0;
        value = strtol(argv[2], &end, 10);
        if (errno || end == argv[2] || *end || value < 1 || value > 8192) {
            fputs("Width must be an integer from 1 to 8192.\n", stderr);
            return 2;
        }
        width = (int)value;
    }
    view = sb_srvrui_create(NULL);
    if (!view) {
        fputs("Cannot create browser view.\n", stderr);
        return 4;
    }
    result = load_file(view, argv[1]);
    if (result) {
        sb_view_destroy(view);
        return result;
    }
    if (sb_view_layout(view, width) || sb_view_ax_prepare(view)) {
        fputs("Cannot inspect document: ", stderr);
        quoted(stderr, sb_view_error(view));
        fputc('\n', stderr);
        sb_view_destroy(view);
        return 5;
    }
    size_t count = sb_view_ax_count(view);
    for (size_t i = 0; i < count; ++i) {
        sb_ax_node node;
        if (sb_view_ax_at(view, i, &node)) {
            fputs("Cannot read accessibility entry.\n", stderr);
            sb_view_destroy(view);
            return 5;
        }
        printf("%s ", role_name(node.role));
        quoted(stdout, node.name && *node.name ? node.name : "(unnamed)");
        printf(" x=%d y=%d width=%d height=%d enabled=%s focused=%s checked=", node.x, node.y,
               node.w, node.h, node.enabled ? "yes" : "no", node.focused ? "yes" : "no");
        if (node.role == SB_AX_CHECKBOX)
            fputs(node.checked ? "yes" : "no", stdout);
        else
            fputc('-', stdout);
        if (node.role == SB_AX_HEADING)
            printf(" level=%d", node.level);
        fputs(" actions=", stdout);
        actions(node.actions);
        fputc('\n', stdout);
    }
    sb_view_destroy(view);
    return 0;
}
