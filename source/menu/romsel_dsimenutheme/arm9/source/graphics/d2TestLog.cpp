// Test builds only (make D2_LIMITS=1): the lowest free heap the menu reaches.
// Every allocator entry is wrapped at link time and the bytes in use are
// counted chunk by chunk, so the low mark is exact, not a sample. The count is
// checked against the allocator's own figure every 512 calls; the largest
// difference seen is kept beside the result so a wrong count shows.
// The test rig reads d2HeapLog from a saved state by its address in the elf.
#ifdef D2_LIMITS
#include <nds.h>
#include <malloc.h>
#include <reent.h>
#include <unistd.h>

extern "C" {
extern char *fake_heap_end;
void *__real__malloc_r(struct _reent *, size_t);
void __real__free_r(struct _reent *, void *);
void *__real__realloc_r(struct _reent *, void *, size_t);
void *__real__calloc_r(struct _reent *, size_t, size_t);
void *__real__memalign_r(struct _reent *, size_t, size_t);
// 0 mark "D2HP"; 1 lowest free bytes; 2 free bytes now; 3 counted calls; 4 largest difference from the
// allocator's own count; 5 checks made; 6 requests refused; 7 size of the first refused request.
volatile u32 d2HeapLog[8];
}

namespace {
int depth = 0;
bool started = false;
u32 total = 0, used = 0;

inline u32 chunk(void *p) { return p ? (reinterpret_cast<u32 *>(p)[-1] & ~3u) : 0; }
void start() {
    const struct mallinfo info = mallinfo();
    const uintptr_t top = reinterpret_cast<uintptr_t>(sbrk(0));
    total = u32(reinterpret_cast<uintptr_t>(fake_heap_end) - top) + u32(info.arena);
    used = u32(info.uordblks);
    d2HeapLog[0] = 0x50483244;
    d2HeapLog[1] = total - used;
    started = true;
}
void note() {
    const u32 free = total - used;
    d2HeapLog[2] = free;
    if (free < d2HeapLog[1]) d2HeapLog[1] = free;
    if ((++d2HeapLog[3] & 511) == 0) {
        const u32 real = u32(mallinfo().uordblks);
        const u32 off = real > used ? real - used : used - real;
        if (off > d2HeapLog[4]) d2HeapLog[4] = off;
        ++d2HeapLog[5];
    }
}
void refused(size_t bytes) { if (d2HeapLog[6]++ == 0) d2HeapLog[7] = u32(bytes); }
struct Level {
    bool top;
    Level() : top(depth++ == 0) { if (top && !started) { ++depth; start(); --depth; } }
    ~Level() { --depth; }
};
}

extern "C" {
void *__wrap__malloc_r(struct _reent *r, size_t bytes) {
    Level level;
    void *p = __real__malloc_r(r, bytes);
    if (level.top) { if (p) { used += chunk(p); note(); } else refused(bytes); }
    return p;
}
void __wrap__free_r(struct _reent *r, void *p) {
    Level level;
    if (level.top && p) { used -= chunk(p); note(); }
    __real__free_r(r, p);
}
void *__wrap__realloc_r(struct _reent *r, void *old, size_t bytes) {
    Level level;
    const u32 before = chunk(old);
    void *p = __real__realloc_r(r, old, bytes);
    if (level.top) {
        if (p) { used += chunk(p) - before; note(); }
        else if (bytes == 0) { used -= before; note(); }
        else refused(bytes);
    }
    return p;
}
void *__wrap__calloc_r(struct _reent *r, size_t count, size_t size) {
    Level level;
    void *p = __real__calloc_r(r, count, size);
    if (level.top) { if (p) { used += chunk(p); note(); } else refused(count * size); }
    return p;
}
void *__wrap__memalign_r(struct _reent *r, size_t align, size_t bytes) {
    Level level;
    void *p = __real__memalign_r(r, align, bytes);
    if (level.top) { if (p) { used += chunk(p); note(); } else refused(bytes); }
    return p;
}
}
#endif
