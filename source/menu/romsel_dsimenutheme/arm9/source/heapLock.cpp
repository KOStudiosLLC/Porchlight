#include <nds.h>

struct _reent;

namespace {
unsigned depth = 0;
int savedInterruptState = 0;
}

// This menu uploads icon textures from VBlank; libnds can allocate/free CPU
// memory during those uploads. The bundled newlib's default lock hooks are
// no-ops, so an interrupt could otherwise re-enter a half-mutated free list.
// Protect only allocator operations, preserving the caller's interrupt state.
// Newlib may acquire the lock recursively (e.g. realloc), so an inner unlock
// must never re-enable interrupts while the outer allocation is still active.
extern "C" void __malloc_lock(_reent *) {
    const int previous = enterCriticalSection();
    if (depth++ == 0) savedInterruptState = previous;
}

extern "C" void __malloc_unlock(_reent *) {
    if (--depth == 0) leaveCriticalSection(savedInterruptState);
}
