#include "css/positions.h"
#include <assert.h>
#include <string.h>

static void formulas(void) {
    static const struct { const char *input; int a, b; } valid[] = {
        {"ODd", 2, 1}, {" EvEn\r", 2, 0}, {"\f-2N + 10", -2, 10},
        {"n- 2", 1, -2}, {"+n", 1, 0}, {"-N", -1, 0}, {"0n+3", 0, 3},
        {"-0", 0, 0}, {"+23", 0, 23}, {"\t0012n-01", 12, -1},
        {"2147483647n - 2147483647", INT_MAX, -INT_MAX}
    };
    static const char *invalid[] = {
        "", " ", "odd n", "even+1", "of .item", "1 of .item", "+", "-", "+ n",
        "n 2", "n-+1", "n --1", "2 n+1", "n+", "0.5n", "1e2", "n+1.1", "n-",
        "n n", "5n-2x", "2147483648n", "-99999999999999999999", "n+2147483648"
    };
    sb_css_anb f;
    for (size_t i = 0; i < sizeof valid / sizeof *valid; ++i) {
        assert(sb_css_parse_anb(valid[i].input, strlen(valid[i].input), &f));
        assert(f.a == valid[i].a && f.b == valid[i].b);
    }
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i)
        assert(!sb_css_parse_anb(invalid[i], strlen(invalid[i]), &f));
    /* Cross-check signed arithmetic against the definition An+B for n >= 0. */
    for (int a = -8; a <= 8; ++a)
        for (int b = -12; b <= 12; ++b)
            for (int p = 0; p <= 32; ++p) {
                bool expected = false;
                for (int n = 0; n <= 44; ++n)
                    if (p > 0 && a*n+b == p) expected = true;
                assert(sb_css_anb_matches((sb_css_anb){a,b}, (size_t)p) == expected);
            }
    assert(sb_css_anb_matches((sb_css_anb){2,-1}, SIZE_MAX));
    assert(!sb_css_anb_matches((sb_css_anb){-1,INT_MAX}, SIZE_MAX));
}

static sb_metrics measure(void *ctx, int size, const char *s) {
    (void)ctx;
    return (sb_metrics){(int)strlen(s) * 8, size, 4};
}

static int charge(sb_view *view, sb_style_budget *budget) {
    if (!budget->remaining) return sb_fail(view, "stopped");
    --budget->remaining;
    return 0;
}

static void positions(void) {
    const char html[] = "<section><b></b>txt<i></i><b hidden></b><a></a>"
                        "<B></B><u></u><a></a><i></i><i></i><!--end--></section>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    size_t memory = v->used;
    sb_arena arena = {.view = v};
    sb_style_budget budget = {.remaining = 1000};
    sb_css_position *pos = sb_css_positions(&arena, &v->doc, true, &budget, charge);
    assert(pos && budget.remaining < 1000);
    assert(pos[0].forward == 1 && pos[0].reverse == 1 &&
           pos[0].type_forward == 1 && pos[0].type_reverse == 1);
    size_t seen = 0;
    for (size_t i = 1; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        if (!n->tag) continue;
        size_t before = 0, after = 0, same_before = 0, same_after = 0;
        bool found = false;
        for (size_t j = v->doc.nodes[n->parent].first; j; j = v->doc.nodes[j].next) {
            const char *tag = v->doc.nodes[j].tag;
            if (!tag) continue;
            if (j == i) found = true;
            else if (found) { ++after; same_after += !strcmp(n->tag, tag); }
            else { ++before; same_before += !strcmp(n->tag, tag); }
        }
        assert(found && pos[i].forward == before + 1 && pos[i].reverse == after + 1);
        assert(pos[i].type_forward == same_before + 1 && pos[i].type_reverse == same_after + 1);
        ++seen;
    }
    assert(seen == 12);
    sb_release(&arena);
    assert(v->used == memory);
    size_t used = 1000 - budget.remaining;
    for (size_t k = 0; k < used; ++k) {
        budget.remaining = k;
        assert(!sb_css_positions(&arena, &v->doc, true, &budget, charge));
        assert(!budget.remaining && !strcmp(sb_view_error(v), "stopped"));
        sb_release(&arena);
        assert(v->used == memory);
    }
    pos = sb_css_positions(&arena, &v->doc, false, NULL, NULL);
    assert(pos);
    size_t section = v->doc.nodes[2].first;
    assert(!strcmp(v->doc.nodes[section].tag, "section"));
    size_t last = v->doc.nodes[section].last;
    assert(pos[last].forward == 9 && pos[last].reverse == 1 && !pos[last].type_forward);
    sb_release(&arena);
    sb_view_destroy(v);
}

int main(void) {
    formulas();
    positions();
    return 0;
}
