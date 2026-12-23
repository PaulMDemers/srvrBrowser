#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#ifdef SB_TEST_LOCAL
#include "local.h"
#include "deferred.h"
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define STYLE "<style>.pending{background-color:#d9e8db;font-size:16px;}" \
              ".accepted{background-color:#246b4a;color:#ffffff;font-size:32px;}" \
              ".complete{background-color:#194e87;color:#ffffff;font-size:24px;}</style>"
static const char initial_reference[] = STYLE "<p id=report class=pending>Pending</p>"
                                    "<input type=checkbox id=moon>";
static const char pending_checked[] = STYLE "<p id=report class=pending>Pending</p>"
                                            "<input type=checkbox id=moon checked>";
static const char updated[] = STYLE "<p id=report class=accepted>Accepted</p>"
                                    "<input type=checkbox id=moon checked>";
static const char completed[] = STYLE "<p id=report class=complete>Complete</p>"
                                      "<input type=checkbox id=moon checked>";

enum { WIDTH = 220, HEIGHT = 160 };
static uint32_t pixels[WIDTH * HEIGHT], reference[WIDTH * HEIGHT];

typedef struct { sb_script_realm *realm; unsigned changes, cancelled; } host;
static unsigned observe(void *context, const sb_view *view, const sb_event *event) {
    host *h = context;
    if (event->phase != SB_AT_TARGET) return 0;
    sb_script_result result = {0};
    unsigned flags = 0;
    assert(sb_script_dom_dispatch_with_flags(h->realm, view, event, &flags, &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    if (event->type == SB_CHANGE) ++h->changes;
    if (flags & SB_PREVENT_DEFAULT) ++h->cancelled;
    return flags;
}

static sb_view *page(const char *html, int width) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, width));
    return view;
}
static void paint(sb_view *view, struct desk_rect frame, uint32_t *buffer) {
    struct desk_canvas canvas;
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) buffer[i] = 0xe8eaed;
    assert(!desk_canvas_init_scaled(&canvas, buffer, WIDTH, HEIGHT, WIDTH, 1));
    assert(!sb_srvrui_paint(view, &canvas, frame, 0));
}
static size_t find_checkbox(const sb_view *view, struct desk_rect frame) {
    for (int y = frame.y; y < frame.y + frame.h; ++y) {
        for (int x = frame.x; x < frame.x + frame.w; ++x) {
            size_t hit = sb_srvrui_target_at(view, frame, 0, x, y);
            const char *id = hit ? sb_view_element_id(view, hit) : NULL;
            if (id && !strcmp(id, "moon")) return hit;
        }
    }
    assert(!"checkbox not found");
    return 0;
}
static void assert_hit(sb_view *view, struct desk_rect frame, size_t target) {
    int x, y, w, h;
    assert(!sb_view_control_box(view, target, &x, &y, &w, &h));
    assert(w > 0 && h > 0);
    assert(sb_srvrui_target_at(view, frame, 0, frame.x + x + w / 2, frame.y + y + h / 2) == target);
}
static void write_ppm(const char *path, const uint32_t *buffer) {
    FILE *file = fopen(path, "wb");
    assert(file && fprintf(file, "P6\n%d %d\n255\n", WIDTH, HEIGHT) > 0);
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) {
        unsigned char rgb[3] = {(unsigned char)(buffer[i] >> 16),
                                (unsigned char)(buffer[i] >> 8), (unsigned char)buffer[i]};
        assert(fwrite(rgb, 1, sizeof rgb, file) == sizeof rgb);
    }
    assert(!fclose(file));
}

static void report_is(sb_script_realm *realm, const char *expected) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, "reportText", 10, &result) == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_STRING && result.string_length == strlen(expected));
    for (size_t i = 0; i < result.string_length; ++i)
        assert(result.string[i] == (unsigned char)expected[i]);
    sb_script_result_dispose(&result);
}
static void pump(sb_script_realm *realm, uint64_t now, int expected) {
    int fired = -1;
    sb_script_result result = {0};
    assert(sb_script_dom_pump(realm, now, &fired, &result) == SB_SCRIPT_OK && fired == expected);
    sb_script_result_dispose(&result);
}

static size_t read_file(const char *path, char *buffer, size_t capacity) {
    FILE *file = fopen(path, "rb");
    assert(file && capacity > 0);
    size_t length = fread(buffer, 1, capacity - 1, file);
    assert(!ferror(file) && feof(file) && !fclose(file));
    assert(!memchr(buffer, 0, length));
    buffer[length] = 0;
    return length;
}

/* Exercise script updates, hidden-attribute cascade, text and alpha paint
 * together on an independent view and realm. */
