#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    sb_script_realm *realm;
    int armed;
    unsigned polls, clicks;
} host;

static int cancelled(void *context) {
    host *state = context;
    return state->armed && ++state->polls >= 100;
}

static unsigned forward(void *context, const sb_view *view, const sb_event *event) {
    host *state = context;
    if (event->phase != SB_AT_TARGET || event->type != SB_CLICK) return 0;
    sb_script_result result = {0};
    unsigned flags = 0;
    assert(sb_script_dom_dispatch_with_flags(state->realm, view, event, &flags, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    ++state->clicks;
    return flags;
}

static void call(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != expected || (status == SB_SCRIPT_OK &&
        (result.kind != SB_SCRIPT_BOOLEAN || result.number != 1)))
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == expected);
    if (status == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}

static void frame(sb_view *view, int wide) {
    for (int zoom = 1; zoom <= 2; ++zoom) for (int density = 1; density <= 2; ++density) {
        int width = 80 * zoom, height = 40 * zoom, scale = zoom * density;
        int stride = width * density;
        uint32_t pixels[320 * 160] = {0};
        struct desk_canvas canvas;
        assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
        assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, canvas.clip, 0));
        assert(pixels[5*scale*stride + 5*scale] == (wide ? 0x008000 : 0xff0000));
        assert(pixels[5*scale*stride + 30*scale] == (wide ? 0x008000 : 0xffffff));
        size_t link = sb_view_link_at(view, 5*zoom, 5*zoom);
        assert(link && !strcmp(sb_view_link_href(view, link), "target"));
        assert((sb_view_link_at(view, 30*zoom, 5*zoom) == link) == !!wide);
    }
}

int main(void) {
    static const char html[] =
        "<style>body{margin:0;background:white}.card{height:10px;width:20px;background:red}"
        ".card.wide{width:40px;background:green}a{display:block;width:100%;height:10px;background:inherit}</style>"
        "<div id=card class=card data-next=wide><a href=target></a></div>"
        "<input id=trigger type=checkbox><span></span><script>document.getElementById('card').className='wide'</script>";
    static const char script[] =
        "let card=document.getElementById('card');let box=document.getElementById('trigger');let probe=document.querySelector('span');let touched=0;"
        "function click(e){if(!box.checked || probe.hasAttributes())throw 1;probe.className='x';"
        "let key='next';if(card.getAttributeNS(null,'data-next')!==card.dataset[key])throw 2;"
        "card.className=probe.hasAttributes()?'card '+card.dataset[key]:'card';"
        "if(!card.hasAttributeNS(null,'class'))throw 3;e.preventDefault();}"
        "box.addEventListener('click',click);"
        "function changed(){return card.className==='card wide' && !box.checked;}"
        "function work(){card.className='card';touched=1;let i=0;while(i<80){let x=card.dataset['missing'];i++;}return true;}"
        "function intact(){return touched===1 && card.className==='card wide' && !box.checked;}"
        "function restored(){return card.className==='card' && !box.checked;}";
    host state = {0};
    sb_script_options options = sb_script_defaults();
    options.cancelled = cancelled;
    options.context = &state;
    options.steps = 100000;
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 80));
    frame(view, 0);
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), &options, &state.realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    sb_view_set_event_handler(view, forward, &state);
    size_t link = sb_view_focus_next(view, 0);
    assert(link);
    size_t box = sb_view_focus_next(view, 0);
    assert(box && !strcmp(sb_view_element_id(view, box), "trigger"));
    assert(sb_view_activate(view, box) == SB_HANDLED && !sb_view_checked(view, box) && state.clicks == 1);
    call(state.realm, "changed", SB_SCRIPT_OK);
    frame(view, 0);
    assert(sb_script_dom_flush(state.realm) == SB_SCRIPT_OK);
    frame(view, 1);
    state.armed = 1;
    call(state.realm, "work", SB_SCRIPT_CANCELLED);
    assert(state.polls >= 100);
    state.armed = 0;
    call(state.realm, "intact", SB_SCRIPT_OK);
    frame(view, 1);
    call(state.realm, "work", SB_SCRIPT_OK);
    frame(view, 1);
    assert(sb_script_dom_flush(state.realm) == SB_SCRIPT_OK);
    call(state.realm, "restored", SB_SCRIPT_OK);
    frame(view, 0);
    sb_view_set_event_handler(view, NULL, NULL);
    assert(sb_script_realm_destroy(state.realm) == SB_SCRIPT_OK);
    sb_view_destroy(view);
    puts("computed dataset click, paint and cancellation passed");
}
