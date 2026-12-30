#pragma once
#include <cstdint>
namespace NavSelectSheet {
// Bounded counters survive the small event ring. A gap counts a missing
// waiting bgOperations call; it does not assert that the ISR missed a paint.
struct Metrics {
    uint32_t opens=0, frames=0, bgMax=0, bgOver=0, gaps=0, lastVb=0;
    uint32_t paints=0, paintMax=0, irqs=0, irqMax=0;
    uint32_t fitMax=0, textMax=0, artMax=0;
    bool haveFrame=false;
    void begin() { ++opens; haveFrame=false; }
    void frame(uint32_t us,uint32_t vb) {
        ++frames; if(us>bgMax)bgMax=us; if(us>16715)++bgOver;
        if(haveFrame && vb-lastVb>1)gaps+=vb-lastVb-1;
        lastVb=vb; haveFrame=true;
    }
    void paint(uint32_t us,uint32_t fit=0,uint32_t text=0,uint32_t art=0) {
        ++paints; if(us>paintMax)paintMax=us;
        if(fit>fitMax)fitMax=fit;
        if(text>textMax)textMax=text;
        if(art>artMax)artMax=art;
    }
    void irq(uint32_t us) { ++irqs; if(us>irqMax)irqMax=us; }
};
}