static void reveal_update_paint(void) {
    static const char css[] =
        "<style>body{background:#204060}.shown{display:block;height:32px;"
        "background:rgba(255,0,0,.5)}</style>";
    static const char html[] =
        "<style>body{background:#204060}.shown{display:block;height:32px;"
        "background:rgba(255,0,0,.5)}</style>"
        "<div hidden id=report>Hidden</div>";
    static const char expected[] =
        "<style>body{background:#204060}.shown{display:block;height:32px;"
        "background:#902030}</style>"
        "<div class=shown>Count 3</div>";
    static const char script[] =
        "let state={value:0};"
        "function reveal(){state.value++; state.value+=2;"
        "let report=document.getElementById('report');"
        "report.textContent='Count '+state.value; report.className='shown';}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view = page(html, frame.w);
    sb_view *plain = page(css, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(!strstr(sb_view_text(view), "Hidden"));
    paint(view, frame, pixels);
    paint(plain, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    sb_view_destroy(plain);

    sb_script_status reveal_status = sb_script_realm_call(realm, "reveal", 6, &result);
    if (reveal_status != SB_SCRIPT_OK) fprintf(stderr, "reveal: %s at %zu: %s\n",
                                               sb_script_status_name(reveal_status), result.offset, result.message);
    assert(reveal_status == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Count 3"));
    sb_view *visible = page(expected, frame.w);
    paint(view, frame, pixels);
    paint(visible, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    size_t blended = 0;
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i)
        if (pixels[i] == 0x902030) ++blended;
    assert(blended > 0);
    sb_view_destroy(visible);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* Compare a loop-driven currentColor restyle against independently parsed
 * opaque colors, including the inherited background and implicit border. */
static void for_current_color_paint(void) {
    static const char html[] =
        "<style>.palette{color:#204060;background:currentColor}"
        ".target{background:inherit;border:2px solid;width:100px;height:32px}"
        ".before{color:#c04020}.after{color:#209060}</style>"
        "<div class=palette><p id=report class='target before'>Count 0</p></div>";
    static const char before[] =
        "<style>.palette{color:#204060;background:#204060}"
        ".target{color:#c04020;background:#c04020;border:2px solid #c04020;"
        "width:100px;height:32px}</style>"
        "<div class=palette><p class=target>Count 0</p></div>";
    static const char after[] =
        "<style>.palette{color:#204060;background:#204060}"
        ".target{color:#209060;background:#209060;border:2px solid #209060;"
        "width:100px;height:32px}</style>"
        "<div class=palette><p class=target>Count 4</p></div>";
    static const char script[] =
        "function update(){let count=0; for(let i=0;i<4;i++){"
        "if(i===2) continue; count+=i;}"
        "let report=document.getElementById('report');"
        "report.textContent='Count '+count; report.className='target after';}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view = page(html, frame.w);
    sb_view *static_view = page(before, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(view), "Count 0"));
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    size_t before_color = 0;
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i)
        if (pixels[i] == 0xc04020) ++before_color;
    assert(before_color > 0);
    sb_view_destroy(static_view);

    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Count 4"));
    static_view = page(after, frame.w);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    size_t after_color = 0;
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i)
        if (pixels[i] == 0x209060) ++after_color;
    assert(after_color > 0);
    sb_view_destroy(static_view);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* Changing text alone must invalidate :empty, including when the original
 * text node is reattached. Compare each published frame with literal CSS. */
static void structural_update_paint(void) {
    static const char html[] =
        "<style>p{width:100px;height:32px;background:red}"
        "p:nth-child(2):only-of-type{background:#194e87}"
        "p:nth-child(2):only-of-type:empty{background:#246b4a}</style>"
        "<div hidden></div><p id=report>Ready</p>";
    static const char script[] =
        "function clear(){document.getElementById('report').textContent &&= '';}"
        "function fill(){document.getElementById('report').textContent ||= 'Restored';}"
        "function reportText(){return document.getElementById('report').textContent;}";
    static const struct { const char *call, *text, *color; uint32_t rgb; } stages[] = {
        {NULL, "Ready", "#194e87", 0x194e87}, {"clear", "", "#246b4a", 0x246b4a},
        {"fill", "Restored", "#194e87", 0x194e87}, {"fill", "Restored", "#194e87", 0x194e87}
    };
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view = page(html, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (size_t i = 0; i < sizeof stages / sizeof *stages; ++i) {
        const char *call = stages[i].call;
        if (call) {
            assert(sb_script_realm_call(realm, call, strlen(call), &result) == SB_SCRIPT_OK);
            sb_script_result_dispose(&result);
            assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        }
        report_is(realm, stages[i].text);
        char literal[160];
        int length = snprintf(literal, sizeof literal,
            "<p style='width:100px;height:32px;background:%s'>%s</p>",
            stages[i].color, stages[i].text);
        assert(length > 0 && (size_t)length < sizeof literal);
        sb_view *expected = page(literal, frame.w);
        assert(!strcmp(sb_view_text(view), sb_view_text(expected)));
        paint(view, frame, pixels);
        paint(expected, frame, reference);
        assert(!memcmp(pixels, reference, sizeof pixels));
        size_t colored = 0;
        for (size_t j = 0; j < WIDTH * HEIGHT; ++j)
            if (pixels[j] == stages[i].rgb) ++colored;
        assert(colored > 1000);
        sb_view_destroy(expected);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* The script writes literal spaces and newlines. A second publication only
 * changes the class, so the original DOM string must still be available. */
static void loop_whitespace_paint(void) {
    static const char html[] = "<style>p{width:5ch;background:#d9e8db;white-space:nowrap}"
                               ".rows{white-space:pre-line}</style><p id=report>Start</p>";
    static const char script[] =
        "function reportText(){return document.getElementById('report').textContent;}"
        "function write(){let s='';let i=0;do{i++;if(i===2)continue;"
        "s+=i+'   '+i+' \\n';}while(i<3);document.getElementById('report').textContent=s;}"
        "function rows(){document.getElementById('report').className='rows';}";
    static const char *calls[] = {"write", "rows"};
    static const char *visible[] = {"1 1 3 3", "1 1\n3 3\n"};
    static const char *references[] = {
        "<p style='width:50px;background:#d9e8db;white-space:pre'>1 1 3 3</p>",
        "<p style='width:50px;background:#d9e8db'>1 1<br>3 3<br></p>"
    };
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view = page(html, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (size_t i = 0; i < 2; ++i) {
        assert(sb_script_realm_call(realm, calls[i], strlen(calls[i]), &result) == SB_SCRIPT_OK);
        sb_script_result_dispose(&result);
        assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        report_is(realm, "1   1 \n3   3 \n");
        assert(!strcmp(sb_view_text(view), visible[i]));
        sb_view *expected = page(references[i], frame.w);
        assert(sb_view_height(view) == sb_view_height(expected));
        paint(view, frame, pixels);
        paint(expected, frame, reference);
        assert(!memcmp(pixels, reference, sizeof pixels));
        assert(pixels[(frame.y + 1) * WIDTH + frame.x + 1] == 0xd9e8db);
        sb_view_destroy(expected);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* Publish both the exponentiation result and the winning line style.
 * HTML defaults on the reference page take a separate cascade path. */
static void power_decoration_paint(void) {
    const char *html = "<style>.initial{text-decoration:underline}"
                       ".done{text-decoration:line-through solid green}</style>"
                       "<p class=initial id=report>Pending</p>";
    const char *script = "function update(){let item={amount:2};item.amount **= 3 ** 2;"
                         "let report=document.getElementById('report');"
                         "report.textContent='Total '+item.amount;report.className='done';}";
    const char *refs[] = {"<p><u>Pending</u></p>",
                          "<p><del style='text-decoration-color:green'>Total 512</del></p>"};
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    for (size_t step = 0; step < 2; ++step) {
        if (step) {
            assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
            sb_script_result_dispose(&result);
            assert(!strcmp(sb_view_text(v), "Pending"));
            assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
        }
        sb_view *expected = page(refs[step], frame.w);
        assert(!strcmp(sb_view_text(v), sb_view_text(expected)));
        paint(v, frame, pixels);
        paint(expected, frame, reference);
        assert(!memcmp(pixels, reference, sizeof pixels));
        int green = 0;
        for (int i = 0; i < WIDTH * HEIGHT; ++i)
            if (pixels[i] == 0x008000) ++green;
        assert(step ? green > 40 : green == 0);
        sb_view_destroy(expected);
    }
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

static void bitwise_indent_paint(void) {
    const char *html = "<style>.shifted{text-indent:10%}</style><p id=report>Pending</p>";
    const char *script = "function update(){let mask=1;mask<<=3;if(mask&8){"
                         "let report=document.getElementById('report');"
                         "report.className='shifted';report.textContent='Note '+mask;}}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w);
    sb_view *expected = page("<p style='margin-left:18px'>Note 8</p>", frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(!strcmp(sb_view_text(v), "Pending"));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(!strcmp(sb_view_text(v), "Note 8"));
    paint(v, frame, pixels);
    paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(expected);
    sb_view_destroy(v);
}

/* Prefixed literals and bitwise selection change the first flex item's
 * width, moving the middle item as space-between redistributes free space. */
static void prefixed_flex_paint(void) {
    static const char html[] =
        "<style>body{margin:0}.row{display:flex;justify-content:space-between;"
        "width:160px;height:24px}.item{height:24px;background:#aabbcc}"
        ".narrow{width:20px}.wide{width:40px}"
        ".mid{width:20px;height:24px;background:#226688}"
        ".end{width:20px;height:24px;background:#994411}</style>"
        "<div class=row><div id=report class='item narrow'>0</div>"
        "<div class=mid></div><div class=end></div></div>";
    static const char before[] =
        "<style>body{margin:0}.row{display:flex;width:160px;height:24px}"
        ".item{width:20px;height:24px;background:#aabbcc}"
        ".mid{margin-left:50px;width:20px;height:24px;background:#226688}"
        ".end{margin-left:50px;width:20px;height:24px;background:#994411}</style>"
        "<div class=row><div class=item>0</div><div class=mid></div>"
        "<div class=end></div></div>";
    static const char after[] =
        "<style>body{margin:0}.row{display:flex;width:160px;height:24px}"
        ".item{width:40px;height:24px;background:#aabbcc}"
        ".mid{margin-left:40px;width:20px;height:24px;background:#226688}"
        ".end{margin-left:40px;width:20px;height:24px;background:#994411}</style>"
        "<div class=row><div class=item>4</div><div class=mid></div>"
        "<div class=end></div></div>";
    static const char script[] =
        "function update(){let flags=0x20 | 0b10;"
        "let report=document.getElementById('report');"
        "if(flags & 0o2){report.textContent=''+(flags >> 0b11);"
        "report.className='item wide';}}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view = page(html, frame.w), *reference_view = page(before, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(view), "0"));
    paint(view, frame, pixels);
    paint(reference_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 2) * WIDTH + frame.x + 75] == 0x226688);
    sb_view_destroy(reference_view);

    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "4"));
    reference_view = page(after, frame.w);
    paint(view, frame, pixels);
    paint(reference_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 2) * WIDTH + frame.x + 75] != 0x226688);
    assert(pixels[(frame.y + 2) * WIDTH + frame.x + 95] == 0x226688);
    sb_view_destroy(reference_view);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* A numeric-separator mask selects an align-self override. Compare against
 * flex-start references with explicit margins before and after publication. */
static void separator_align_self_paint(void) {
    static const char html[] =
        "<style>body{margin:0}.row{display:flex;align-items:start;"
        "width:120px;height:80px;background:#eeeeee}"
        ".item{width:30px;height:20px;background:#246b4a;color:#ffffff}"
        ".end{align-self:end}.other{width:20px;height:20px;background:#194e87}</style>"
        "<div class=row><div id=report class=item>0</div><div class=other></div></div>";
    static const char before[] =
        "<style>body{margin:0}.row{display:flex;align-items:start;"
        "width:120px;height:80px;background:#eeeeee}"
        ".item{width:30px;height:20px;background:#246b4a;color:#ffffff}"
        ".other{width:20px;height:20px;background:#194e87}</style>"
        "<div class=row><div class=item>0</div><div class=other></div></div>";
    static const char after[] =
        "<style>body{margin:0}.row{display:flex;align-items:start;"
        "width:120px;height:80px;background:#eeeeee}"
        ".item{width:30px;height:20px;margin-top:60px;background:#246b4a;color:#ffffff}"
        ".other{width:20px;height:20px;background:#194e87}</style>"
        "<div class=row><div class=item>4</div><div class=other></div></div>";
    static const char script[] =
        "function align(){let flags=0b0_100 | 0x0_0;"
        "let report=document.getElementById('report');"
        "if(flags & 0o0_4){report.textContent=''+flags; report.className='item end';}}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view = page(html, frame.w), *reference_view = page(before, frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(view), "0"));
    paint(view, frame, pixels);
    paint(reference_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 5) * WIDTH + frame.x + 25] == 0x246b4a);
    assert(pixels[(frame.y + 65) * WIDTH + frame.x + 25] == 0xeeeeee);
    sb_view_destroy(reference_view);

    assert(sb_script_realm_call(realm, "align", 5, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(view), "0"));
    paint(view, frame, pixels);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "4"));
    reference_view = page(after, frame.w);
    paint(view, frame, pixels);
    paint(reference_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 5) * WIDTH + frame.x + 25] == 0xeeeeee);
    assert(pixels[(frame.y + 65) * WIDTH + frame.x + 25] == 0x246b4a);
    sb_view_destroy(reference_view);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
}

