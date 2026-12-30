// Guest Home: C++ allocation over the guest heap (hgHeap.c).
//
// malloc() fails soft: it returns NULL, the heap counts the refusal, and the
// caller degrades. `operator new` has no NULL to return (the menu is built
// without exceptions), and libstdc++'s default would reach abort() anyway; here
// it leaves Home cleanly instead, with the size in the report: the game
// resumes, nothing is corrupted. nothrow new returns NULL like malloc.
#include <cstddef>
#include <cstdlib>
#include <new>
#include "homeGuestRuntime.h"

extern "C" uint32_t __hg_alloc_fail_caller;

namespace {
[[noreturn]] void hgNoMemory(std::size_t size, void *caller)
{
	__hg_alloc_fail_caller = (uint32_t)(uintptr_t)caller;
	hgExit(HG_FAULT_NO_MEMORY, (uint32_t)size);
}

// Kept back from everyone who can do without (malloc, nothrow new): a request that cannot be refused gets it
// before Home gives up. Taken again at the next opening.
void *s_spare;

__attribute__((noinline)) void *hgAllocOrLeave(std::size_t size, void *caller)      // (one for both forms of new: it stays in memory)
{
	void *p = std::malloc(size ? size : 1);
	if (!p && hgMemoryWanted && hgMemoryWanted())
		p = std::malloc(size ? size : 1);
	if (!p && s_spare) {
		std::free(s_spare);
		s_spare = nullptr;
		p = std::malloc(size ? size : 1);
	}
	if (!p)
		hgNoMemory(size, caller);
	return p;
}
} // namespace

extern "C" void hgSpareMemory(void)
{
	static bool had;
	if (!s_spare && !(s_spare = std::malloc(96 * 1024)) && hgMemoryWanted && hgMemoryWanted())
		s_spare = std::malloc(96 * 1024);
	if (!s_spare && had)
		hgAsideWorn = true;      // it was needed, and there is no such piece any more: the next refusal would end Home in the middle of something
	had |= s_spare != nullptr;   // (a new Home that never had one is not made better by another new one)
}
// For what would not come at all without it; taken again as above.
extern "C" void hgSpareGive(void)
{
	std::free(s_spare);
	s_spare = nullptr;
}

__attribute__((noinline)) void *operator new(std::size_t size) { return hgAllocOrLeave(size, __builtin_return_address(0)); }
__attribute__((noinline)) void *operator new[](std::size_t size) { return hgAllocOrLeave(size, __builtin_return_address(0)); }
// nothrow new fails soft; the report still names the caller of the last refusal.
namespace {
inline __attribute__((always_inline)) void *hgAllocOrNull(std::size_t size, void *caller)
{
	void *p = std::malloc(size ? size : 1);
	if (!p)
		__hg_alloc_fail_caller = (uint32_t)(uintptr_t)caller;
	return p;
}
} // namespace
__attribute__((noinline)) void *operator new(std::size_t size, const std::nothrow_t &) noexcept
{
	return hgAllocOrNull(size, __builtin_return_address(0));
}
__attribute__((noinline)) void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
	return hgAllocOrNull(size, __builtin_return_address(0));
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete[](void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t) noexcept { std::free(p); }
void operator delete(void *p, const std::nothrow_t &) noexcept { std::free(p); }
void operator delete[](void *p, const std::nothrow_t &) noexcept { std::free(p); }
