// Close a waiting game from the ordinary row. The selection has already
// been verified and the write accepted. This scene has no storage authority.
// *.twl.*: only a DSi has other games waiting, and calico's linker script puts this file into the memory only a DSi has. A DS's has no room for it.
#if QUICK_SWAP && !defined(HOME_GUEST)
#include "navEnding.h"
#include "navPull.h"
#include "navTrig.h"
#include "gameCase.h"
#include "gameCaseDrawn.h"
#include "navGameKey.h"
#include "navObjectScene.h"
#include "graphics/ThemeTextures.h"
#include "sound.h"
#include <memory>
#include <malloc.h>
extern volatile u32 vblankCount;
extern void bgOperations(bool);
extern bool boxArtLoaded;
namespace {
using namespace NavEnding;
using Film = Show<NavTrig>;
struct Projector {
    Stage stage;
    NavPull::Slot mouth;
    NavPull::Net net;
    NavTrig trig;
    Film film;
    Thread worker;
    alignas(8) u8 stack[12288];
    Projector(GameCaseStage at) :
        film{trig, *at.scene, at.pixels, at.alpha, malloc, free, Kind::Close, Art{}} {}
    ~Projector() { film.dropAll(); }
    static int paint(void *p) { static_cast<Film *>(p)->work(); return 0; }
    void frame(int f, int height) {
        const Sent s = NavPull::close(film, stage, &net, mouth, trig, f, height, true);
        if (s.x0 < s.x1 && s.y0 < s.y1) tex().stageSend(s.x0,s.y0,s.x1,s.y1);
    }
    bool play() {
        if (!tex().stageOpen(stage.screen, stage.back, stage.rest)) return false;
        film.takePhoto(One, {(128 - Stage::Left) * 256, (88 - Stage::Top) * 256, One});
        if (film.shot[Film::Photo].state != 1) return false;
        net.breeze = vblankCount;
        net.take(film.shot[Film::Photo]);
        stage.begin();
        snd().closeBank();
        threadPrepare(&worker, paint, &film, stack + sizeof(stack), MAIN_THREAD_PRIO - 1);
        threadAttachLocalStorage(&worker, nullptr); threadStart(&worker);
        for (int up = 0; up < NavPull::High; up += 8) {
            frame(0, up); bgOperations(true);
        }
        int heard = 0, f = 1, turns = 0;
        bool landed = false;
        for (int passes = 0; passes < 450; ++passes) {
            const u32 start = vblankCount;
            const int beat = turns % 10;
            frame(f == P::Pushed ? f - std::min(beat, 10 - beat) : f, NavPull::High);
            for (const Cue &cue : cuesOf(Kind::Close)) if (cue.frame > heard && cue.frame <= f) {
                if (cue.sound >= 21) snd().playThing(cue.sound - 21);
                else snd().playSwap(10 + cue.sound - 14);
            }
            heard = f; film.now = f; film.tidy(f);
            bgOperations(true);
            if (f == P::Still) { landed = true; break; }
            const int limit = film.limit();
            if (limit < 0) break;
            if (f == P::Pushed && (beat || limit < P::Spits)) { ++turns; continue; }
            const int next = f + std::clamp(int(vblankCount - start), 1, 3);
            f = std::min({next,limit,f < P::Pushed ? int(P::Pushed) : int(P::Still)});
        }
        film.stop = true; threadJoin(&worker);
        return landed;
    }
};
}
void menuPrintClose(int slot) {
    using namespace NavEnding;
    const auto stage = gameCaseStageTake();
    std::unique_ptr<Projector> p(new (std::nothrow) Projector(stage));
    if (p) {
        auto &art = p->film.art;
        std::unique_ptr<u16[]> sleeve(new (std::nothrow) u16[GameCaseDrawn::TexturePixels]);
        char key[GameCaseDrawn::KeySize] = {};
        snprintf(key, sizeof key, "%s", navGameKey(slot, Kept::Case));
        if (sleeve) {
            for (int n = 0; n < 2; ++n) {
                if (n) snprintf(key, sizeof key, "%s", GameCaseDrawn::keyFor(slot));
                if (!key[0]) continue;
                if (const u16 *dots = GameCaseDrawn::inHand(key)) {
                    art.frontOnly = GameCaseDrawn::frontAlone(key);
                    memcpy(sleeve.get(), dots, (art.frontOnly ? FacePixels : GameCaseDrawn::TexturePixels) * sizeof(u16));
                    art.sleeve = sleeve.get(); break;
                }
                if (FILE *fp = gameCaseFaceFile(key, false)) {
                    const size_t got = fread(sleeve.get(), 2, GameCaseDrawn::TexturePixels, fp);
                    fclose(fp);
                    if (got == GameCaseDrawn::TexturePixels || got == FacePixels) {
                        art.sleeve = sleeve.get(); art.frontOnly = got == FacePixels; break;
                    }
                }
            }
        }
        if (const u16 *dots = gameCaseLaunchStore(); dots && gameCaseLaunchLabel()) art.card = dots + 2 * FacePixels;
        const bool stood = p->play();
        if (stood && art.sleeve) gameCaseStandsFrom(key, art.sleeve, !art.frontOnly);
    }
    navHeldDrop(); navObjectReset(); ThemeTextures::stageMoved();
    gameCasePausePaint(false); boxArtLoaded = false;
}
#endif
