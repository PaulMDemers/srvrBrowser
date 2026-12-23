#include "srvrui/atlas.h"
#include "srvrui/coretext.h"
#include "viewer.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The search model and event router remain SrvrUI's. Only the glyphs and
 * pointer-to-caret conversion for runs outside its atlas are replaced. */
static int native_query(const viewer *app) {
    const char *preedit = app->find.query.focused ? app->host.preedit : NULL;
    return !sb_atlas_covers(16, app->find.text.data) || (preedit && !sb_atlas_covers(16, preedit));
}
static size_t character_offset(const char *text, int count) {
    const char *p = text;
    while (*p && count-- > 0)
        (void)desk_utf8_next(&p);
    return (size_t)(p - text);
}
int viewer_draw_native_query(viewer *app) {
    if (!native_query(app)) {
        app->query_scroll = 0;
        return 0;
    }
    struct desk_edit *edit = &app->find.query;
    struct desk_text_buffer *model = edit->text;
    struct desk_rect area = desk_edit_viewport(edit);
    if (!area.w || !area.h)
        return 1;
    const char *preedit = edit->focused ? app->host.preedit : NULL;
    size_t pn = preedit ? strlen(preedit) : 0;
    if (pn > 65536 || model->length > 65536 - pn || model->caret > model->length ||
        model->anchor > model->length)
        return -1;
    size_t total = model->length + pn;
    char *shown = malloc(total + 1);
    if (!shown)
        return -1;
    memcpy(shown, model->data, model->caret);
    if (pn)
        memcpy(shown + model->caret, preedit, pn);
    memcpy(shown + model->caret + pn, model->data + model->caret, model->length - model->caret);
    shown[total] = 0;
    sb_metrics m = sb_ct_measure(16, shown);
    size_t shown_caret = model->caret;
    if (pn)
        shown_caret += character_offset(preedit, app->host.preedit_start);
    int caret = sb_ct_advance(16, shown, shown_caret);
    size_t lo = model->anchor < model->caret ? model->anchor : model->caret;
    size_t hi = model->anchor > model->caret ? model->anchor : model->caret;
    if (pn && hi > model->caret)
        hi += pn;
    int left = sb_ct_advance(16, shown, lo), right = sb_ct_advance(16, shown, hi);
    int pre_start = pn ? sb_ct_advance(16, shown, model->caret) : 0;
    int pre_end = pn ? sb_ct_advance(16, shown, model->caret + pn) : 0;
    size_t marked_first = pn ? character_offset(preedit, app->host.preedit_start) : 0;
    size_t marked_last = marked_first;
    if (pn && app->host.preedit_length > 0)
        marked_last += character_offset(preedit + marked_first, app->host.preedit_length);
    int mark_start = pn ? sb_ct_advance(16, shown, model->caret + marked_first) : 0;
    int mark_end = pn ? sb_ct_advance(16, shown, model->caret + marked_last) : 0;
    if (m.width < 0 || caret < 0 || left < 0 || right < 0 || pre_start < 0 || pre_end < 0 ||
        mark_start < 0 || mark_end < 0) {
        free(shown);
        return -1;
    }
    if (app->query_scroll < 0)
        app->query_scroll = 0;
    if (caret < app->query_scroll)
        app->query_scroll = caret;
    if (caret >= app->query_scroll + area.w)
        app->query_scroll = caret - area.w + 1;
    int max_scroll = m.width >= area.w ? m.width - area.w + 1 : 0;
    if (app->query_scroll > max_scroll)
        app->query_scroll = max_scroll;
    struct desk_canvas *canvas = &app->host.canvas;
    const struct desk_theme *theme = &desk_theme_silver;
    struct desk_rect saved = canvas->clip;
    desk_clip(canvas, desk_intersect(saved, area));
    desk_fill(canvas, area, desk_theme_field(theme));
    int x = area.x - app->query_scroll;
    if (lo != hi) {
        if (left > right) {
            int tmp = left;
            left = right;
            right = tmp;
        }
        desk_fill(canvas, (struct desk_rect){x + left, area.y, right - left, m.ascent + m.descent},
                  theme->selected);
    }
    if (mark_start > mark_end) {
        int tmp = mark_start;
        mark_start = mark_end;
        mark_end = tmp;
    }
    if (pn && marked_first != marked_last)
        desk_fill(canvas, (struct desk_rect){x + mark_start, area.y, mark_end - mark_start, area.h},
                  theme->selected);
    /* SrvrUI's silver theme pairs its pale selection with dark text. */
    int status =
        sb_ct_draw(canvas, 16, x, area.y, shown, edit->enabled ? theme->text : theme->muted);
    if (pn) {
        if (pre_start > pre_end) {
            int tmp = pre_start;
            pre_start = pre_end;
            pre_end = tmp;
        }
        int underline_y = area.y + area.h - 1;
        desk_fill(canvas, (struct desk_rect){x + pre_start, underline_y, pre_end - pre_start, 1},
                  theme->accent);
        if (marked_first != marked_last && area.h > 1)
            desk_fill(canvas,
                      (struct desk_rect){x + mark_start, underline_y - 1, mark_end - mark_start, 1},
                      theme->accent);
    }
    if (edit->focused && edit->enabled)
        desk_fill(canvas, (struct desk_rect){x + caret, area.y, 1, area.h}, theme->accent);
    canvas->clip = saved;
    free(shown);
    return status ? -1 : 1;
}
void viewer_hit_native_query(viewer *app, const SDL_Event *event) {
    struct desk_edit *edit = &app->find.query;
    if (!native_query(app) || !edit->enabled || !edit->focused)
        return;
    float fx;
    bool pressed = false;
    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.button == SDL_BUTTON_LEFT &&
        event->button.windowID == SDL_GetWindowID(app->window)) {
        if (!edit->dragging)
            return;
        fx = event->button.x;
        pressed = true;
    } else if (event->type == SDL_EVENT_MOUSE_MOTION && app->host.down && edit->dragging &&
               event->motion.windowID == SDL_GetWindowID(app->window)) {
        fx = event->motion.x;
    } else
        return;
    double scale = app->host.coordinate_scale;
    if (!(scale > 0))
        return;
    double pos = floor((double)fx / scale);
    if (!isfinite(pos) || pos < INT_MIN || pos > INT_MAX)
        return;
    struct desk_rect area = desk_edit_viewport(edit);
    int64_t local = (int64_t)pos - area.x + app->query_scroll;
    if (local < INT_MIN)
        local = INT_MIN;
    if (local > INT_MAX)
        local = INT_MAX;
    size_t caret = sb_ct_caret(16, edit->text->data, (int)local);
    if (caret == SIZE_MAX || caret > edit->text->length)
        return;
    desk_text_buffer_select(edit->text, pressed ? caret : edit->text->anchor, caret);
    edit->preferred_x = -1;
    app->dirty = true;
}
