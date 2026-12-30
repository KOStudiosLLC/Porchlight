// The lid of a case whose contents are still being read: it moves in every refresh, shows no more than the rim until all is there, and
// is as quick as ever when it is. See case_lid_waits_test.py.
#include "caseLid.h"
#include <cstdio>
#include <cstdlib>
using CaseBody::Lid;
static int bad; static void must(bool ok, const char *what, int n, float a) { if (!ok) { ++bad; if (bad < 9) printf("FAIL %s (%d, %.1f)\n", what, n, double(a)); } }
int main() {
    int plain = 0; { Lid l; l.set(true); while (l.a < 180) l.tick(), ++plain; }
    for (int there = 0; there <= 80; ++there) for (bool hurry : {false, true}) {     // all is there after so many refreshes
        Lid l; l.set(true); int n = 0; float was = 0; l.hurry = hurry;
        for (; l.a < 180 && n < 400; ++n) {
            l.waits = n < there; l.tick(); if (n >= Lid{}.press + 2) must(l.a > was, "stands", there, l.a); was = l.a;
            if (l.waits) must(l.a < 45, "shows what is not there", there, l.a);
        }
        if (there <= 3) must(hurry || n <= plain, "is later though all was there", n, plain);
        must(n <= there + plain, "comes late after it", n - there, plain);
    }
    { Lid l; l.set(true); l.waits = true; int n = 0; while (l.a < 180 && n < 400) l.tick(), ++n; must(n < 90 + plain + 5, "waits for ever", n, l.a); }        // what never comes
    { Lid l; l.set(true); l.waits = true; for (int i = 0; i < 40; ++i) l.tick(); l.set(false); int n = 0; while (l.a > 0 && n < 99) l.tick(), ++n; must(n < 30, "does not shut", n, l.a);     // B meanwhile, and A again
      l.set(true); l.waits = false; for (n = 0; l.a < 180 && n < 99; ++n) l.tick(); must(n <= plain, "is not as quick the second time", n, plain); }
    if (!bad) printf("PASS case_lid_waits: it opens in %d refreshes when all is there\n", plain);
    return bad != 0;
}
