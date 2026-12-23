#ifndef SB_RENDERER_INPUT_H
#define SB_RENDERER_INPUT_H
#include <stddef.h>

/* Results are malloc-owned by the caller. */
char *render_helper_path(void);
/* Anchor the spelling of the selected path without pinning a particular
 * file identity. An editor may replace the file between reloads. */
char *render_document_path(const char *path);
unsigned char *render_load_file(const char *path, size_t *length);
#endif
