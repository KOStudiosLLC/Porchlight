// pack GAMECODE|- PAGE MAXBYTES W H < rgb24 > page : one page of a manual, packed (manualPack.h). As good as fits into MAXBYTES, never better than is of use.
// pack -u L < page > rgb24 : level L of a page, back as the reader gets it, with its own unpacker.
#include "manualPack.h"
// clang++ -std=c++17 -O2 -I romsel_dsimenutheme/arm9/source tools/manual-assets/pack.cpp -o pack
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <string>
#include <vector>
using namespace std; namespace M = ManualPack; typedef vector<uint8_t> Bytes;
[[noreturn]] static void bad(const char *t) { fprintf(stderr, "pack: %s\n", t); exit(1); }
struct Pic { int w, h; vector<float> d; };                         // three lights a dot, 0..255
static double sinc(double x) { if (fabs(x) < 1e-9) return 1; x *= M_PI; return sin(x) / x; }
static Pic smaller(const Pic &a, int w, int h) {                   // Lanczos, as the old pages were made
    const auto one = [](const vector<float> &s, int n, int m, int lines, vector<float> &o) {   // n -> m along the first way, result turned
        o.assign(size_t(m) * lines * 3, 0); const double k = double(n) / m, r = 3 * max(1.0, k);
        for (int x = 0; x < m; ++x) {
            const double c = (x + .5) * k; const int a = max(0, int(c - r + .5)), b = min(n, int(c + r + .5)); vector<double> g(b - a); double t = 0;
            for (int i = a; i < b; ++i) { const double u = (i + .5 - c) / max(1.0, k); t += g[i - a] = fabs(u) < 3 ? sinc(u) * sinc(u / 3) : 0; }
            for (int l = 0; l < lines; ++l) for (int c3 = 0; c3 < 3; ++c3) { double v = 0; for (int i = a; i < b; ++i) v += g[i - a] * s[(size_t(l) * n + i) * 3 + c3]; o[(size_t(x) * lines + l) * 3 + c3] = float(min(255., max(0., v / t))); }
        }
    };
    if (w == a.w && h == a.h) return a;
    vector<float> t, u; one(a.d, a.w, w, a.h, t); one(t, a.h, h, w, u); return {w, h, u};
}
struct Tile { int l = 0; bool white = true, colour = false; vector<float> f; Bytes raw; };       // 64 blocks x 3 x 64 frequencies; of sizes 3 and 2 the dots as they are
static float C[8][8];
static void forward(const float *in, float *out) {
    float t[64]; for (int y = 0; y < 8; ++y) for (int u = 0; u < 8; ++u) { float v = 0; for (int x = 0; x < 8; ++x) v += in[y * 8 + x] * C[u][x]; t[y * 8 + u] = v; }
    for (int u = 0; u < 8; ++u) for (int v = 0; v < 8; ++v) { float s = 0; for (int y = 0; y < 8; ++y) s += t[y * 8 + u] * C[v][y]; out[v * 8 + u] = s; }
}
// A light at its end is aimed past it: the reader cuts it off there, and the error of the packing with it. Without this the white around letters has coloured specks (7 to 10 of 100 white dots a step off; with it 1 to 2, and 2 of 100 bytes more).
constexpr float Over = 16;
// All of the last step is white and all of the first black to the reader: a ground with some dots at 250 and some at 252 is as even as one of 255.
// The reader cuts every light down to one of 32 steps. One that lies at the edge of its step is aimed at least this far inside it: else a small error of the packing tips a whole block of an even tint into the next step, and pale grounds come out in patches.
constexpr float Off = 3;
static vector<Tile> cut(const Pic &full) {
    vector<Tile> T;
    for (int l = 3; l >= 0; --l) {
        const Pic p = smaller(full, M::dimension(full.w, l), M::dimension(full.h, l));
        for (int ty = 0; ty < (p.h + 63) / 64; ++ty) for (int tx = 0; tx < (p.w + 63) / 64; ++tx) {
            Tile t; t.l = l; vector<float> a(3 * 4096); float far = 0;
            for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) {
                const int px = min(tx * 64 + x, p.w - 1), py = min(ty * 64 + y, p.h - 1); const float *q = &p.d[(size_t(py) * p.w + px) * 3];     // beyond the edge the edge goes on: nobody sees it and it packs well
                if (q[0] < 248 || q[1] < 248 || q[2] < 248) t.white = false;
                float e[3]; for (int k = 0; k < 3; ++k) { const int i = min(255, int(q[k] + .5f)) >> 3; e[k] = i == 31 ? max(q[k], 252.f) + Over : !i ? min(q[k], 3.f) - Over : min(max(q[k], i * 8 + Off), i * 8 + 8 - Off); }
                a[y * 64 + x] = (e[0] + 2 * e[1] + e[2]) / 4 - 128; a[4096 + y * 64 + x] = (e[0] - e[2]) / 2; a[8192 + y * 64 + x] = (2 * e[1] - e[0] - e[2]) / 4;
                far = max({far, fabsf(a[4096 + y * 64 + x]), fabsf(a[8192 + y * 64 + x])});
            }
            if (l > 1) {
                for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { const float *q = &p.d[(size_t(min(ty * 64 + y, p.h - 1)) * p.w + min(tx * 64 + x, p.w - 1)) * 3]; int v = 0x8000; for (int k = 0; k < 3; ++k) v |= min(255, int(q[k] + .5f)) >> 3 << k * 5; t.raw.push_back(uint8_t(v)); t.raw.push_back(uint8_t(v >> 8)); }
                T.push_back(std::move(t)); continue;
            }
            t.colour = far > 5; for (int b = 0; b < 128 && !t.colour; ++b) { float m = 0; for (int i = 0; i < 64; ++i) m += a[4096 + b / 64 * 4096 + (b % 64 / 8 * 8 + i / 8) * 64 + b % 8 * 8 + i % 8]; t.colour = fabsf(m) > 64 * 1.9f; }      // a ground one step beside grey is not grey: a whole tile of it would be seen beside one that has colour
            if (!t.white) { t.f.resize(64 * 192); for (int b = 0; b < 64; ++b) for (int c = 0; c < 3; ++c) { float in[64]; for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) in[y * 8 + x] = a[c * 4096 + (b / 8 * 8 + y) * 64 + b % 8 * 8 + x]; forward(in, &t.f[(b * 3 + c) * 64]); } }
            T.push_back(std::move(t));
        }
    }
    return T;
}
static const int Light[64] = {16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99};
static void lengths(const vector<uint32_t> &n, uint8_t *len) {      // Huffman, none longer than Bits
    vector<uint32_t> w = n; const int many = int(n.size());
    for (;;) {
        typedef pair<uint64_t, int> E; priority_queue<E, vector<E>, greater<E>> q; vector<int> up(many * 2, -1); int next = many, used = 0;
        for (int i = 0; i < many; ++i) if (w[i]) { q.push({w[i], i}); ++used; }
        fill(len, len + many, 0); if (!used) return; if (used == 1) { for (int i = 0; i < many; ++i) if (w[i]) len[i] = 1; return; }
        while (q.size() > 1) { E a = q.top(); q.pop(); E b = q.top(); q.pop(); up[a.second] = up[b.second] = next; q.push({a.first + b.first, next++}); }
        int most = 0; for (int i = 0; i < many; ++i) if (w[i]) { int d = 0; for (int k = i; up[k] >= 0; k = up[k]) ++d; len[i] = uint8_t(min(d, 255)); most = max(most, d); }
        if (most <= M::Bits) return; for (auto &x : w) if (x) x = x / 2 + 1;
    }
}
static int size(int v) { v = abs(v); int s = 0; while (v) { ++s; v >>= 1; } return s; }
static int large = 0;                                             // the longest tile of the page packed last
static Bytes pack(const vector<Tile> &T, int w, int h, const char *id, int page, double scale) {
    large = 0;
    static const double Of[2] = {1, .55};             // the smaller the picture the more of its dots one looks at
    uint8_t Q[2][2][64]; for (int m = 0; m < 2; ++m) for (int i = 0; i < 64; ++i) { const int p = M::Zig[i]; const double k = max(.16, scale * Of[m]); Q[m][0][i] = uint8_t(min(255., max(1., round(Light[p] * k))));
        const int f = max(p >> 3, p & 7); Q[m][1][i] = uint8_t(min(255., max(1., round((12 + 9 * f) * k)))); }
    vector<uint32_t> n[4]; uint8_t len[4][256] = {}; uint32_t code[4][256] = {}; for (int k = 0; k < 4; ++k) n[k].assign(k & 1 ? 256 : 16, 0);
    const size_t P = M::part(w, h), N = size_t(M::tiles(w, h)), R = T.size() - N; Bytes out(M::First);
    for (size_t i = 0; i < R; ++i) out.insert(out.end(), T[i].raw.begin(), T[i].raw.end()); if (out.size() != P) bad("the unpacked sizes do not add up"); out.resize(P + M::Places + (N + 1) * 4);
    for (int round_ = 0; round_ < 2; ++round_) {
        if (round_) for (int k = 0; k < 4; ++k) { lengths(n[k], len[k]); uint32_t next = 0; for (int l = 1; l <= M::Bits; ++l) for (size_t s = 0; s < n[k].size(); ++s) if (len[k][s] == l) { code[k][s] = next >> (M::Bits - l); next += 1u << (M::Bits - l); } }
        for (size_t i = 0; i < N; ++i) {
            if (round_) { const uint32_t at = uint32_t(out.size()); for (int b = 0; b < 4; ++b) out[P + M::Places + i * 4 + b] = uint8_t(at >> b * 8); }
            const Tile &t = T[R + i]; if (t.white) continue;
            uint64_t acc = 0; int have = 0; const auto put = [&](uint32_t v, int b) { if (!round_ || !b) return; acc = acc << b | (v & ((1u << b) - 1)); have += b; while (have >= 8) { out.push_back(uint8_t(acc >> (have - 8))); have -= 8; } };
            const auto sym = [&](int k, int s) { if (!round_) ++n[k][s]; else put(code[k][s], len[k][s]); };
            const auto val = [&](int v, int s) { put(uint32_t(v > 0 ? v : v + (1 << s) - 1), s); };
            put(t.colour, 1); int last[3] = {};
            for (int b = 0; b < 64; ++b) for (int c = 0; c < (t.colour ? 3 : 1); ++c) {
                const float *f = &t.f[(b * 3 + c) * 64]; const uint8_t *q = Q[t.l][c > 0]; const int kd = c ? 2 : 0, ka = kd + 1;
                const int d = int(lroundf(f[0] / q[0])), s = size(d - last[c]); sym(kd, s); val(d - last[c], s); last[c] = d; int run = 0;
                for (int i2 = 1; i2 < 64; ++i2) {
                    const float r = f[M::Zig[i2]] / q[i2]; int v = int(fabsf(r) + .40f); v = min(v, 1023); if (r < 0) v = -v;
                    if (!v) { ++run; continue; } while (run > 15) { sym(ka, 0xF0); run -= 16; } const int z = size(v); sym(ka, run << 4 | z); val(v, z); run = 0;
                }
                if (run) sym(ka, 0);
            }
            if (have) put(0, 8 - have);
            if (round_) large = max(large, int(out.size() - M::u32(&out[P + M::Places + i * 4])));
        }
    }
    const uint32_t end = uint32_t(out.size()); uint8_t *o = out.data(); const auto p32 = [&](size_t at, uint32_t v) { for (int b = 0; b < 4; ++b) o[at + b] = uint8_t(v >> b * 8); };
    memcpy(o, "TWMT", 4); o[4] = 3; o[5] = uint8_t(page); memcpy(o + 8, id, 4); o[12] = uint8_t(w); o[13] = uint8_t(w >> 8); o[14] = uint8_t(h); o[15] = uint8_t(h >> 8); p32(16, end); p32(20, uint32_t(P)); p32(24, uint32_t(N)); p32(P + M::Places + N * 4, end);
    memcpy(o + P, Q[1], 128); memcpy(o + P + 128, Q[0], 128); uint8_t *l = o + P + 256; for (int k = 0; k < 4; ++k) { const int many = k & 1 ? 256 : 16; for (int s = 0; s < many; s += 2) *l++ = uint8_t(len[k][s] | len[k][s + 1] << 4); }
    return out;
}
int main(int argc, char **argv) {
    if (argc == 3 && string(argv[1]) == "-u") {
        Bytes f; for (int c; (c = getchar()) != EOF;) f.push_back(uint8_t(c)); if (f.size() < size_t(M::First) || memcmp(&f[0], "TWMT\3", 5) || M::u32(&f[16]) != f.size()) bad("not a packed page");
        const int w = f[12] | f[13] << 8, h = f[14] | f[15] << 8, l = atoi(argv[2]), lw = M::dimension(w, l), lh = M::dimension(h, l); const uint32_t P = M::part(w, h); static M::Tables t; if (M::u32(&f[20]) != P || P + M::Places + (M::tiles(w, h) + 1) * 4 > f.size() || !M::tables(t, &f[P])) bad("broken tables");
        Bytes o(size_t(lw) * lh * 3); static uint16_t d[4096];
        for (int y = 0; y < M::across(h, l); ++y) for (int x = 0; x < M::across(w, l); ++x) {
            if (l > 1) memcpy(d, &f[M::raw(w, h, l, x, y)], M::Bytes);
            else { const int n = M::at(w, h, l, x, y); const uint32_t a = M::u32(&f[P + M::Places + n * 4]), b = M::u32(&f[P + M::Places + n * 4 + 4]); if (a > b || b > f.size() || !M::unpack(t, l, &f[0] + a, int(b - a), d)) bad("broken tile"); }
            for (int r = 0; r < 64 && y * 64 + r < lh; ++r) for (int c = 0; c < 64 && x * 64 + c < lw; ++c) for (int k = 0; k < 3; ++k) { const int v = d[r * 64 + c] >> k * 5 & 31; o[(size_t(y * 64 + r) * lw + x * 64 + c) * 3 + k] = uint8_t(v << 3 | v >> 2); }
        }
        fwrite(&o[0], 1, o.size(), stdout); return 0;
    }
    if (argc != 6 && argc != 7) bad("GAMECODE|- PAGE MAXBYTES W H [COARSENESS] < rgb24");
    const int page = atoi(argv[2]), most = atoi(argv[3]), w = atoi(argv[4]), h = atoi(argv[5]); char id[5] = {}; if (strcmp(argv[1], "-")) { if (strlen(argv[1]) != 4) bad("a game code has four letters"); memcpy(id, argv[1], 4); }
    if (page < 0 || page > 255 || w < 1 || h < 1 || w > 1024 || h > 1024) bad("size or page number"); for (int k = 0; k < 8; ++k) for (int x = 0; x < 8; ++x) C[k][x] = float((k ? .5 : sqrt(.125)) * cos((2 * x + 1) * k * M_PI / 16));
    Bytes in(size_t(w) * h * 3); if (fread(&in[0], 1, in.size(), stdin) != in.size()) bad("too few dots"); const vector<Tile> T = cut({w, h, vector<float>(in.begin(), in.end())});
    double lo = argc == 7 ? atof(argv[6]) : 1, hi = 12; const auto fits = [&](const Bytes &b) { return int(b.size()) <= most && large <= M::Most; };
    Bytes best = pack(T, w, h, id, page, lo);                       // 1: nothing of it is seen on the screen (work/size)
    if (!fits(best)) { best = pack(T, w, h, id, page, hi); if (!fits(best)) bad("does not fit"); for (int i = 0; i < 9; ++i) { const double m = sqrt(lo * hi); Bytes b = pack(T, w, h, id, page, m); if (fits(b)) { hi = m; best = std::move(b); } else lo = m; } } else hi = lo;
    fprintf(stderr, "%d bytes, coarseness %.2f\n", int(best.size()), hi); fwrite(&best[0], 1, best.size(), stdout);
}
