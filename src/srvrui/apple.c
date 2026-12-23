#include <srvr_browser/coretext.h>
#include "srvrui/coretext.h"
#include "srvrui/atlas.h"
#include "srvrui/provider.h"

static int advance(int size, const char *text, size_t offset) {
    return sb_atlas_covers(size, text) ? -1 : sb_ct_advance(size, text, offset);
}

static size_t caret(int size, const char *text, int x) {
    return sb_atlas_covers(size, text) ? SIZE_MAX : sb_ct_caret(size, text, x);
}

sb_view *sb_srvrui_create_coretext(const sb_limits *limits) {
    static sb_fallback provider = {
        sb_ct_measure, sb_ct_draw, advance, caret, sb_ct_boundaries
    };
    return sb_srvrui_with_fallback(limits, &provider);
}
