// The folder face's cost on the ARM9, compiled as the ROM compiles the object
// code (devkitARM -O2 -march=armv5te -mtune=arm946e-s, ARM state) and run
// instruction by instruction in case_raster/armsim (ARM946E-S cycle model,
// cache-hit memory). nav_folder_face_test.py drives it. The functions below
// only hold the product's own objects: the refresh is NavFolderFace::Binding::
// refresh() and NavObject::State::updateIcon() exactly as navObjectScene.cpp
// calls them each tick, and the paint is NavObject::paint().
#include <cstddef>
#include <cstdint>
#include "nds_trig_host.h"
#include "navFolderFace.h"
using namespace NavObject;

static State st;
static NavFolderFace::Binding folderFace;
static Batch batch;
volatile int rasterPhase;   // armsim's phase hook; unused here
static int tsin(int a) { return sinLerp(a); }
static int tcos(int a) { return cosLerp(a); }
static const Trig trig{tsin, tcos};
static_assert(sizeof(NavFolderFace::Frame) == 16 && offsetof(NavFolderFace::Frame, epoch) == 8 &&
              offsetof(NavFolderFace::Frame, bitmap) == 12 && offsetof(NavFolderFace::Frame, flipX) == 14,
              "nav_folder_face_test.py writes Frame by hand");

// A folder with art on stage and settled, its face bound to slot 3, epoch 1.
extern "C" __attribute__((used)) void faceSetup(const uint8_t *bytes, const uint16_t *palette) {
    Source s; s.icon = bytes; s.iconPalette = palette;
    st.select(Kind::Folder, 7, s, false);
    for (int i = 0; i < 60; ++i) st.tick(1);
    folderFace.bind(7, 3, 1);
}
extern "C" __attribute__((used)) int faceRefresh(const NavFolderFace::Frame *f) { return folderFace.refresh(st, *f); }
extern "C" __attribute__((used)) void facePaint(uint16_t *px, uint8_t *al) { paint(st, batch, trig, px, al, Rect{0, 0, Width, Height}); }
extern "C" __attribute__((used)) uint32_t faceKey() { return st.paintKey(); }
extern "C" __attribute__((used)) int faceVisible() { return st.visible() ? 1 : 0; }

#if defined(__arm__)
#include <cxxabi.h>
// The bare image has no C library. Word-at-a-time when aligned, as newlib's
// own (which is faster still, with LDM/STM): the face copies 544 bytes twice
// and compares them once per new frame, and a byte loop would overstate that.
#define STUB __attribute__((optimize("no-tree-loop-distribute-patterns"), noinline))
extern "C" STUB void *memset(void *d, int c, unsigned n) {
    unsigned char *p = (unsigned char *)d;
    while (n && (uintptr_t(p) & 3)) { *p++ = (unsigned char)c; --n; }
    unsigned w = (unsigned char)c; w |= w << 8; w |= w << 16;
    unsigned *q = (unsigned *)p;
    for (; n >= 16; n -= 16) { q[0] = w; q[1] = w; q[2] = w; q[3] = w; q += 4; }
    p = (unsigned char *)q;
    while (n--) *p++ = (unsigned char)c;
    return d;
}
extern "C" STUB void *memcpy(void *d, const void *s, unsigned n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    if (!((uintptr_t(p) | uintptr_t(q)) & 3)) {
        unsigned *pw = (unsigned *)p; const unsigned *qw = (const unsigned *)q;
        for (; n >= 16; n -= 16) { pw[0] = qw[0]; pw[1] = qw[1]; pw[2] = qw[2]; pw[3] = qw[3]; pw += 4; qw += 4; }
        p = (unsigned char *)pw; q = (const unsigned char *)qw;
    }
    while (n--) *p++ = *q++;
    return d;
}
extern "C" STUB void *memmove(void *d, const void *s, unsigned n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    if (p < q) while (n--) *p++ = *q++;
    else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
extern "C" STUB int memcmp(const void *a, const void *b, unsigned n) {
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    if (!((uintptr_t(p) | uintptr_t(q)) & 3)) {
        const unsigned *pw = (const unsigned *)p, *qw = (const unsigned *)q;
        for (; n >= 4 && *pw == *qw; n -= 4) { ++pw; ++qw; }
        p = (const unsigned char *)pw; q = (const unsigned char *)qw;
    }
    for (; n; --n, ++p, ++q) if (*p != *q) return *p - *q;
    return 0;
}
namespace __cxxabiv1 { extern "C" int __cxa_guard_acquire(__guard *g) { return !*(char *)g; }
                       extern "C" void __cxa_guard_release(__guard *g) { *(char *)g = 1; } }
extern "C" void _start() { for (;;) {} }
#endif
