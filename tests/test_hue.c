#include "css/color.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void valid(const char *text, uint32_t expected) {
    int color = 0;
    assert(sb_css_hue(text, 1, &color));
    assert((uint32_t)color == expected);
}
static void invalid(const char *text) {
    int color = 123;
    assert(!sb_css_hue(text, 1, &color) && color == 123);
}
int main(void) {
    valid("hsl(0 100% 50%)", 0xff0000);
    valid("hsl(648 100% 5% / 32%)", UINT32_C(0xad14001a));
    valid("hsl(45 80% 50% / 74%)", UINT32_C(0x42e6b31a));
    valid("hwb(-344 52% 68% / 100%)", UINT32_C(0x006f6f6f));
    valid("HSL(120, 100%, 25%)", 0x008000);
    valid("hsla(240,100%,50%,.5)", 0x7f0000ff);
    valid("hsl(120 100 50 / 50%)", 0x7f00ff00);
    valid("hsl(-120deg 100% 50%)", 0x0000ff);
    valid("hsl(200grad 100% 50%)", 0x00ffff);
    valid("hsl(.5turn 100% 50%)", 0x00ffff);
    valid("hsl(3.141592653589793rad 100% 50%)", 0x00ffff);
    valid("hsl(360000000000000000000120deg 100% 50%)", 0x00ff00);
    valid("hsl(3.6e2 1e2 5e1)", 0xff0000);
    valid("hsl(0 -1% 50%)", 0x808080);
    valid("hsl(none none 50%)", 0x808080);
    valid("hsl(0 200% 200%)", 0x00ffff);
    valid("hwb(120 0% 0%)", 0x00ff00);
    valid("hwb(0 50% 0%)", 0xff8080);
    valid("hwb(45 40% 80%)", 0x555555);
    valid("hwb(0 150% 50%)", 0xbfbfbf);
    valid("hwb(none none none / 0%)", UINT32_C(0xffff0000));
    valid("hwb(720 0 0 / 1)", 0xff0000);
    invalid("hwb(0, 0%, 0%)");
    invalid("hsl(0, 100, 50)");
    invalid("hsl(none, 100%, 50%)");
    invalid("hsl(0, 100% 50%)");
    invalid("hsl(0 100%, 50%)");
    invalid("hsl(0 100% 50% /)");
    invalid("hsl(0 100% 50% / .5)junk");
    invalid("hsl(0 100% 50% 1)");
    invalid("hsl(1e513 100% 50%)");
    invalid("hsl(90foo 100% 50%)");
    int color = 0;
    assert(!sb_css_hue("hsl(0 100% 50% / .5)", 0, &color));
    assert(sb_css_hue("hsl(0 100% 50% / 1)", 0, &color) && color == 0xff0000);
    puts("CSS HSL and HWB colors passed");
    return 0;
}
