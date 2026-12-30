#include "homeClosed.h"
#ifdef HOME_GUEST_HW
#include <nds.h>
#include "menuHome.h"
namespace HomeClosed {
unsigned char *volatile base;
unsigned capacity;

void open() {
    if (active()) return;
    u32 bytes = 0;
    auto *const room = static_cast<unsigned char *>(homeMenuClosedRoom(&bytes));
    if (!room || bytes < Minimum) return;
    capacity = bytes;
    asm volatile("" ::: "memory");
    base = room;
}
}
#endif
