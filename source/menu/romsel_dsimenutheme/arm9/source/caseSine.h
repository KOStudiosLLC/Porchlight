#pragma once
// Sine and cosine for the game case. The library's are exact for any angle however large, which costs 4.7 KB; these are within
// a millionth for every angle a case has (the longest sway counts refreshes for days).
namespace CaseBody {
inline __attribute__((noinline)) float quarterSine(float a, int turn) {   // sine of a plus `turn` quarter turns
    const float q = a * .636619772f; const int n = int(q + (q < 0 ? -.5f : .5f)); const float x = (a - n * 1.5703125f) - n * 4.83826794896619e-4f, x2 = x * x; turn += n;
    const float y = turn & 1 ? 1 + x2 * (-.5f + x2 * (.0416666667f + x2 * (-.00138888889f + x2 * 2.48015873e-5f))) : x + x * x2 * (-.166666667f + x2 * (.00833333333f + x2 * -.000198412698f)); return turn & 2 ? -y : y;
}
inline float sine(float a) { return quarterSine(a, 0); }
inline float cosine(float a) { return quarterSine(a, 1); }
}
