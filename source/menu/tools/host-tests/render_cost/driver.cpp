// The top screen's 3D objects, drawn and composed as the menu does it
// (render_model.h: the product's raster, shadow and object code through the
// transcribed gameCase.cpp / navObjectScene.cpp / ThemeTextures.cpp bodies),
// compiled for the ARM9 exactly as the ROM compiles its raster (devkitARM,
// -O2 -march=armv5te -mtune=arm946e-s, ARM state), for armsim.py to execute
// instruction by instruction. render_cost.py drives it with a command list.
#define STAGE_ROOM_FIXED 1   // gameCaseInteriorRaster.h: nothing here hands out memory
#include <cstddef>
#if defined(__arm__)
#include <cxxabi.h>
#include <new>
#endif
volatile int rasterPhase;                          // armsim watches writes here
#define RENDER_PHASE(n) (rasterPhase = (n))
#include "render_model.h"

enum Op {
    End, Fields,                                   // a: 1 or 2 de-band fields
    CaseInit, CaseSet, CaseTick, CaseTake, CaseBack, CaseChoose, CaseInput, CaseQuick, CasePrepare, CaseReady, CaseFrame,
    ObjInit, ObjSelect, ObjAttach, ObjEnter, ObjBack, ObjRelease, ObjMotion, ObjTick, Art, Digest,
};
struct Cmd { int op, a, b, c; };
static CaseSim theCase;
alignas(8) static unsigned char objStore[sizeof(ObjScene)];
static ObjScene *obj;
volatile uint32_t digest[4];                       // out: arena and screen hashes after the last command

