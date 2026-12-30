#pragma once
// A Close that stays in Home. Only homeEndingStays (or a failed Switch after
// giving up the game) can claim this space. It never joins malloc's list.
// Offsets are relative to the loan. The restart and handover own its first
// 12 KiB. Pages never move, even when the manual or a start is cancelled.
namespace HomeClosed {
#ifdef HOME_GUEST_HW
extern unsigned char *volatile base;
extern unsigned capacity;
void open();
inline bool active() { return base != nullptr; }
template<unsigned StartKiB, unsigned EndKiB> struct Place {
    static_assert(EndKiB > StartKiB, "empty drawing store");
    static constexpr unsigned offset = StartKiB * 1024u;
    static constexpr unsigned bytes = (EndKiB - StartKiB) * 1024u;
    template<class T = unsigned char, unsigned Count = 1> static T *get() {
        static_assert(Count <= bytes / sizeof(T) && alignof(T) <= 32, "closed-game drawing store overflow");
        return base && capacity >= offset + bytes ? reinterpret_cast<T *>(base + offset) : nullptr;
    }
};
// Leave the low handover area alone. The first page is linked at 0x0200C000.
using Page = Place<44, 188>;
using Folder = Place<188, 542>;
constexpr unsigned Minimum = Folder::offset + Folder::bytes;
#else
inline void open() {}
constexpr bool active() { return false; }
#endif
}