/* A comma expression stages two writes to one supported text-only node.
 * Changing its width moves the other two items to the next reversed row. */
static void comma_reverse_wrap_paint(void) {
    const char *html = "<style>body{margin:0}.row{display:flex;width:55px;gap:5px;"
                       "flex-direction:row-reverse;flex-wrap:wrap;background:#eeeeee}"
                       ".item{height:20px;background:#aa0000}.narrow{width:20px}.wide{width:35px}"
                       ".b{width:20px;height:20px;background:#00aa00}"
                       ".c{width:20px;height:20px;background:#0000aa}</style>"
                       "<div class=row><div id=report class='item narrow'>Old</div>"
                       "<div class=b></div><div class=c></div></div>";
    const char *refs[] = {
        "<style>body{margin:0}.row{position:relative;width:55px;height:45px;background:#eeeeee}"
        ".a,.b,.c{position:absolute;height:20px}.a{left:35px;top:0;width:20px;background:#aa0000}"
        ".b{left:10px;top:0;width:20px;background:#00aa00}"
        ".c{left:35px;top:25px;width:20px;background:#0000aa}</style>"
        "<div class=row><div class=a>Old</div><div class=b></div><div class=c></div></div>",
        "<style>body{margin:0}.row{position:relative;width:55px;height:45px;background:#eeeeee}"
        ".a,.b,.c{position:absolute;height:20px}.a{left:20px;top:0;width:35px;background:#aa0000}"
        ".b{left:35px;top:25px;width:20px;background:#00aa00}"
        ".c{left:10px;top:25px;width:20px;background:#0000aa}</style>"
        "<div class=row><div class=a>New</div><div class=b></div><div class=c></div></div>"};
    const char *script = "function update(){let report=document.getElementById('report');"
                         "(report.textContent='New',report.className='item wide');}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w), *expected = page(refs[0], frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 2) * WIDTH + frame.x + 12] == 0x00aa00);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(v), "Old"));
    paint(v, frame, pixels);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && strstr(sb_view_text(v), "New"));
    sb_view_destroy(expected); expected = page(refs[1], frame.w);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 2) * WIDTH + frame.x + 12] == 0xeeeeee);
    assert(pixels[(frame.y + 27) * WIDTH + frame.x + 12] == 0x0000aa);
    sb_view_destroy(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

/* A computed object property supplies a class that increases a column
 * item's height; both writes are published together on flush. */
static void computed_column_paint(void) {
    const char *html = "<style>body{margin:0}.column{display:flex;flex-direction:column;"
                       "width:50px;height:80px;gap:5px;background:#eeeeee}"
                       ".item{width:50px;height:20px;background:#aa0000}"
                       ".tall{height:35px}.next{width:50px;height:20px;background:#00aa00}</style>"
                       "<div class=column><div id=report class=item>Old</div><div class=next></div></div>";
    const char *refs[] = {
        "<style>body{margin:0}.column{position:relative;width:50px;height:80px;background:#eeeeee}"
        ".item,.next{position:absolute;left:0;width:50px}.item{top:0;height:20px;background:#aa0000}"
        ".next{top:25px;height:20px;background:#00aa00}</style>"
        "<div class=column><div class=item>Old</div><div class=next></div></div>",
        "<style>body{margin:0}.column{position:relative;width:50px;height:80px;background:#eeeeee}"
        ".item,.next{position:absolute;left:0;width:50px}.item{top:0;height:35px;background:#aa0000}"
        ".next{top:40px;height:20px;background:#00aa00}</style>"
        "<div class=column><div class=item>New</div><div class=next></div></div>"};
    const char *script = "function update(){let o={};let k='style';o[k]='item tall';"
                         "let report=document.getElementById('report');"
                         "report.textContent='New';report.className=o[k];}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w), *expected = page(refs[0], frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 27) * WIDTH + frame.x + 45] == 0x00aa00);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(v), "Old"));
    paint(v, frame, pixels);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && strstr(sb_view_text(v), "New"));
    sb_view_destroy(expected); expected = page(refs[1], frame.w);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 27) * WIDTH + frame.x + 45] == 0xaa0000);
    assert(pixels[(frame.y + 42) * WIDTH + frame.x + 45] == 0x00aa00);
    sb_view_destroy(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

/* Computed object updates stage text and a float-side class on the same
 * supported DOM target; the reference uses fixed absolute positions. */
static void computed_float_paint(void) {
    const char *html = "<style>body{margin:0}.box{width:100px;height:30px;background:#eeeeee}"
                       ".item{float:left;width:20px;height:20px;background:#aa0000}"
                       ".right{float:right}.other{float:left;width:20px;height:20px;background:#0000aa}"
                       "</style><div class=box><div id=report class=item>0</div><div class=other></div></div>";
    const char *refs[] = {
        "<style>body{margin:0}.box{position:relative;width:100px;height:30px;background:#eeeeee}"
        ".item,.other{position:absolute;top:0;width:20px;height:20px}"
        ".item{left:0;background:#aa0000}.other{left:20px;background:#0000aa}</style>"
        "<div class=box><div class=item>0</div><div class=other></div></div>",
        "<style>body{margin:0}.box{position:relative;width:100px;height:30px;background:#eeeeee}"
        ".item,.other{position:absolute;top:0;width:20px;height:20px}"
        ".item{left:80px;background:#aa0000}.other{left:0;background:#0000aa}</style>"
        "<div class=box><div class=item>2</div><div class=other></div></div>"};
    const char *script = "function update(){let o={n:0};o['n']++;o['n']+=1;"
                         "let report=document.getElementById('report');"
                         "report.textContent=''+o['n'];report.className='item right';}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w), *expected = page(refs[0], frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(!strcmp(sb_view_text(v), "0"));
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 10] == 0xaa0000);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(!strcmp(sb_view_text(v), "0"));
    paint(v, frame, pixels);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && !strcmp(sb_view_text(v), "2"));
    sb_view_destroy(expected); expected = page(refs[1], frame.w);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 10] == 0x0000aa);
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 90] == 0xaa0000);
    sb_view_destroy(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

/* A shorthand object value stages text and a minimum-height class together. */
static void shorthand_min_height_paint(void) {
    const char *html = "<style>body{margin:0}p{width:100px;height:20px;background:#aa0000}"
                       ".tall{min-height:50px}.next{width:100px;height:20px;background:#0000aa}</style>"
                       "<p id=report>Start</p><div class=next></div>";
    const char *refs[] = {
        "<style>body{margin:0}p{width:100px;height:20px;background:#aa0000}"
        ".next{width:100px;height:20px;background:#0000aa}</style><p>Start</p><div class=next></div>",
        "<style>body{margin:0}p{width:100px;height:50px;background:#aa0000}"
        ".next{width:100px;height:20px;background:#0000aa}</style><p>Count 2</p><div class=next></div>"};
    const char *script = "function update(){let n=2;let o={n};"
                         "let report=document.getElementById('report');"
                         "report.textContent='Count '+o.n;report.className='tall';}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w), *expected = page(refs[0], frame.w);
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 25) * WIDTH + frame.x + 90] == 0x0000aa);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(v), "Start"));
    paint(v, frame, pixels);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && strstr(sb_view_text(v), "Count 2"));
    sb_view_destroy(expected); expected = page(refs[1], frame.w);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 25) * WIDTH + frame.x + 90] == 0xaa0000);
    assert(pixels[(frame.y + 55) * WIDTH + frame.x + 90] == 0x0000aa);
    sb_view_destroy(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

/* Quoted object keys drive a staged text/class update that changes order. */
static void quoted_order_paint(void) {
    const char *html = "<style>body{margin:0}.row{display:flex;width:90px;height:20px;background:#eeeeee}"
                       ".item{width:30px;height:20px;background:#aa0000}.last{order:1}.first{order:-1}"
                       ".b{width:30px;height:20px;background:#00aa00}"
                       ".c{width:30px;height:20px;background:#0000aa}</style>"
                       "<div class=row><div id=report class='item last'>Old</div>"
                       "<div class=b></div><div class=c></div></div>";
    const char *refs[] = {
        "<style>body{margin:0}.row{position:relative;width:90px;height:20px;background:#eeeeee}"
        ".a,.b,.c{position:absolute;top:0;width:30px;height:20px}"
        ".a{left:60px;background:#aa0000}.b{left:0;background:#00aa00}"
        ".c{left:30px;background:#0000aa}</style>"
        "<div class=row><div class=a>Old</div><div class=b></div><div class=c></div></div>",
        "<style>body{margin:0}.row{position:relative;width:90px;height:20px;background:#eeeeee}"
        ".a,.b,.c{position:absolute;top:0;width:30px;height:20px}"
        ".a{left:0;background:#aa0000}.b{left:30px;background:#00aa00}"
        ".c{left:60px;background:#0000aa}</style>"
        "<div class=row><div class=a>New</div><div class=b></div><div class=c></div></div>"};
    const char *script = "function update(){let o={'name':'first'};"
                         "let report=document.getElementById('report');"
                         "report.textContent='New';report.className='item '+o.name;}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w), *expected = page(refs[0], frame.w);
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 10] == 0x00aa00);
    assert(sb_script_realm_call(realm, "update", 6, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(!strcmp(sb_view_text(v), "Old"));
    paint(v, frame, pixels); assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK && !strcmp(sb_view_text(v), "New"));
    sb_view_destroy(expected); expected = page(refs[1], frame.w);
    paint(v, frame, pixels); paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 10] == 0xaa0000);
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 70] == 0x0000aa);
    sb_view_destroy(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

/* A computed object write stages percentage margins in a row with a
 * percentage gap; both are checked against fixed-pixel layouts. */
static void computed_percent_spacing_paint(void) {
    const char *html =
        "<style>body{margin:0}.row{display:flex;width:100px;height:20px;gap:10%;background:#eeeeee}"
        ".item{width:20px;height:20px;background:#aa0000}"
        ".next{width:20px;height:20px;background:#0000aa}"
        ".item.active{margin-left:10%;margin-right:-5%}</style>"
        "<div class=row><div id=report class=item>X</div><div class=next></div></div>";
    const char *refs[] = {
        "<style>body{margin:0}.row{display:flex;width:100px;height:20px;gap:10px;background:#eeeeee}"
        ".item,.next{width:20px;height:20px}.item{background:#aa0000}"
        ".next{background:#0000aa}</style>"
        "<div class=row><div class=item>X</div><div class=next></div></div>",
        "<style>body{margin:0}.row{display:flex;width:100px;height:20px;gap:10px;background:#eeeeee}"
        ".item,.next{width:20px;height:20px}.item{margin-left:10px;margin-right:-5px;"
        "background:#aa0000}.next{background:#0000aa}</style>"
        "<div class=row><div class=item>X</div><div class=next></div></div>"};
    const char *script = "function update(){let o={};let key='class';o[key]='item active';"
                         "document.getElementById('report').className=o[key];}";
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *v = page(html, frame.w), *expected = page(refs[0], frame.w);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(v, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(v, frame, pixels);
    paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 5] == 0xaa0000);
    sb_script_status status = sb_script_realm_call(realm, "update", 6, &result);
    if (status != SB_SCRIPT_OK)
        fprintf(stderr, "percent spacing update: %s at %zu: %s\n",
                sb_script_status_name(status), result.offset, result.message);
    assert(status == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    paint(v, frame, pixels);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    sb_view_destroy(expected);
    expected = page(refs[1], frame.w);
    paint(v, frame, pixels);
    paint(expected, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 5] == 0xeeeeee);
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 15] == 0xaa0000);
    assert(pixels[(frame.y + 18) * WIDTH + frame.x + 40] == 0x0000aa);
    sb_view_destroy(expected);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(v);
}