// CaseSet fields: a = which, b = value
static void caseSet(int which, int v) {
    CaseSim &c = theCase;
    switch (which) {
    case 0: c.scale = v; break;   case 1: c.details = v; break;  case 2: c.zoom = v; break;
    case 3: c.contentsFlags = unsigned(v); break;                 case 4: c.fallbackReady = v; break;
    case 5: c.yaw = v; break;     case 6: c.automatic = v; break; case 7: c.wanted = v; break;
    case 8: c.motionAge = uint32_t(v); break;
    }
}
extern "C" __attribute__((used)) void run(const Cmd *cmds) {
    for (const Cmd *k = cmds; k->op != End; ++k) {
        switch (k->op) {
        case Art: makeArt(); break;
        case Fields: composeFields = k->a; break;
        case CaseInit: resetCase(); theCase = CaseSim{}; break;
        case CaseSet: caseSet(k->a, k->b); break;
        case CaseTick: for (int i = 0; i < k->a; ++i) theCase.tick(); break;
        case CaseTake: theCase.take(); break;
        case CaseBack: theCase.back(); break;
        case CaseChoose: theCase.choose(k->a); break;
        case CaseInput: theCase.input(k->a, k->b, k->c); break;
        case CaseQuick: theCase.beginQuick(k->a); break;
        case CasePrepare: theCase.prepareLaunch(); break;
        case CaseReady: theCase.launchReady(); break;
        case CaseFrame: caseFrame(theCase); break;
        case ObjInit: if (obj) obj->~ObjScene(); resetCase(); obj = new (objStore) ObjScene; break;
        case ObjSelect: obj->st->select(Kind(k->a), 1, sourceFor(Kind(k->a)), false); break;
        case ObjAttach: attach3(*obj->st); break;
        case ObjEnter: obj->st->commit(Action::Enter, obj->st->current().id); break;
        case ObjBack: obj->st->commit(Action::Back, 0); break;
        case ObjRelease: obj->st->release(); break;
        case ObjMotion: for (int i = 0; i < k->a; ++i) obj->st->tick(1, true); break;   // motion only, nothing painted
        case ObjTick: for (int i = 0; i < k->a; ++i) obj->tick(); break;                // navObjectTick: motion, paint, composite
        case Digest: {
            Hasher a; a.bytes(alpha, sizeof alpha); for (int i = 0; i < GameCaseRaster::Pixels; ++i) if (alpha[i]) a.word(frame[i]);
            Hasher s; s.bytes(screen.field[0], sizeof screen.field[0]);
            digest[0] = uint32_t(a.h); digest[1] = uint32_t(a.h >> 32); digest[2] = uint32_t(s.h); digest[3] = uint32_t(s.h >> 32);
        } break;
        }
    }
}
#if defined(__arm__)
// The bare ARM image has no C library. The ROM links newlib, whose memcpy and
// memset (Thumb) move 16 bytes a loop trip in word loads and stores; these do
// the same in ARM state, so the simulator meets the same kind of traffic.
#define STUB __attribute__((optimize("no-tree-loop-distribute-patterns"), noinline))
extern "C" STUB void *memset(void *d, int c, unsigned n) {
    unsigned char *p = (unsigned char *)d;
    while (n && (unsigned(uintptr_t(p)) & 3)) { *p++ = (unsigned char)c; --n; }
    unsigned w = (unsigned char)c; w |= w << 8; w |= w << 16;
    unsigned *q = (unsigned *)p;
    for (; n >= 16; n -= 16) { q[0] = w; q[1] = w; q[2] = w; q[3] = w; q += 4; }
    for (; n >= 4; n -= 4) *q++ = w;
    p = (unsigned char *)q;
    while (n--) *p++ = (unsigned char)c;
    return d;
}
extern "C" STUB void *memcpy(void *d, const void *s, unsigned n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    // newlib: bytes until both are word-aligned when they share a misalignment, then words
    if (n >= 16 && !((uintptr_t(p) ^ uintptr_t(q)) & 3)) while (uintptr_t(p) & 3) { *p++ = *q++; --n; }
    if (n >= 16 && !((uintptr_t(p) | uintptr_t(q)) & 3)) {
        unsigned *pw = (unsigned *)p; const unsigned *qw = (const unsigned *)q;
        for (; n >= 16; n -= 16) { pw[1] = qw[1]; pw[2] = qw[2]; pw[3] = qw[3]; pw[0] = qw[0]; pw += 4; qw += 4; }
        for (; n >= 4; n -= 4) *pw++ = *qw++;
        p = (unsigned char *)pw; q = (const unsigned char *)qw;
    }
    while (n--) *p++ = *q++;
    return d;
}
extern "C" STUB void *memmove(void *d, const void *s, unsigned n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    if (p < q) return memcpy(d, s, n);
    p += n; q += n; while (n--) *--p = *--q;
    return d;
}
extern "C" int memcmp(const void *a, const void *b, unsigned n) {
    const unsigned char *p = (const unsigned char *)a, *q = (const unsigned char *)b;
    for (; n; --n, ++p, ++q) if (*p != *q) return *p < *q ? -1 : 1;
    return 0;
}
extern "C" char *strchr(const char *s, int c) {
    for (;; ++s) { if (*s == (char)c) return (char *)s; if (!*s) return nullptr; }
}
// One thread, no exceptions: a guard is a flag. A bump heap for the rattle's
// planes and the object scene's state (1 MB, never reused: a run is short).
namespace __cxxabiv1 { extern "C" int __cxa_guard_acquire(__guard *g) { return !*(char *)g; }
                       extern "C" void __cxa_guard_release(__guard *g) { *(char *)g = 1; } }
alignas(8) static unsigned char heap[1 << 20]; static size_t heapUsed;
extern "C" void *malloc(size_t n) { n = (n + 7) & ~size_t(7); if (heapUsed + n > sizeof heap) return nullptr; void *p = heap + heapUsed; heapUsed += n; return p; }
extern "C" void free(void *) {}
void *operator new(size_t n) { return malloc(n); }
void operator delete(void *) noexcept {}
void operator delete(void *, size_t) noexcept {}
extern "C" void __cxa_pure_virtual() { for (;;) {} }
extern "C" void abort() { for (;;) {} }
extern "C" void _start() { for (;;) {} }
#endif
