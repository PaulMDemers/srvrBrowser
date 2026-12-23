#include "spacing_paint.h"

int main(void) {
    const paint_case cases[] = {
        {"width:100px;height:20px;gap:10px", "flex:1 1 20px", "flex:3 1 30%",
         100,20, 0,0,30,20, 40,0,60,20},
        {"width:90px;height:20px", "flex:0 1 80px;min-width:70px", "flex:0 1 40px",
         90,20, 0,0,70,20, 70,0,20,20},
        {"width:100px;height:20px;gap:10px;flex-direction:row-reverse", "flex:0 0 20px", "flex:0 0 30%",
         100,20, 80,0,20,20, 40,0,30,20},
        {"width:100px;height:25px;gap:5px;flex-wrap:wrap", "flex:1 1 60px;height:10px", "flex:1 1 50px;height:10px",
         100,25, 0,0,100,10, 0,15,100,10},
        {"width:20px;height:90px;flex-direction:column", "flex:0 1 80px", "flex:0 2 40px",
         20,90, 0,0,20,65, 0,65,20,25},
        {"width:20px;height:100px;gap:10px;flex-direction:column", "flex:1 1 20px", "flex:3 1 30%",
         20,100, 0,0,20,30, 0,40,20,60}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int zoom = 1; zoom <= 2; ++zoom)
            for (int scale = 1; scale <= 2; ++scale) check(&cases[i], zoom, scale, "display:flex;");
    puts("flex basis and factor pixels passed");
    return 0;
}
