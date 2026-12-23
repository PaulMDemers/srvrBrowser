#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void unchanged_failure(sb_view *v, size_t submitter, size_t capacity) {
    char out[512] = "sentinel";
    sb_form_data data = {.action = "unchanged", .post = 7, .length = 42};
    assert(sb_view_encode_form(v, submitter, &data, out, capacity) == -1);
    assert(!strcmp(out, "sentinel") && !strcmp(data.action, "unchanged") && data.post == 7 &&
           data.length == 42);
}
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 1; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    return 0;
}
static void real_document(void) {
    const char html[] = "<form action='/save' method='post'>"
                        "<input id=q name=q value=old>"
                        "<input name=flag type=checkbox checked>"
                        "<select id=pick name=kind><option value=a>Alpha</option>"
                        "<option value=b>Beta</option></select>"
                        "<input name=secret value=yes style='display:none'>"
                        "<button id=submit name=submit value=send>Save</button></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 400));
    size_t q = by_id(v, "q"), pick = by_id(v, "pick"), button = by_id(v, "submit");
    assert(q && pick && button && !sb_view_focus(v, q));
    assert(!sb_view_field_select(v, 0, 3) && !sb_view_field_insert(v, "new words"));
    assert(!sb_view_choose(v, pick, 1));
    sb_form_data data;
    char out[160];
    assert(!sb_view_encode_form(v, button, &data, out, sizeof(out)));
    assert(!strcmp(out, "q=new+words&flag=on&kind=b&secret=yes&submit=send"));
    assert(data.post == 1 && !strcmp(data.action, "/save") && data.length == strlen(out));
    sb_view_destroy(v);
}
int main(void) {
    sb_view v = {0};
    sb_node nodes[13] = {{0}};
    sb_field field = {0}, hidden = {0}, disabled = {0};
    sb_choice selected = {.count = 2,
                          .selected = 1,
                          .options = {{"First", "a", false}, {"Second", "selected value", false}}};
    sb_choice no_success = {
        .count = 2, .selected = 1, .options = {{"First", "a", false}, {"Disabled", "b", true}}};
    nodes[0].tag = "html";
    nodes[1].tag = "form";
    nodes[1].action = "/send?target";
    nodes[1].method = "PoSt";
    nodes[1].enctype = "Application/X-Www-Form-Urlencoded";
    nodes[2] = (sb_node){.tag = "input", .form = 1, .name = "na me\n", .field = &field};
    nodes[3] =
        (sb_node){.tag = "input", .form = 1, .name = "tag", .checkbox = true, .checked = true};
    nodes[4] = (sb_node){.tag = "input",
                         .form = 1,
                         .name = "tag",
                         .value = "v+%",
                         .checkbox = true,
                         .checked = true};
    nodes[5] = (sb_node){.tag = "select", .form = 1, .name = "choice", .choice = &selected};
    nodes[6] = (sb_node){.tag = "input", .form = 1, .name = "hidden", .field = &hidden};
    nodes[6].style.display = SB_NONE;
    nodes[7] = (sb_node){
        .tag = "input", .form = 1, .name = "disabled", .field = &disabled, .disabled = true};
    nodes[8] = (sb_node){.tag = "button", .form = 1, .name = "go", .button = "Send"};
    nodes[9] =
        (sb_node){.tag = "button", .form = 1, .name = "other", .value = "other", .button = "Other"};
    nodes[10] = (sb_node){.tag = "input", .form = 1, .name = "unchecked", .checkbox = true};
    nodes[11] = (sb_node){.tag = "select", .form = 1, .name = "blocked", .choice = &no_success};
    nodes[12] = (sb_node){.tag = "input", .form = 1, .name = "", .field = &disabled};
    strcpy(hidden.data, "included");
    v.doc.nodes = nodes;
    v.doc.count = 13;
    v.focused = 2;
    assert(!sb_view_field_insert(&v, "\xc3\xa9 &\r\nx\ry\nz*~"));
    /* The field API removes CR/LF; retain line breaks here to exercise the
     * form normalization required for control names and values. */
    strcpy(field.data, "\xc3\xa9 &\r\nx\ry\nz*~");
    const char *expected = "na+me%0D%0A=%C3%A9+%26%0D%0Ax%0D%0Ay%0D%0Az*%7E&tag=on&tag=v%2B%25&"
                           "choice=selected+value&hidden=included&go=";
    sb_form_data data = {0};
    assert(!sb_view_encode_form(&v, 8, &data, NULL, 0));
    assert(data.post == 1 && !strcmp(data.action, "/send?target") &&
           data.length == strlen(expected));
    char out[512];
    assert(!sb_view_encode_form(&v, 8, &data, out, strlen(expected) + 1));
    assert(!strcmp(out, expected));
    unchanged_failure(&v, 8, strlen(expected));
    assert(sb_view_encode_form(&v, 8, &data, NULL, 1) == -1);
    unchanged_failure(&v, 2, sizeof(out));
    nodes[8].disabled = true;
    unchanged_failure(&v, 8, sizeof(out));
    nodes[8].disabled = false;
    nodes[8].form = 0;
    unchanged_failure(&v, 8, sizeof(out));
    nodes[8].form = 1;
    nodes[8].form_override = true;
    unchanged_failure(&v, 8, sizeof(out));
    nodes[8].form_override = false;
    nodes[1].form_override = true;
    unchanged_failure(&v, 8, sizeof(out));
    nodes[1].form_override = false;
    nodes[3].form_override = true;
    unchanged_failure(&v, 8, sizeof(out));
    nodes[3].form_override = false;
    nodes[1].method = "put";
    unchanged_failure(&v, 8, sizeof(out));
    nodes[1].method = "GET";
    nodes[1].enctype = "multipart/form-data";
    unchanged_failure(&v, 8, sizeof(out));
    nodes[1].enctype = "";
    nodes[1].method = "";
    nodes[1].action = NULL;
    assert(!sb_view_encode_form(&v, 8, &data, out, sizeof(out)) && !data.post &&
           !strcmp(data.action, ""));
    nodes[1].method = NULL;
    nodes[1].enctype = NULL;
    selected.selected = SIZE_MAX;
    assert(!sb_view_encode_form(&v, 8, &data, out, sizeof(out)) && !strstr(out, "choice="));
    nodes[8].value = "send me";
    nodes[8].name = "action";
    assert(!sb_view_encode_form(&v, 8, &data, out, sizeof(out)) && strstr(out, "action=send+me"));
    nodes[1].tag = "div";
    unchanged_failure(&v, 8, sizeof(out));
    real_document();
    puts("Form encoding tests passed");
    return 0;
}
