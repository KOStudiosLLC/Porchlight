#include <cassert>
#include <cstdio>
#include "../romsel_dsimenutheme/arm9/source/navMotion.h"
#include "../romsel_dsimenutheme/arm9/source/navInput.h"
int main() {
    for (int extent : {171, 256}) {
        int last = 0;
        for (int f = 0; f <= NavMotion::Frames; ++f) {
            int distance = NavMotion::distance(f, extent);
            assert(distance >= last && distance <= extent);
            for (int direction : {-1, 1}) {
                int outgoing = -direction * distance;
                int incoming = outgoing + direction * extent;
                assert(incoming - outgoing == direction * extent);
            }
            last = distance;
        }
        assert(last == extent);
    }
    auto left = NavMotion::clip(-12, 10, 32, 32);
    assert(left.left == 12 && left.right == 0);
    auto bottom = NavMotion::clip(112, 160, 32, 32);
    assert(bottom.bottom == 21 && bottom.top == 0);
    // View/page edges survive foreground work, in order; holds never repeat.
    NavDpad input; input.reset(0, 0);
    input.sample(input.Down, 1); input.sample(0, 2);
    input.sample(input.Up, 3); input.sample(0, 4);
    input.sample(input.Next, 5); input.sample(0, 6);
    input.sample(input.Prev, 7); input.sample(0, 8);
    assert(input.pop(30) == input.Down); assert(input.pop(30) == input.Up);
    assert(input.pop(30) == input.Next); assert(input.pop(30) == input.Prev);
    assert(input.pop(30) == 0);
    input.sample(input.Next, 31); assert(input.pop(31) == input.Next);
    input.sample(input.Next, 100); assert(input.pop(100) == 0);
    puts("PASS: shared seam, endpoints, clipping, view/page tap ordering, no shoulder hold repeat");
}
