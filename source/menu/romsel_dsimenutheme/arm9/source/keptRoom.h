// Large arrays that are kept for good. In the menu they lie in the working memory, taken once before main() (a
// constructor of the file that defines them), zeroed, on whole 32-byte lines (DMA), never given back. The working
// memory begins right behind the program's own arrays, so this costs no room; it frees the narrow part below
// 0x02380000 that the linker holds the program to. It cannot fail where the fixed array would have fitted: it is the
// same memory, taken first. In Home, whose working memory is the short one, and in the host tests they stay fixed.
//   header:      extern Thing KEPT(name)[41];
//   definition:  Thing KEPT(name)[41] KEPT_ROOM(Thing[41]);
// Name, type and sizeof are the array's own either way. Not for use by another file's constructor.
#pragma once
#if defined(__arm__) && !defined(HOME_GUEST)
#include <cstdlib>
#include <cstring>
#include <type_traits>
template <class Array> Array &keptRoom() {
	static_assert(std::is_trivial<std::remove_all_extents_t<Array>>::value, "zeroed bytes must be a valid start");
	constexpr size_t bytes = (sizeof(Array) + 31) & ~size_t(31);
	void *room = aligned_alloc(32, bytes);
	if (!room) abort();
	memset(room, 0, bytes);
	return *static_cast<Array *>(room);
}
#define KEPT(name) (&name)
#define KEPT_ROOM(...) = keptRoom<__VA_ARGS__>()
#else
#define KEPT(name) name
#define KEPT_ROOM(...)
#endif
