#include <cassert>
#include <cstdio>
#include "../romsel_dsimenutheme/arm9/source/navInput.h"
int main() {
    NavDpad d;
    d.reset(0,0);
    // Three separate taps during a blocked foreground loop stay three taps.
    for (unsigned t=1;t<=6;t++) d.sample(t%2 ? d.Right : 0,t);
    assert(d.pop(7)==d.Right);assert(d.pop(7)==d.Right);assert(d.pop(7)==d.Right);assert(d.pop(7)==0);
    // Alternating taps preserve order, including a reversal during animation.
    d.sample(d.Left,8);d.sample(0,9);d.sample(d.Right,10);d.sample(0,11);
    assert(d.pop(12)==d.Left);assert(d.pop(12)==d.Right);assert(d.pop(12)==0);
    // A held direction waits 18 frames then repeats every six, without catch-up.
    d.reset(0,0);d.sample(d.Right,1);assert(d.pop(1)==d.Right);
    for(unsigned t=2;t<19;t++){d.sample(d.Right,t);assert(d.pop(t)==0);}
    d.sample(d.Right,19);assert(d.pop(19)==d.Right);assert(d.pop(19)==0);
    d.sample(d.Right,80);assert(d.pop(80)==d.Right);assert(d.pop(80)==0);
    d.sample(0,81);assert(d.pop(100)==0);
    // Held buttons across a dialog boundary do not turn into phantom presses.
    d.reset(d.Left,100);assert(d.pop(101)==0);d.sample(0,102);assert(d.pop(102)==0);
    // Opposing directions cancel repeat; the queue stays bounded.
    d.sample(d.Left|d.Right,103);assert(d.pop(130)==0);
    d.reset(0,0);for(unsigned t=1;t<40;t++)d.sample(t%2?d.Left:0,t);
    unsigned n=0;while(d.pop(40))n++;assert(n==15);assert(d.dropped()==5);
    puts("PASS: rapid taps, reversal, repeat timing, no repeat backlog, dialog boundary, bounded queue");
}
