#include "spacing_paint.h"

int main(void) {
    const paint_case cases[] = {
        /* 10% top and left both use the 100px width. */
        {"width:100px;height:50px;padding-top:1px", "height:10px;margin:10% 10% 0 10%", "display:none",
         100,51, 10,11,80,10, 0,0,0,0},
        {"display:flex;width:100px;height:80px", "width:20px;height:10px;margin-left:10%;margin-top:10%", "width:20px;height:10px",
         100,80, 10,10,20,10, 30,0,20,10},
        {"display:flex;flex-direction:column;width:100px;height:80px", "width:20px;height:10px;margin-left:10%;margin-top:10%", "width:20px;height:10px",
         100,80, 10,10,20,10, 0,20,20,10},
        {"display:flex;width:100px;height:50px;column-gap:20%", "width:20px;height:10px", "width:20px;height:10px",
         100,50, 0,0,20,10, 40,0,20,10},
        {"display:flex;flex-direction:column;width:100px;height:100px;row-gap:10%", "width:20px;height:20px", "width:20px;height:20px",
         100,100, 0,0,20,20, 0,30,20,20},
        {"display:grid;width:100px;height:100px;grid-template-columns:40px 40px;grid-template-rows:20px;column-gap:10%;align-content:start", "height:20px", "height:20px",
         100,100, 0,0,40,20, 50,0,40,20},
        {"display:grid;width:100px;height:100px;grid-template-columns:80px;grid-template-rows:20px 20px;row-gap:10%;align-content:start", "height:20px;margin-left:10%", "height:20px;margin-left:10%",
         100,100, 8,0,72,20, 8,30,72,20}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int zoom = 1; zoom <= 2; ++zoom)
            for (int scale = 1; scale <= 2; ++scale) check(&cases[i], zoom, scale, "");
    puts("percentage spacing pixels passed");
    return 0;
}
