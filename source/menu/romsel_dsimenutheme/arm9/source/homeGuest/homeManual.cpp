#ifdef HOME_GUEST_HW
#include "homePage.h"
#include "homeManualBook.h"
#include "graphics/FontGraphic.h"
#include "graphics/graphics.h"
#include "common/twlmenusettings.h"
#include "common/homeGuestFixed.h"
#include "sound.h"
#include "settings/manualPalette.h"
#include <memory>
#include <new>

extern bool useTwlCfg;
namespace HomePage {
namespace {
using namespace HomeManual;

struct Reader {
    Book book;
    Decoder decoder;
    Picture document, bar;
    Info info;
    Fonts fonts;
    Screen &screen;
    explicit Reader(Screen &s): screen(s) {}
    std::unique_ptr<u8[]> ink;
    int current = 0, back = -1, offset = 0;
    static constexpr int Bar = 18, Page = 192 - Bar + 192;
    int bottom() const { return int(document.height) - Page; }
    static u16 filter(u16 pixel) {
        return 0x8000 | (colorTable ? colorTable[pixel & 0x7fff] : pixel);
    }
    void title() {
        u16 palette[8] = {0,0xdef7,0xc631,0xa108};
        int favourite = useTwlCfg ? __hg_fixed.twlSettings[0x44] : PersonalData->theme;
        if (favourite >= 16) favourite = 0;
        // The title's field is independent from the page's 256 colours.
        // The font draws into a temporary surface. Home's queued text stays intact.
        u8 *const original = FontGraphic::textBuf[1];
        const bool touched = FontGraphic::textTouched[1];
        memset(ink.get(), 0, 256 * 192);
        {
            FontGraphic::textBuf[1] = ink.get();
            const Fonts::Plain plain;
            fonts.small->print(ms().rtl() ? 252 : 4, 0, true, info.title,
                             ms().rtl() ? Alignment::right : Alignment::left, FontPalette::regular);
            FontGraphic::textBuf[1] = original;
            FontGraphic::textTouched[1] = touched;
        }
        alignas(4) u16 line[256];
        for (int y = 0; y < Bar; ++y) {
            for (int x = 0; x < 256; ++x) {
                const unsigned level = ink[y * 256 + x] & 3;
                const unsigned index = y < 16 ? bar.row(y)[x] : y - 12;
                line[x] = filter(level ? palette[level] : index == 4 ? palUserFont[favourite][1] :
                                 index == 5 ? palUserFont[favourite][0] : bar.palette[index]);
            }
            screen.row(true, y, line);
        }
    }
    // The page at `offset`. `by`: it stood that many lines higher up a moment ago. Then what is still seen is moved and only the
    // rest is drawn, or a held Down shows every other picture. Both screens downwards together, ahead of their light.
    void draw(int by = 0) {
        for (int part = 0; part < 6; ++part) {
            const bool top = !(part & 1);
            const int end = (part / 2 + 1) * 64, from = std::max(end - 64, top ? Bar : 0), page = offset + (top ? -Bar : 192 - Bar);
            const bool moved = by && abs(by) < end - from;
            if (moved) screen.slide(top, from, end, by);
            for (int y = moved && by > 0 ? end - by : from; y < (moved && by < 0 ? from - by : end); ++y)
                screen.row(top, y, document.row(page + y), document.palette);
        }
    }
    bool turn(int page) {
        if (page < 0 || page >= int(book.count) || !book.info(page, info) ||
            !decoder.read(book, book.pages[page].image, document)) return false;
        for (u16 &entry : document.palette) entry = filter(entry);
        current = page; offset = 0;
        return true;
    }
    bool run() {
        ink.reset(new (std::nothrow) u8[256 * 192]);
        if (!ink || !document.window(512) || !book.open("sd:/_nds/TWiLightMenu/manual.srldr", ms().getGuiLanguageString().c_str()) ||
            !decoder.read(book, book.bar, bar, true) || !turn(0) || !fonts.load(false, 0) || !screen.take(App::Manual)) return false;
        title(); draw(); screen.fade(true);
        int ahead = 0, drag = 0, initialX = 0, initialY = 0, previous = 0, velocity = 0;
        for (;;) {
            const auto event = read();
            if (event.reset) ahead = drag = velocity = 0;
            const unsigned down = event.down, held = event.held;
            int next = current, to = offset;
            if (down & KEY_START || ((down & KEY_B) && back < 0)) {
                snd().playBack(); screen.leave(); return true;
            }
            if (down & KEY_B) {
                next = back; back = -1;
            } else if (held & (KEY_LEFT | KEY_RIGHT)) {
                if (down & (KEY_LEFT | KEY_RIGHT) || ++ahead >= 25) {
                    next += held & KEY_LEFT ? -1 : 1;
                    ahead = 0;
                }
            } else ahead = 0;
            if (held & (KEY_UP | KEY_DOWN)) {
                to += held & KEY_UP ? -4 : 4;
                velocity = 0;
                if ((down & (KEY_UP | KEY_DOWN)) && (to < 0 || to > bottom())) snd().playWrong();
            } else if (held & KEY_TOUCH) {
                const int x = event.pen.px, y = event.pen.py;
                if (down & KEY_TOUCH) {
                    drag = 1; initialX = x; previous = initialY = y; velocity = 0;
                }
                if (drag && (abs(y - initialY) >= 10 || abs(x - initialX) >= 10)) drag = 2;
                if (drag == 2) { velocity = previous - y; to += velocity; previous = y; }
            } else if (drag) {
                if (drag == 1) {
                    const int target = info.target(initialX, initialY + offset + 192 - Bar);
                    if (target >= 0 && target != current) { back = current; next = target; }
                }
                drag = 0;
            } else if (velocity) { to += velocity; velocity = velocity * 8 / 9; }
            if (next != current) {
                if (next < 0 || next >= int(book.count)) { snd().playWrong(); continue; }
                if (down & KEY_B) snd().playBack(); else snd().playSwitch();
                screen.fade(false);
                if (!turn(next)) return false;
                title(); draw(); screen.fade(true);
                drag = velocity = 0;
            } else if (to != offset) {
                to = std::clamp(to, 0, bottom());
                if (to == offset) velocity = 0;
                else {
                    if (!decoder.show(document, to, Page)) return false;
                    const int by = to - offset;
                    offset = to; draw(by);
                }
            }
        }
    }
};
}
bool manual() {
    // Includes the 20 KiB dictionary, so this cannot live on the guest's
    // 32 KiB main stack. A failed allocation keeps SELECT and its game.
    static_assert(sizeof(Reader) <= 32 * 1024, "reader is in the page budget");
    Screen screen;
    if (!screen.reserve(HomePageRoom::Book)) return false;
    std::unique_ptr<Reader> reader(new (std::nothrow) Reader(screen));
    return reader && reader->run();
}
}
#endif
