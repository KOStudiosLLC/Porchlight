#pragma once
#include "homePageMusic.h"
#ifdef HOME_GUEST_HW
#include <nds.h>
#include "homePageRoom.h"

class FontGraphic;

namespace HomePage {
// The page borrows Home's two bitmap sprite surfaces, never a game's
// background registers. Input, audio, interrupts and sleep still belong to Home.
extern volatile bool visible;
// What a page shows over its pictures: a step in every vertical blank, and the lid.
struct Over { void (*blank)(); void (*lid)(bool shut); };
extern const Over *volatile over;
void blank();             // the vertical blank's part, from menuHome.cpp
bool black();             // both screens are dark
// What is on the screens gives its memory back before a page is read ("Your DSi"): dark() first, and Home holds that black while it goes.
// The page then comes out of it; when none came, light() brings Home's own picture back.
void dark();
void light();
enum class App { Manual, Settings };
struct Input { unsigned held, down, repeat; touchPosition pen; bool reset; };
Input sample(bool reset); // navInput.cpp, one pad and one pen for both programs
void tick();
Input read();
struct Screen {
    Screen() = default;
    Screen(const Screen &) = delete;
    ~Screen();
    bool reserve(unsigned bytes);
    bool take(App app, int track = 0);
    void reopen() { stayDark = true; }   // before leave(): Home is built anew, out of black
    // The page out of its paper and back into it, as the programs' (pagePaper.h). leave(): into Home's ground.
    void fade(bool in);
    void leave();
    // One row of indices into an opaque RGB555 palette. top = the upper screen.
    void row(bool top, unsigned y, const u8 *indices, const u16 *colours);
    void row(bool top, unsigned y, const u16 *pixels);
    // Lines from..end-1, all of one piece of 64, go up by `by` (down when negative); the `by` lines that come free are the caller's to draw.
    void slide(bool top, unsigned from, unsigned end, int by);
private:
    unsigned previous = 0;
    uint32_t conditions = 0;
    Music music;
    u16 *saved = nullptr;
    u16 table[2][512]{};
    void home(int part);
    void page(int part);
    u16 blend[2]{}, alpha[2]{}, first[2]{}, bright[2]{};
    u32 control[2]{};
    bool loan = false, art = false, folder = false, fine = false, open = false, stayDark = false;
};
// Settings and the manual are set in the chosen font, never in a theme's own.
// Home's is that one unless the theme brought letters; then it is read for the
// page. `later`: what the page still has to ask for. Without room, Home's.
struct Fonts {
    FontGraphic *small = nullptr, *large = nullptr;
    Fonts() { drop(); }
    Fonts(const Fonts &) = delete;
    ~Fonts() { drop(); }
    bool load(bool both, unsigned later);
    // While one of these stands, letters are set as those programs set them.
    struct Plain { Plain(); ~Plain(); };
private:
    bool own = false;
    void drop();
};
bool manual();
enum class Result { Failed, Back, Changed, System, SystemChanged, Updates, UpdatesChanged };
Result settings();
}
#endif