int main(int argc, char **argv) {
    int cancel_mode = argc > 1 && !strcmp(argv[1], "--cancel");
    int local_mode = cancel_mode || (argc > 1 && !strcmp(argv[1], "--local"));
    int output_index = local_mode ? 4 : 3;
    assert(argc == output_index || argc == output_index + 3);
#ifndef SB_TEST_LOCAL
    assert(!local_mode);
#endif
    char source[8192], initial[8192];
    size_t initial_length = 0;
    struct desk_rect frame = {3, 5, 180, 145};
    sb_view *view;
    sb_script_result result = {0};
    host h = {0};
#ifdef SB_TEST_LOCAL
    int root_fd = -1;
    if (local_mode) {
        root_fd = local_open_root(argv[2]);
        assert(root_fd >= 0);
        view = sb_srvrui_create(NULL);
        assert(view && sb_script_local_load(view, root_fd, argv[3], frame.w, NULL,
                                            &h.realm, &result) == SB_SCRIPT_OK);
    } else
#endif
    {
        size_t source_length = read_file(argv[1], source, sizeof source);
        initial_length = read_file(argv[2], initial, sizeof initial);
        view = page(initial, frame.w);
        assert(sb_script_dom_create(view, source, source_length, NULL, &h.realm, &result) == SB_SCRIPT_OK);
    }
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, observe, &h);
    size_t target = find_checkbox(view, frame);
    int x, before_y, w, height;
    assert(!sb_view_control_box(view, target, &x, &before_y, &w, &height));
    assert_hit(view, frame, target);
    paint(view, frame, pixels);
    sb_view *static_view = page(initial_reference, frame.w);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    sb_view_destroy(static_view);
    assert(!strstr(sb_view_text(view), "must stay inert"));
    if (argc == output_index + 3) write_ppm(argv[output_index], pixels);
    if (cancel_mode) {
        assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 0);
        assert(h.cancelled == 1 && h.changes == 0);
        paint(view, frame, pixels);
        assert(!memcmp(pixels, reference, sizeof pixels));
        assert(strstr(sb_view_text(view), "Pending"));
    }
    assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 1);
    assert(h.changes == 1 && strstr(sb_view_text(view), "Pending"));
    static_view = page(pending_checked, frame.w);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    sb_view_destroy(static_view);
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Accepted") && !strstr(sb_view_text(view), "Pending"));
    assert(sb_view_find(view, "Accepted", 0) == 1);
    assert(!sb_view_select(view, 0, 0));
    int after_y;
    assert(!sb_view_control_box(view, target, &x, &after_y, &w, &height) && after_y > before_y);
    assert_hit(view, frame, target);
    static_view = page(updated, frame.w);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    int colored = 0;
    for (size_t i = 0; i < WIDTH * HEIGHT; ++i) if (pixels[i] == 0x246b4a) ++colored;
    assert(colored > 0);
    if (argc == output_index + 3) write_ppm(argv[output_index + 1], pixels);
    frame.w = 130;
    assert(!sb_view_layout(view, frame.w) && !sb_view_layout(static_view, frame.w));
    assert_hit(view, frame, target);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    sb_view_destroy(static_view);

    pump(h.realm, 24, 0);
    report_is(h.realm, "Accepted");
    assert(strstr(sb_view_text(view), "Accepted"));
    pump(h.realm, 25, 1);
    report_is(h.realm, "Complete");
    assert(strstr(sb_view_text(view), "Accepted") && !strstr(sb_view_text(view), "Complete"));
    assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
    assert(strstr(sb_view_text(view), "Complete") && !strstr(sb_view_text(view), "Accepted"));
    assert_hit(view, frame, target);
    static_view = page(completed, frame.w);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    frame.w = 180;
    assert(!sb_view_layout(view, frame.w) && !sb_view_layout(static_view, frame.w));
    assert_hit(view, frame, target);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    if (argc == output_index + 3) write_ppm(argv[output_index + 2], pixels);
    sb_view_destroy(static_view);

    assert(sb_script_realm_call(h.realm, "scheduleAgain", 13, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, NULL, NULL);
#ifdef SB_TEST_LOCAL
    sb_script_realm *replacement = NULL;
    if (local_mode) {
        assert(sb_script_local_load(view, root_fd, argv[3], frame.w, NULL,
                                    &replacement, &result) == SB_SCRIPT_OK);
        assert(replacement);
        sb_script_result_dispose(&result);
    } else
#endif
        assert(!sb_view_load_html(view, initial, initial_length) && !sb_view_layout(view, frame.w));
    int fired = -1;
    assert(sb_script_dom_pump(h.realm, 50, &fired, &result) == SB_SCRIPT_INVALID && fired == 0);
    sb_script_result_dispose(&result);
    assert(strstr(sb_view_text(view), "Pending") && !strstr(sb_view_text(view), "Complete"));
    static_view = page(initial_reference, frame.w);
    paint(view, frame, pixels);
    paint(static_view, frame, reference);
    assert(!memcmp(pixels, reference, sizeof pixels));
    sb_view_destroy(static_view);
    assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
#ifdef SB_TEST_LOCAL
    if (local_mode) {
        h.realm = replacement;
        h.changes = 0;
        h.cancelled = 0;
        sb_view_set_event_handler(view, observe, &h);
        target = find_checkbox(view, frame);
        if (cancel_mode) {
            assert(sb_view_activate(view, target) == SB_HANDLED && sb_view_checked(view, target) == 0);
            assert(h.cancelled == 1 && h.changes == 0);
            paint(view, frame, pixels);
            assert(!memcmp(pixels, reference, sizeof pixels));
        }
        assert(sb_view_activate(view, target) == SB_HANDLED && h.changes == 1 &&
               sb_view_checked(view, target) == 1);
        assert(sb_script_dom_flush(h.realm) == SB_SCRIPT_OK);
        assert(strstr(sb_view_text(view), "Accepted"));
        static_view = page(updated, frame.w);
        paint(view, frame, pixels);
        paint(static_view, frame, reference);
        assert(!memcmp(pixels, reference, sizeof pixels));
        sb_view_destroy(static_view);
        sb_view_set_event_handler(view, NULL, NULL);
        assert(sb_script_realm_destroy(h.realm) == SB_SCRIPT_OK);
        local_close_root(root_fd);
    }
#endif
    sb_view_destroy(view);
    reveal_update_paint();
    for_current_color_paint();
    structural_update_paint();
    loop_whitespace_paint();
    power_decoration_paint();
    bitwise_indent_paint();
    prefixed_flex_paint();
    separator_align_self_paint();
    comma_reverse_wrap_paint();
    computed_column_paint();
    computed_float_paint();
    shorthand_min_height_paint();
    quoted_order_paint();
    computed_percent_spacing_paint();
    puts("script DOM offscreen paint passed");
    return 0;
}
