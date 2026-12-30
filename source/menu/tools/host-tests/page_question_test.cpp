// page_question_test.cpp: a key pressed before a question was wholly seen never answers it.
//
// page_question_test.py puts in front of this: input_wiring_test.cpp's stand-ins and navInput.cpp's OWN functions (its glue), the pad read
// through the real hgService.c with its list of what was pressed on the picture of Home's page (homeGuestAbi.h section 6f). Every question,
// sheet and notice opens through the real NavDialogInput. A blank at a time: the loader's sample, Home's vertical blank, then the row's loop.
extern "C" {
unsigned REG_IME = 1; volatile u32 __hg_vblank_count; void *hostKeys;
void hgServiceInit(const HomeGuestBoot *boot); void hgVBlankIsr(void); void hgServicePageOver(void); struct { unsigned char personalData[0x70]; } __hg_fixed;
static HomeGuestBoot boot; const HomeGuestBoot *hgBoot(void) { return &boot; }
}
static HomeGuestKeys pad;
static void blank(unsigned held) { pad.seq += 2; pad.samples++; pad.held = (uint16_t)held; hgVBlankIsr(); ++vblankCount; navInputVBlank(); }

// The player presses `first` and then `then` again and again, a press every `beat` blanks, from the picture's first blank until the question
// stands: what they press after that they press at the question. The picture stands `still` blanks, the loop makes a pass every `pass` blanks,
// the sheet flies in for `fly`. Says how the question was answered (0: not at all) by the presses of before.
struct Seen { bool opened, stood; unsigned answer, fresh; };
static Seen hurry(unsigned first, unsigned then, int still, int beat, int pass, int fly, unsigned context) {
    freshState();
    memset(&boot, 0, sizeof boot); memset(&pad, 0, sizeof pad);
    hostKeys = &pad; pad.samples = 7; pad.seq = 2;
    boot.abiMinor = 9; boot.flags = HGA_BOOT_PAGE; boot.pageKeys[0] = 1;
    hgServiceInit(&boot);
    navArbiterOwn(NavArb::CtxRecent); navArbiterConditions(NavArb::FReadOnly | NavArb::FLibrary);
    navKeyCatcherViewBuilding(); navKeyCatcherViewReady(); navInputEnable(true);
    Seen s{}; int t = 0, landsAt = 0; bool late;
    auto player = [&] { const int n = t / beat, in = t % beat; return in < beat / 2 ? n ? then : first : 0u; };
    for (; t < 900 && !s.opened; ++t) {
        if (t == still) hgServicePageOver();
        blank(player());
        if (t % pass) continue;
        while (navInputPoll(nullptr)) {}
        const unsigned key = navKeyCatcherTake(late);
        if (key & (KEY_A | KEY_X)) { navKeyCatcherSuspend(); s.opened = true; landsAt = t + fly; }
    }
    if (!s.opened) return s;
    NavDialogInput input(context);
    for (; t < landsAt; ++t) { blank(player()); if (t % pass == 0 && !s.answer) s.answer = input.take(); }
    input.shown(); s.stood = true;
    const unsigned held = t % beat ? player() : 0;              // still down as the question stands: held on for a while, then let go
    for (int n = 0; n < 300; ++n, ++t) { blank(n < 12 ? held : 0); if (t % pass == 0) { const unsigned a = input.take(); if (!s.answer) s.answer = a; } }
    for (int n = 0; n < 12 && !s.fresh; ++n) { blank(n < 4 ? then : 0); s.fresh = input.take(); }
    return s;
}
int main() {
    unsigned runs = 0, answered = 0, dead = 0, shut = 0;
    for (unsigned first : {KEY_RIGHT, KEY_X}) for (int still : {20, 40, 60, 90, 150}) for (int beat : {6, 8, 10, 12, 15}) for (int pass : {1, 2, 3}) for (int fly : {2, 18, 30}) {
        const Seen s = hurry(first, KEY_A, still, beat, pass, fly, NavArb::CtxDialog);
        ++runs;
        if (!s.opened || !s.stood) { ++shut; continue; }
        answered += s.answer == NavArb::ActDialogOk;
        dead += s.fresh != NavArb::ActDialogOk;
    }
    expect(!shut, "OPEN", "the presses on the picture open the question: " + std::to_string(shut) + " of " + std::to_string(runs) + " did not");
    expect(!answered, "UNSEEN", "said yes to by a press of before it stood: " + std::to_string(answered) + " of " + std::to_string(runs));
    expect(!dead, "FRESH", "a press at the question that stands is its answer: " + std::to_string(dead) + " of " + std::to_string(runs) + " were not");
    std::printf("SUMMARY: %u runs, %u failures\n", runs, failures);
    return failures != 0;
}
