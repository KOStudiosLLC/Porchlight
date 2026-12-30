#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "home_supervisor.h"
#include "home_exit.h"
#include "homeGuestInput.h"
#include "home_trace.h"
#include "home_hw.h"
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL %s:%u: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static HomeGuestExit record(unsigned code) {
    HomeGuestExit r = {0};
    r.reserved[0] = 7; r.magic = HGA_EXIT_MAGIC; r.code = code; r.fsClean = 1;
    r.holdTop = r.holdBottom = 0x7FFF;
    r.check = hsvExitCheck(&r); return r;
}
static HsvExitPlan plan(const HomeGuestExit *r, unsigned ready, unsigned lock, unsigned age) {
    return hsvExitPlan(r->code, r, ready, lock, age, "TEST", 7);
}
int main(void) {
    CHECK(!hsvResumeKeysUp(644u, 644u, 644u)); /* a second Home chord is still down */
    CHECK(hsvResumeKeysUp(0u, 644u, 644u));
    CHECK(!hsvResumeKeysUp(2u, 644u, 644u)); /* B pressed in Home cannot leak */
    CHECK(hsvResumeKeysUp(644u, 644u, 0u)); /* old guests retain prior key rule */
    CHECK(HGA_ABI_MINOR == 9 && sizeof(HomeGuestBoot) == 1020 && offsetof(HomeGuestBoot, lend) == 940);
    CHECK(offsetof(HomeGuestBoot, pageKeep) == 944 && offsetof(HomeGuestBoot, pageSum) == 948 && offsetof(HomeGuestBoot, pageKeys) == 952);   /* 2.9 */
    CHECK(sizeof(HomeGuestPageHead) == 512 && offsetof(HomeGuestPageHead, program) == 8);
    CHECK(offsetof(HomeGuestHeader, imageSum) == 52 && offsetof(HomeGuestHeader, heapFirstBytes) == 56);   /* 2.8 */
    CHECK(offsetof(HomeGuestKeys, penX) == 16 && offsetof(HomeGuestKeys, penY) == 18);   /* 2.5 */
    CHECK(HGA_HW_GUEST_MAX_BYTES == 0x213000u && HGA_HW_VIDEO_BYTES == 4u * 0x20000u + 0x10000u + 2u * 0x4000u + 0x8000u + 0x4000u);
    CHECK(HSV_HW_END <= HSV_RES_CACHESNAP && HSV_HW_OAM == 0x02AB7000u);
    CHECK(HSV_HW_END <= HSV_PROTECT_ADDR);   /* the standing records are not in what is put aside */
    CHECK(HGA_IGM_HI_BASE >= HGA_LENT_HI_BASE && HGA_IGM_HI_BASE + HGA_IGM_HI_BYTES <= HGA_LENT_HI_END);
    CHECK(HGA_IGM_LO_BASE >= HGA_LENT_LO_BASE + HGA_SV_RESERVE_BYTES && HGA_IGM_LO_BASE + HGA_IGM_LO_BYTES <= HGA_LENT_LO_END);
    { static const uint32_t bits[] = { HGA_BOOT_CLOCK_133, HGA_BOOT_CLOCK_LOCKED, HGA_BOOT_TIMERS23, HGA_BOOT_ARENA_RW, HGA_BOOT_SAVE_OPEN,
          HGA_BOOT_ENDS, HGA_BOOT_SWITCH, HGA_BOOT_BOUND_EXIT, HGA_BOOT_MUSIC, HGT_FLAG, HGA_BOOT_TOUCH, HGA_BOOT_HARDWARE,
          HGA_BOOT_KEEP, HGA_BOOT_KEPT, HGA_BOOT_PHOTO, HGA_BOOT_SCROLL, HGA_BOOT_LID_SLEEP, HGA_BOOT_PREPARE, HGA_BOOT_WHITE };
      uint32_t seen = 0;   /* no two boot flags on one bit (2.5's first HARDWARE bit was the visit record's) */
      for (unsigned i = 0; i < sizeof bits / sizeof bits[0]; ++i) { CHECK(bits[i] && !(bits[i] & (bits[i] - 1u)) && !(seen & bits[i])); seen |= bits[i]; } }
    CHECK(sizeof(HomeGuestHwReport) == 64 && offsetof(HomeGuestHwReport, counters) == 8);
    CHECK((HGA_HW_DISPCNT_ENTRY & 0x00031F80u) == 0x00010000u);   /* display on; no layer, no window, not blanked */
    CHECK(!(HGA_HW_REPORT_SCROLL_MEASURED & HGA_HW_REPORT_SCROLL_UNKNOWN));
    /* the fade: the game's own word at step 0, full black at the last, never lighter from one step to the next */
    for (uint32_t game = 0; game < 0x10000u; ++game) {
        const uint32_t mode = (game >> 14) & 3u, f0 = (game & 0x1Fu) > 16u ? 16u : (game & 0x1Fu);
        int32_t last = mode == 1u ? (int32_t)f0 : mode == 2u ? -(int32_t)f0 : 0;   /* light: + whitened, - darkened */
        CHECK(hsvHwBright(game, 0) == (uint16_t)game);
        CHECK(hsvHwBright(game, HSV_HW_FADE_STEPS) == HGA_HW_BRIGHT_BLACK);
        for (uint32_t i = 1; i <= HSV_HW_FADE_STEPS; ++i) {
            const uint32_t w = hsvHwBright(game, i), m = w >> 14, f = w & 0x1Fu;
            const int32_t light = m == 1u ? (int32_t)f : -(int32_t)f;
            CHECK((m == 1u || m == 2u) && f <= 16u && !(w & 0x3FE0u) && light <= last);
            last = light;
        }
    }
    /* 2.7: to white from any word: the game's own at step 0, full white at the last, never darker on the way */
    for (uint32_t game = 0; game < 0x10000u; ++game) {
        const uint32_t mode = (game >> 14) & 3u, f0 = (game & 0x1Fu) > 16u ? 16u : (game & 0x1Fu);
        int32_t last = mode == 1u ? (int32_t)f0 : mode == 2u ? -(int32_t)f0 : 0;
        CHECK(hsvHwWhite(game, 0) == (uint16_t)game);
        CHECK(hsvHwWhite(game, HSV_HW_WHITE_STEPS) == HSV_HW_WHITE);
        for (uint32_t i = 1; i <= HSV_HW_WHITE_STEPS; ++i) {
            const uint32_t w = hsvHwWhite(game, i), m = w >> 14, f = w & 0x1Fu;
            const int32_t light = m == 1u ? (int32_t)f : -(int32_t)f;
            CHECK((m == 1u || m == 2u) && f <= 16u && !(w & 0x3FE0u) && light >= last);
            last = light;
        }
    }
    CHECK(hsvHwWhite(0x8010u, 1) == 0x8004u && hsvHwWhite(0, 1) == 0x4006u && hsvHwWhite(0x4008u, 1) == 0x400Bu);
    /* 2.7: the photo's way to the card, as section 6e writes it down */
    { static const uint32_t way[] = { 1844, 2858, 3416, 3722, 3891, 3984, 4048, 4096, 4096 };
      uint32_t p = 0;
      for (unsigned i = 0; i < sizeof way / sizeof way[0]; ++i) { p = hsvHwShrinkTo(p, 4096u); CHECK(p == way[i]); }
      static const uint32_t half[] = { 512, 1024, 1280, 1536, 1792, 2048, 2304, 2560, 2816, 2816 };
      p = 0;
      for (unsigned i = 0; i < sizeof half / sizeof half[0]; ++i) {
          HsvHwPose was, now;
          hsvHwPose(&was, p, 31u);
          const uint32_t before = p;
          p = hsvHwShrinkTo(p, HGA_PHOTO_WAITS); CHECK(p == half[i]);
          hsvHwPose(&now, p, 31u);
          if (before != p) CHECK(now.zoomX > was.zoomX && now.zoomY > was.zoomY);
      }
      p = 4096u;
      for (unsigned i = 0; i < 9u; ++i) { const uint32_t was = p; p = hsvHwShrinkTo(p, HGA_PHOTO_WAITS); CHECK(p >= HGA_PHOTO_WAITS && (p < was || was == HGA_PHOTO_WAITS)); }
      CHECK(p == HGA_PHOTO_WAITS);
      for (unsigned i = 1; i <= 5u; ++i) { HsvHwPose was, now; hsvHwPose(&was, p, 31u); p = hgaShrink(p, 4096u); hsvHwPose(&now, p, 31u); CHECK(p == HGA_PHOTO_WAITS + 256u * i && now.zoomX > was.zoomX && now.zoomY > was.zoomY); }
      for (uint32_t q = 0; q <= 4096u; ++q) { unsigned n = 0; for (p = q; p != 4096u && n < 20u; ++n) { const uint32_t was = p; p = hgaShrink(p, 4096u); CHECK(p > was); } CHECK(n < 13u); }
      CHECK(hgaShrink(3000u, HGA_PHOTO_WAITS) == HGA_PHOTO_WAITS);
      for (p = 0; p <= 4096u; ++p) {
          HsvHwPose o;
          hsvHwPose(&o, p, 31u);
          const int32_t x0 = (int32_t)(p + 32u) >> 6, y0 = (int32_t)(5u * p + 256u) >> 9, y1 = 192 - ((int32_t)(7u * p + 256u) >> 9), x1 = 256 - x0;
          int32_t w = (x1 - x0 + 4) / 8 * 2, h = (y1 - y0 + 3) / 6 * 2;
          if (w > 64) w = 64;
          if (h > 64) h = 64;
          const int32_t left = (x0 + x1) / 2 - 2 * w, top = (y0 + y1) / 2 - 3 * h / 2;
          CHECK(o.zoomX == 16384 / w && o.zoomY == 16384 / h && left >= 0 && left + 4 * w <= 256);
          for (int32_t b = 0; b < 12; ++b) {
              const int32_t c = b & 3, t = top + (b >> 2) * h;
              CHECK(o.word[b][0] == (t >= 192 ? 0x0200 : (((t + h / 2 - 32) & 255) | 0x0D00)));
              CHECK(o.word[b][1] == (((left + c * w + w / 2 - 32) & 511) | 0xC000 | 31 << 9));
          }
      } }
    { uint32_t kib = 0;
      for (unsigned k = 0; k < HSV_HW_BANKS; ++k) { kib += hsvHwBank[k].kib; CHECK(hsvHwBank[k].reg >= 0x40 && hsvHwBank[k].reg <= 0x49 && hsvHwBank[k].reg != 0x47); }
      CHECK(kib << 10 == HGA_HW_VIDEO_BYTES); }
    { static const uint32_t wo[HGA_HW_MAIN_WO_COUNT] = HGA_HW_MAIN_WO;
      for (unsigned i = 0; i < HGA_HW_MAIN_WO_COUNT; ++i) CHECK(wo[i] >= 0x04000014u && wo[i] <= 0x0400001Au && !(wo[i] & 1u)); }
    CHECK(offsetof(HomeGuestBoot, exitRecord) == 880 && offsetof(HomeGuestBoot, sdWrite) == 896);
    CHECK(sizeof(HomeGuestKeys) == 32 && offsetof(HomeGuestKeys, homeKeys) == 6 && offsetof(HomeGuestKeys, powerTaps) == 12);
    CHECK(offsetof(HomeGuestExit, launch) == 60 && offsetof(HomeGuestExit, check) == 316);
    CHECK(HSV_PROTECT_ADDR == 0x02ABA400u && HSV_GAME_INFO_ADDR == 0x02AC0440u);
    CHECK(HSV_MENU_PATH_ADDR == 0x02AC0660u && HSV_BUILDER_WORK_ADDR == 0x02AC06E0u);
    CHECK(hsvExitPlan(HGA_EXIT_RESUME, NULL, 0, 0, 0, NULL, 7).refuse == 0);
    CHECK(hsvExitPlan(HGA_EXIT_FAULT, NULL, 0, 0, 0, NULL, 7).code == HGA_EXIT_RESUME);
    CHECK(hsvExitPlan(HGA_EXIT_FORCED, NULL, 0, 0, 0, NULL, 7).code == HGA_EXIT_RESUME && HGA_EXIT_FORCED != HGA_EXIT_FAULT);
    CHECK(offsetof(HsvPresentState, hwForce) == 204 && HGA_HW_FORCE_FRAMES == 60);
    CHECK(hsvExitPlan(99, NULL, 1, 1, 60, "TEST", 7).refuse == HGA_XR_RECORD);
    for (unsigned code = HGA_EXIT_CLOSE; code <= HGA_EXIT_RESET; ++code) {
        HomeGuestExit r = record(code);
        if (code == HGA_EXIT_SWITCH) {
            HomeSwitchRequest sw = {0};
            sw.magic = HOME_SWITCH_MAGIC; sw.version = 1; sw.bytes = sizeof(sw);
            sw.activeIdentityLo = 1; sw.targetIdentityLo = 2;
            memcpy(sw.activeGameCode, "TEST", 4); memcpy(sw.targetGameCode, "NEXT", 4);
            strcpy(sw.path, "sd:/next.nds"); sw.pathBytes = strlen(sw.path); sw.check = homeSwitchCheck(&sw);
            memcpy(r.launch, &sw, sizeof(sw)); r.check = hsvExitCheck(&r);
        }
        CHECK(hsvExitPlan(code, &r, 1, 1, 60, "TEST", 8).refuse == HGA_XR_RECORD);
        CHECK(hsvExitPlan(code, &r, 1, 1, 60, "TEST", 0).refuse == HGA_XR_RECORD);
        CHECK(plan(&r, 0, 1, 60).refuse == HGA_XR_UNSUPPORTED);
        CHECK(plan(&r, 0, 1, 60).code == HGA_EXIT_RESUME);
        CHECK(plan(&r, 1, 1, 60).code == code);
        CHECK(plan(&r, 1, 0, 60).refuse == HGA_XR_NO_MUTEX);
        for (unsigned age = 0; age < 60; ++age) CHECK(plan(&r, 1, 1, age).refuse == HGA_XR_SAVE_OPEN);
        CHECK(plan(&r, 1, 1, 0xFFFFFFFFu).code == code);
        r.fsClean = 0; r.check = hsvExitCheck(&r);
        CHECK(plan(&r, 1, 1, 60).refuse == HGA_XR_FS);
        r.fsClean = 1; r.check = hsvExitCheck(&r);
        for (unsigned i = 0; i < sizeof(r); ++i) {
            HomeGuestExit bad = r; ((unsigned char *)&bad)[i] ^= 1;
            CHECK(hsvExitPlan(code, &bad, 1, 1, 60, "TEST", 7).code == HGA_EXIT_RESUME);
        }
        /* a file for the restart (home_next.h): its name has to end within the spare words */
        strcpy((char *)&r.reserved[1], "nds-bootstrap-nightly.nds"); r.check = hsvExitCheck(&r);
        CHECK(plan(&r, 1, 1, 60).code == code);
        for (unsigned i = 1; i < 9; ++i) r.reserved[i] = 0x61616161u;
        r.check = hsvExitCheck(&r);
        CHECK(plan(&r, 1, 1, 60).refuse == HGA_XR_RECORD);
    }
    HomeGuestExit sw = record(HGA_EXIT_SWITCH);
    CHECK(plan(&sw, 1, 1, 60).refuse == HGA_XR_SWITCH);
    HomeGuestExit r = record(HGA_EXIT_CLOSE);
    r.holdTop = 0; r.check = hsvExitCheck(&r);
    CHECK(plan(&r, 1, 1, 60).refuse == HGA_XR_RECORD);
    CHECK(hgaPowerAction(0) == 0 && hgaPowerAction(1) == 1 && hgaPowerAction(2) == 2 && hgaPowerAction(3) == 2);
    for (unsigned i = 0; i < 65536; ++i) {
        CHECK(!hgaPowerHeld(0, i, i));
        for (unsigned d = 0; d < 5; ++d) CHECK(hgaPowerHeld(1, (uint16_t)(i+d), i) == (d < 3));
    }
    HomeGuestInput input = {0}; HomeGuestKeys keys = {0};
    keys.homeKeys = HGA_KEY_L | HGA_KEY_DOWN | HGA_KEY_SELECT;
    keys.held = keys.homeKeys;
    CHECK(!hgaHomeResume(&input, &keys)); /* opening press cannot immediately resume */
    keys.held = HGA_KEY_L; CHECK(!hgaHomeResume(&input, &keys));
    keys.held = keys.homeKeys; CHECK(!hgaHomeResume(&input, &keys));
    keys.held = 0; CHECK(!hgaHomeResume(&input, &keys));
    keys.held = keys.homeKeys; CHECK(hgaHomeResume(&input, &keys));
    CHECK(!hgaHomeResume(&input, &keys));
    keys.powerTaps = 1; CHECK(hgaHomeResume(&input, &keys));
    CHECK(!hgaHomeResume(&input, &keys));
    keys.powerTaps = 5; CHECK(hgaHomeResume(&input, &keys)); /* counter survives an expired pulse */
    input.powerTaps = 0xFFFFFFFFu; keys.powerTaps = 0; CHECK(hgaHomeResume(&input, &keys));
    keys.homeKeys = 0; keys.held = 0; CHECK(!hgaHomeResume(&input, &keys));
    printf("PASS home_abi_test: %u checks (ABI layout, exit refusals, power/hold, Home release)\n", checks);
    return 0;
}
