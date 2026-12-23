#include "core/internal.h"
#include "srvrui/atlas.h"
#include "srvrui/coretext.h"
#include "viewer.h"

/* The toolkit owns a sanitized, bounded label snapshot. Measure the same
 * text with CoreText when it is outside the atlas. */
static sb_metrics native_measure(void *context, int size, const char *text) {
    (void)context;
    return sb_ct_measure(size, text);
}
int viewer_draw_native_picker(viewer *app) {
    struct desk_popup *popup = &app->picker;
    struct desk_popup shown = *popup;
    bool native[DESK_POPUP_ITEMS] = {0};
    int size = popup->font == &desk_font_20 ? 20 : 16;
    for (unsigned i = 0; i < popup->count; ++i) {
        struct desk_rect row = desk_popup_row(popup, i);
        if (!row.w || !row.h || (popup->items[i].flags & DESK_MENU_SEPARATOR))
            continue;
        if (!sb_atlas_covers(size, popup->items[i].label)) {
            native[i] = true;
            shown.items[i].label[0] = 0;
        }
    }
    struct desk_canvas *canvas = &app->host.canvas;
    const struct desk_theme *theme = &desk_theme_silver;
    desk_popup_draw(canvas, &shown, theme);
    struct desk_rect saved = canvas->clip;
    int top = popup->frame.y + 4 - popup->scroll.offset;
    for (unsigned i = 0; i < popup->count; ++i) {
        int row_height =
            (popup->items[i].flags & DESK_MENU_SEPARATOR) ? 9 : popup->font->line_height + 10;
        if (native[i]) {
            struct desk_rect row = desk_popup_row(popup, i);
            int width = row.w > 48 ? row.w - 48 : 0;
            struct desk_rect text_area = {row.x + 24, top + 5, width, popup->font->line_height};
            char text[516];
            size_t option = popup->items[i].id ? popup->items[i].id - 1 : SIZE_MAX;
            const char *source = sb_view_option_label(app->view, app->picker_target, option);
            if (!source || !*source)
                source = popup->items[i].label;
            if (sb_ellipsize(source, text, sizeof(text), size, width, native_measure, NULL,
                             sb_ct_boundaries)) {
                canvas->clip = saved;
                return -1;
            }
            desk_clip(canvas, desk_intersect(saved, desk_intersect(row, text_area)));
            uint32_t color =
                (popup->items[i].flags & DESK_MENU_DISABLED) ? theme->muted : theme->text;
            if (sb_ct_draw(canvas, size, text_area.x, text_area.y, text, color)) {
                canvas->clip = saved;
                return -1;
            }
        }
        top += row_height;
    }
    canvas->clip = saved;
    return 0;
}
