// THE FIRST PROCESSOR COMES FIRST AT THE MAIN MEMORY, for as long as one of these lives: a row, a block, never longer. Most games give that memory to the second
// processor (04000204 bit 15), and in Home the loader's program runs there and reads the next game: a whole picture out of main memory then took ten refreshes instead
// of a quarter of one. Interrupts are off meanwhile and the word is put back as it was, so nobody else ever sees it changed.
#pragma once
#include <nds.h>
struct MemoryFirst {
#ifdef HOME_GUEST_HW
    const u32 ime; const u16 was;
    static vu16 &word() { return *reinterpret_cast<vu16 *>(0x04000204); }
    MemoryFirst() : ime(REG_IME), was((REG_IME = 0, word())) { word() = was & 0x7FFF; }
    ~MemoryFirst() { word() = was; REG_IME = ime; }
#else
    MemoryFirst() {}
    ~MemoryFirst() {}
#endif
    MemoryFirst(const MemoryFirst &) = delete; MemoryFirst &operator=(const MemoryFirst &) = delete;
};
