/* Resident themed library presentation (HOME_THEMED payload).
 *
 * Runs on the reserved resident stack, called by the in-game-menu supervisor
 * once per VBlank while the display transaction holds both screens. It reads
 * the boot-loaded HPK1 pack, launch record and its own BSS, and renders dirty
 * row spans into the arena frames. Served reads use the supervisor mailbox.
 * Under glass captures engine A before display ownership, restores the capture
 * bank, and requests brightness changes at the publication VBlank.
 *
 * Geometry and motion follow TWiLight Menu's DSi theme (graphics.cpp,
 * navMotion.h) and the theme's theme.ini values carried in the pack. */
#include "home_pack.h"
#include "home_diag.h"
#include <stddef.h>
#include "theme_pack.h"
#include "home_render.h"
#include "suspend_catalogue.h"
#include "home_flow.h"
#include <string.h>
#ifdef HOME_SWITCH
#include "home_switch.h"
#endif
#ifdef HOME_SERVED_READ
#include "home_served_read.h"
static uint32_t servedFocus;   /* catalogue index last handed to hsrWant */
#endif

/* Context addresses are 32-bit words. On the target they are the addresses;
 * the host oracle maps them into its bounded model. */
#ifdef HOME_THEMED_HOST_TEST
void *homeThemedHostAddress(uint32_t address);
#define HT_PTR(type, address) ((type *)homeThemedHostAddress(address))
#else
#define HT_PTR(type, address) ((type *)(uintptr_t)(address))
#endif

enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32,
       KEY_UP = 64, KEY_DOWN = 128, KEY_X = 1024, KEY_MASK = 0xFFF };
/* Host-only work counters (never defined by the device build). */
#ifdef HOME_THEMED_PROFILE
unsigned long htProf[12]; /* 0 fill px, 1 sprite px scanned, 2 sprite px stored, 3 icon px stored, 4 (unused), 5 glyph px scanned, 6 polls, 7 glyph px stored, 8 drawRow calls, 9 drawTop calls, 10 sprite source reads, 11 sprite store instructions */
#define HT_PROF(i, n) (htProf[i] += (unsigned long)(n))
#else
#define HT_PROF(i, n) ((void)0)
#endif

enum { ROW_SPACING = 58, BOX_X = 96, ICON_X = 112, ICON_DY = 12, SIDE_SHIFT = 7, VISIBLE = 3 };
#define HOME_ACTION_KEYS (KEY_A | KEY_B | KEY_X | KEY_SELECT | KEY_START)
enum { REPEAT_DELAY = 10, REPEAT_RATE = 2 };     /* TWiLight keysSetRepeat(10, 2) */
enum { ROW_Y0 = 80, ROW_Y1 = 171, LABEL_H = 16, PANEL_Y0 = 100 };
enum { TRAILING_EMPTY = 2, START_TEXT_FRAME = 1 };

typedef struct {
    thpk_package_t pkg;
    thpk_section_t bgTop, bgBottom, box, startBorder, startText, font;
    shc_catalogue_t cat;
    const uint8_t *catBytes; uint32_t catLen;
    const uint8_t *icons; uint32_t iconCount;
    HomePackGeometry geom;
    const HomeLaunchRecord *launch;
    int haveTheme, haveCatalogue, haveIcons, haveLaunch;
    home_flow_t flow;
    shc_page_t page;
    uint32_t pendingPage, pendingPageGen; int pagePending;
    uint32_t pendingPreviewGen; int previewPending;
    uint32_t pendingValGen; hf_validation_kind_t pendingValKind; int valPending;
    uint64_t pendingValIdentity;
    uint32_t launchSeal;   /* FNV-1a of the whole launch record at begin: Close is bound to it */
    uint32_t prevKeys, repeatKey, rearm; int repeatTimer;
    uint32_t mailbox, latched;  /* ARM7 key word address; press edges seen while rendering */
    HomeThemedContext *ctx;
    int rowPos, rowTarget;
    int action, confirmOpen, unavailableNote;
    int dirtyRow, dirtyLabel, dirtyTop;
    uint32_t topSig;
    int rowY0, rowY1;
    uint32_t focusIndex;
    uint16_t currentIconEntry[HOME_ICON_ENTRY_BYTES / 2];
} Themed;
static Themed T;
#ifdef HOME_THEMED_HOST_TEST
const home_flow_t *themedFlowForTest(void) { return &T.flow; }
#endif

/* ---- small helpers ------------------------------------------------------ */
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16); }
/* Rendering can outlast a short press. Poll the ARM7 key word at safe points
 * and keep any press edge until the next input step. */
/* Every poll also advances the shared scanline clock: two observations are
 * never a frame apart, so wrap-around is accounted for exactly. */
/* Shared monotonic scanline clock: consecutive observations are never a frame
 * apart, so this counts correctly across the 263-line wrap. */
static uint32_t htClock(HomeThemedContext *ctx) {
    const uint32_t v = *HT_PTR(volatile uint16_t, 0x04000006);
    ctx->clockLines += (v + 263u - ctx->clockLast) % 263u;
    ctx->clockLast = v;
    return ctx->clockLines;
}

static void htPhase(HomeThemedContext *ctx, unsigned bucket, uint32_t start) {
    const uint32_t lines = htClock(ctx) - start;
    if (bucket >= HOME_THEMED_PHASES) return;
    ++ctx->phaseCount[bucket];
    ctx->phaseLines[bucket] += lines;
    if (lines > ctx->phaseMax[bucket]) ctx->phaseMax[bucket] = lines;
}

static void pollInput(void) {
    HT_PROF(6, 1);
    if (T.ctx) htClock(T.ctx);
    hdiagTick();   /* the supervisor's shared clock, so its themed-begin mark cannot lose wraps */
    if (!T.mailbox) return;
    const uint32_t held = *HT_PTR(volatile uint32_t, T.mailbox) & KEY_MASK;
    const uint32_t edge = held & ~T.prevKeys;
    if (edge) { T.latched |= edge; if (T.ctx) ++T.ctx->latchedPresses; }
    T.prevKeys = held;
}

static void setReason(HomeThemedContext *ctx, const char *s) {
    unsigned i = 0;
    for (; s[i] && i < sizeof(ctx->reason) - 1; ++i) ctx->reason[i] = s[i];
    ctx->reason[i] = 0;
}
static char *put(char *w, const char *s) { while (*s) *w++ = *s++; *w = 0; return w; }
static char *putDec(char *w, uint32_t v) {
    char t[11]; unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *w++ = t[--n];
    *w = 0; return w;
}
static int follow(int position, int target) { /* NavMotion::follow */
    const int delta = target - position;
    return position + (delta > 0 ? (delta + 2) / 3 : -((-delta + 2) / 3));
}
static hr_surface_t surface(uint16_t *px) { hr_surface_t s = {px, 256, 192, 256}; return s; }
static hr_rect_t rect(int x, int y, int w, int h) { hr_rect_t r = {(int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h}; return r; }

/* Indexed 4bpp sheet blit with horizontal flip (hr_blit_sprite has no flip). */
static void blit4(uint16_t *px, const thpk_section_t *a, unsigned frame, unsigned fw, unsigned fh, int x, int y, int flip) {
    if (!a || !a->data || a->format != THPK_FORMAT_INDEX4 || !fw || !fh || fw > a->width || fh > a->height) return;
    const unsigned columns = a->width / fw, rows = a->height / fh;
    if (frame >= columns * rows) return;
    if ((uint32_t)a->stride * a->height + 32 > a->length) return;
    const unsigned ox = (frame % columns) * fw, oy = (frame / columns) * fh;
    const int transparent0 = (a->flags & THPK_FLAG_INDEX0_TRANSPARENT) != 0;
    /* Columns whose destination falls on screen, computed once: dx is affine in xx
     * either way round, so the visible run is a contiguous [lo, hi). */
    unsigned lo = 0, hi = fw;
    if (flip) { /* dx = x + fw - 1 - xx, decreasing */
        const int loBound = x + (int)fw - 256, hiBound = x + (int)fw;   /* dx < 256 => xx > x+fw-1-256 */
        if (loBound > 0) lo = (unsigned)loBound;
        if (hiBound < (int)fw) hi = hiBound > 0 ? (unsigned)hiBound : 0;
    } else {    /* dx = x + xx, increasing */
        if (x < 0) lo = (unsigned)(-x);
        if (x + (int)fw > 256) hi = x < 256 ? (unsigned)(256 - x) : 0;
    }
    if (lo > fw) lo = fw;
    if (hi > fw) hi = fw;
    uint16_t pal[16];
    for (unsigned i = 0; i < 16; ++i) pal[i] = (uint16_t)(le16(a->data + i * 2) | 0x8000u);
    for (unsigned yy = 0; yy < fh; ++yy) {
        const int dy = y + (int)yy;
        if (dy < hr_clip_y0 || dy >= hr_clip_y1) continue;
        const uint8_t *src = a->data + 32 + (size_t)(oy + yy) * a->stride;
        uint16_t *row = px + dy * 256;
        /* Both halves of the inner loop cost one uncached main-RAM transaction
         * each, so pairs are worth forcing on both sides. Two source pixels
         * share a byte and two destination pixels share a word, but the row's
         * odd side shift means the two boundaries often disagree; carrying the
         * odd source nibble across iterations keeps one read and one store per
         * two pixels either way. At most one pixel at each end is single. */
        unsigned xx = lo;
        int dx = x + (int)lo;
        if (flip) {
            for (; xx < hi; ++xx) {
                const unsigned sx = ox + xx;
                const unsigned index = (src[sx >> 1] >> ((sx & 1) << 2)) & 15;
                HT_PROF(1, 1); HT_PROF(10, 1);
                if (index || !transparent0) { row[x + (int)(fw - 1 - xx)] = pal[index]; HT_PROF(2, 1); HT_PROF(11, 1); }
            }
        } else {
            if ((dx & 1) && xx < hi) { /* reach an even destination */
                const unsigned sx = ox + xx;
                const unsigned index = (src[sx >> 1] >> ((sx & 1) << 2)) & 15;
                HT_PROF(1, 1); HT_PROF(10, 1);
                if (index || !transparent0) { row[dx] = pal[index]; HT_PROF(2, 1); HT_PROF(11, 1); }
                ++xx; ++dx;
            }
            if (xx + 1 < hi) {
                const unsigned odd = (ox + xx) & 1u;
                unsigned carry = odd ? (unsigned)(src[(ox + xx) >> 1] >> 4) : 0u;
                if (odd) { HT_PROF(10, 1); }
                while (xx + 1 < hi) {
                    unsigned i0, i1;
                    if (odd) { const unsigned nb = src[(ox + xx + 1) >> 1]; i0 = carry; i1 = nb & 15; carry = nb >> 4; }
                    else     { const unsigned b  = src[(ox + xx) >> 1];     i0 = b & 15;  i1 = b >> 4; }
                    HT_PROF(1, 2); HT_PROF(10, 1);
                    if ((i0 || !transparent0) && (i1 || !transparent0)) {
                        *(uint32_t *)(void *)&row[dx] = (uint32_t)pal[i0] | ((uint32_t)pal[i1] << 16);
                        HT_PROF(2, 2); HT_PROF(11, 1);
                    } else {
                        if (i0 || !transparent0) { row[dx] = pal[i0]; HT_PROF(2, 1); HT_PROF(11, 1); }
                        if (i1 || !transparent0) { row[dx + 1] = pal[i1]; HT_PROF(2, 1); HT_PROF(11, 1); }
                    }
                    xx += 2; dx += 2;
                }
            }
            for (; xx < hi; ++xx, ++dx) {
                const unsigned sx = ox + xx;
                const unsigned index = (src[sx >> 1] >> ((sx & 1) << 2)) & 15;
                HT_PROF(1, 1); HT_PROF(10, 1);
                if (index || !transparent0) { row[dx] = pal[index]; HT_PROF(2, 1); HT_PROF(11, 1); }
            }
        }
    }
}

/* DS banner icon: 16 tiles of 8x8 (4x4), 4bpp, low nibble first, index 0 transparent. */
static void blitIcon(uint16_t *px, const uint16_t *tiles, const uint16_t *palette, int x, int y) {
    const uint8_t *bytes = (const uint8_t *)tiles;
    uint16_t pal[16];
    for (unsigned i = 0; i < 16; ++i) pal[i] = (uint16_t)(palette[i] | 0x8000u);
    for (unsigned yy = 0; yy < 32; ++yy) {
        const int dy = y + (int)yy;
        if (dy < hr_clip_y0 || dy >= hr_clip_y1) continue;
        uint16_t *row = px + dy * 256;
        const uint8_t *tileRow = bytes + (yy >> 3) * 128 + (yy & 7) * 4; /* four tiles per row, 4 bytes per tile row */
        for (unsigned tx = 0; tx < 4; ++tx) {
            const uint8_t *src = tileRow + tx * 32;
            for (unsigned b = 0; b < 4; ++b) {
                const unsigned lo = src[b] & 15, hi = src[b] >> 4;
                const int dx = x + (int)(tx * 8 + b * 2);
                HT_PROF(3, 2);
                /* The two pixels of a byte are adjacent, so an even destination
                 * takes one word store instead of two halfword stores. */
                if (lo && hi && ((unsigned)dx & 1u) == 0 && dx >= 0 && dx + 1 < 256) {
                    *(uint32_t *)(void *)&row[dx] = (uint32_t)pal[lo] | ((uint32_t)pal[hi] << 16);
                    HT_PROF(11, 1);
                } else {
                    if (lo && dx >= 0 && dx < 256) { row[dx] = pal[lo]; HT_PROF(11, 1); }
                    if (hi && dx + 1 >= 0 && dx + 1 < 256) { row[dx + 1] = pal[hi]; HT_PROF(11, 1); }
                }
            }
        }
    }
}

static const HomeIconEntry *iconFor(uint32_t catalogueIndex) {
    if (T.haveLaunch && catalogueIndex == T.launch->catalogueIndex && (T.launch->flags & HOME_LAUNCH_FLAG_ICON))
        return (const HomeIconEntry *)T.currentIconEntry;
    if (!T.haveIcons || catalogueIndex >= T.iconCount) return NULL;
    const HomeIconEntry *e = (const HomeIconEntry *)(T.icons + 16 + (size_t)catalogueIndex * HOME_ICON_ENTRY_BYTES);
    return (e->flags & HOME_ICON_PRESENT) ? e : NULL;
}

/* ---- flow controller callbacks: record only, complete after return ------- */
static void cbEvent(void *c, hf_event_t ev, uint32_t v) {
    (void)c;
    switch (ev) {
    case HF_EV_RESUME: T.action = HOME_THEMED_RESUME; break;
    case HF_EV_VIEW: T.dirtyRow = T.dirtyLabel = T.dirtyTop = 1; break;
    case HF_EV_FOCUS: T.focusIndex = v; T.dirtyRow = T.dirtyLabel = T.dirtyTop = 1; break;
    case HF_EV_CONFIRM_SWITCH: T.confirmOpen = 1; T.unavailableNote = 0; T.dirtyTop = 1; break;
    case HF_EV_CONFIRM_CLOSE: T.confirmOpen = 2; T.unavailableNote = 0; T.dirtyTop = 1; break;
    case HF_EV_COMMIT_CLOSE: T.action = HOME_THEMED_CLOSE; break;
#ifdef HOME_SWITCH
    case HF_EV_COMMIT_SWITCH: T.action = HOME_THEMED_SWITCH; break;
#endif
    case HF_EV_CANCEL: T.confirmOpen = 0; T.unavailableNote = 0; T.dirtyTop = 1; break;
    case HF_EV_CONFIRM_CHOICE: T.dirtyTop = 1; break;
    case HF_EV_ERROR: if (v == 2) { T.unavailableNote = 1; T.dirtyTop = 1; } break;
    default: break;
    }
}
static void cbPage(void *c, uint32_t page, uint32_t gen) { (void)c; T.pendingPage = page; T.pendingPageGen = gen; T.pagePending = 1; }
static void cbCancelPage(void *c, uint32_t gen) { (void)c; (void)gen; T.pagePending = 0; }
static void cbPreview(void *c, uint32_t index, uint64_t identity, uint32_t gen) { (void)c; (void)index; (void)identity; T.pendingPreviewGen = gen; T.previewPending = 1; }
static void cbCancelPreview(void *c, uint32_t gen) { (void)c; (void)gen; T.previewPending = 0; }
static void cbReval(void *c, hf_validation_kind_t kind, uint64_t identity, uint32_t gen) { (void)c; T.pendingValKind = kind; T.pendingValIdentity = identity; T.pendingValGen = gen; T.valPending = 1; }

static uint32_t launchRecordSeal(const HomeLaunchRecord *l) {
    const uint8_t *b = (const uint8_t *)l;
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof(*l); ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* Close ends the suspended session, so it is accepted only for that session:
 * the launch record must still be the one Home opened with, byte for byte, and
 * the identity being closed must be the identity it names. Anything else (no
 * record, a record changed during the hold, a different identity) refuses and
 * the dialog stays open with Cancel focused. Switching is not implemented. */
static int closeBindingValid(uint64_t identity) {
    if (!T.haveLaunch) return 0;
    const HomeLaunchRecord *l = T.launch;
    if (l->magic != HOME_LAUNCH_MAGIC || l->version != HOME_LAUNCH_VERSION || l->bytes != sizeof(*l)) return 0;
    if (launchRecordSeal(l) != T.launchSeal) return 0;
    const uint64_t recorded = ((uint64_t)l->identityHi << 32) | l->identityLo;
    return identity == recorded && identity == T.flow.currentIdentity;
}

static int catRead(void *c, uint32_t off, void *dst, uint32_t len) {
    (void)c;
    if (off > T.catLen || len > T.catLen - off) return -1;
    memcpy(dst, T.catBytes + off, len);
    return 0;
}

#ifdef HOME_SWITCH
/* Confirmed switch, validated before anything is released. The flow already
 * bound the confirmation to the target focused when it opened (its identity)
 * and refuses if that target changed; here the same identity is checked again
 * against the catalogue entry itself, the entry's path is re-read and
 * re-authenticated against that identity, and the session being released must
 * still be the one Home opened with (the same launch-record binding as Close).
 * Only then is the request built in its arena slot; any refusal leaves no
 * request behind and keeps the session resumable. */
enum { SW_OK = 0, SW_NO_SESSION, SW_NO_GAME_CODE, SW_NO_CATALOGUE, SW_TARGET_CHANGED,
       SW_TARGET_IS_ACTIVE, SW_PATH, SW_PATH_TOO_LONG };
static int switchRefusal;
static shc_page_t switchPage;   /* the target's page, re-read at validation */
#ifdef HOME_THEMED_HOST_TEST
int themedSwitchRefusalForTest(void);
int themedSwitchRefusalForTest(void) { return switchRefusal; }
#endif

static int switchRefuse(HomeSwitchRequest *r, int why) { r->magic = 0; switchRefusal = why; return 0; }

/* The ARM7 reads the request from RAM, so the lines this ARM9 wrote through its
 * data cache are cleaned to RAM here (CP15 clean D-cache line by address, then
 * drain the write buffer). The supervisor does not need to. */
#if defined(ARM9) && !defined(HOME_THEMED_HOST_TEST)
__attribute__((target("arm"), noinline)) static void switchWriteBack(const void *p, uint32_t bytes) {
    for (uint32_t a = (uint32_t)p & ~31u; a < (uint32_t)p + bytes; a += 32u)
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(a) : "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
}
#else
static void switchWriteBack(const void *p, uint32_t bytes) { (void)p; (void)bytes; }
#endif

static int switchPrepare(uint64_t target) {
    HomeSwitchRequest *r = HT_PTR(HomeSwitchRequest, HOME_SWITCH_BASE);
    const home_flow_t *f = &T.flow;
    const uint64_t active = f->currentIdentity;
    r->magic = 0;
    if (!closeBindingValid(active)) return switchRefuse(r, SW_NO_SESSION);
    if (!T.launch->gameId[0]) return switchRefuse(r, SW_NO_GAME_CODE);   /* the ARM7 checks the running game by it */
    if (!T.haveCatalogue) return switchRefuse(r, SW_NO_CATALOGUE);
    if (!f->candidateValid || f->candidateIdentity != target) return switchRefuse(r, SW_TARGET_CHANGED);
    if (target == active) return switchRefuse(r, SW_TARGET_IS_ACTIVE);
    const uint32_t index = f->candidateIndex, slot = index % SHC_PAGE_ENTRIES;
    if (shc_read_page(&T.cat, index / SHC_PAGE_ENTRIES, &switchPage) != SHC_OK || slot >= switchPage.item_count ||
        switchPage.items[slot].catalogue_index != index || switchPage.items[slot].identity != target)
        return switchRefuse(r, SW_TARGET_CHANGED);
    char path[SHC_PATH_BYTES];
    if (shc_read_path(&T.cat, index, path) != SHC_OK) return switchRefuse(r, SW_PATH);
    const size_t n = strlen(path);
    if (n + 4u >= HOME_SWITCH_PATH_BYTES) return switchRefuse(r, SW_PATH_TOO_LONG);
    memset(r, 0, sizeof(*r));
    r->version = HOME_SWITCH_VERSION; r->bytes = HOME_SWITCH_BYTES;
    r->activeIdentityLo = (uint32_t)active; r->activeIdentityHi = (uint32_t)(active >> 32);
    r->targetIdentityLo = (uint32_t)target; r->targetIdentityHi = (uint32_t)(target >> 32);
    r->targetIndex = index;
    memcpy(r->activeGameCode, T.launch->gameId, 4);
    memcpy(r->targetGameCode, switchPage.items[slot].game_id, 4);
    memcpy(r->path, "sd:/", 4); memcpy(r->path + 4, path, n + 1);
    r->pathBytes = (uint16_t)(n + 4u);
    r->magic = HOME_SWITCH_MAGIC;
    r->check = homeSwitchCheck(r);
    if (!homeSwitchValid(r, T.launch->gameId)) return switchRefuse(r, SW_PATH);
    switchWriteBack(r, sizeof(*r));
    switchRefusal = SW_OK;
    return 1;
}

static const char *switchRefusalText(void) {
    switch (switchRefusal) {
    case SW_NO_GAME_CODE: return "Switching needs the paused game in the library";
    case SW_TARGET_CHANGED: case SW_NO_CATALOGUE: return "That game is no longer available";
    case SW_PATH: case SW_PATH_TOO_LONG: return "This game cannot be started from Home";
    default: return "Switching is not available";
    }
}
#endif

/* Complete recorded requests synchronously; a completion may issue another. */
static void settle(void) {
    for (int guard = 0; guard < 4; ++guard) {
        int did = 0;
        if (T.pagePending) {
            T.pagePending = 0; did = 1;
            const shc_status_t st = T.haveCatalogue ? shc_read_page(&T.cat, T.pendingPage, &T.page) : SHC_ERR_READ;
            hf_page_complete(&T.flow, T.pendingPageGen, st, st == SHC_OK ? &T.page : NULL);
        }
        if (T.previewPending) { T.previewPending = 0; did = 1; hf_preview_complete(&T.flow, T.pendingPreviewGen, false); }
        if (T.valPending) {
            T.valPending = 0; did = 1;
#ifdef HOME_SWITCH
            const int valid = T.pendingValKind == HF_VALIDATE_CLOSE ? closeBindingValid(T.pendingValIdentity)
                            : switchPrepare(T.pendingValIdentity);
#else
            const int valid = T.pendingValKind == HF_VALIDATE_CLOSE && closeBindingValid(T.pendingValIdentity);
#endif
            hf_revalidation(&T.flow, T.pendingValKind, T.pendingValGen, valid != 0);
        }
        if (!did) break;
    }
}

/* ---- pack binding -------------------------------------------------------- */
static void geometryDefaults(HomePackGeometry *g) {
    static const uint16_t base[4] = {0x0000, 0xDEF7, 0xC631, 0xA108};
    memset(g, 0, sizeof(*g));
    g->magic = HOME_GEOM_MAGIC; g->version = 1;
    memcpy(g->fontPalette, base, sizeof(base));
    memcpy(g->fontPaletteTitlebox, base, sizeof(base));
    memcpy(g->fontPaletteDialog, base, sizeof(base));
    memcpy(g->fontPaletteOverlay, base, sizeof(base));
    g->startBorderRenderY = 81; g->startBorderSpriteW = 32; g->startBorderSpriteH = 80; g->startTextRenderY = 143;
    g->titleboxRenderY = 85; g->titleboxMaxLines = 4; g->titleboxTextY = 30; g->titleboxTextLarge = 1;
    g->titleboxTextW = 240; g->bubbleTipRenderX = 122; g->bubbleTipRenderY = 80;
}

static int bindPack(HomeThemedContext *ctx) {
    const uint8_t *p = ctx->pack ? HT_PTR(const uint8_t, ctx->pack) : NULL;
    geometryDefaults(&T.geom);
    if (!p || ctx->packBytes < HOME_PACK_HEADER_BYTES) { setReason(ctx, "no pack"); return HOME_THEMED_BAD_PACK; }
    if (le32(p) != HOME_PACK_MAGIC || le16(p + 4) != HOME_PACK_VERSION || le16(p + 6) != HOME_PACK_HEADER_BYTES ||
        le32(p + 8) != ctx->packBytes || le16(p + 14) != HOME_PACK_ENTRY_BYTES || le32(p + 16) != HOME_PACK_HEADER_BYTES) {
        setReason(ctx, "bad pack header"); return HOME_THEMED_BAD_PACK;
    }
    const unsigned count = le16(p + 12);
    if (count > HOME_PACK_MAX_SECTIONS || HOME_PACK_HEADER_BYTES + count * HOME_PACK_ENTRY_BYTES > ctx->packBytes) {
        setReason(ctx, "bad pack toc"); return HOME_THEMED_BAD_PACK;
    }
    int worst = HOME_THEMED_OK;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *e = p + HOME_PACK_HEADER_BYTES + i * HOME_PACK_ENTRY_BYTES;
        const uint32_t type = le32(e), off = le32(e + 4), bytes = le32(e + 8);
        if (off & 3 || off > ctx->packBytes || bytes > ctx->packBytes - off) { setReason(ctx, "section bounds"); return HOME_THEMED_BAD_PACK; }
        const uint8_t *data = p + off;
        if (type == HOME_PACK_SECTION_THPK) {
            if (thpk_open(&T.pkg, data, bytes) == THPK_OK &&
                thpk_find_section(&T.pkg, THPK_SECTION_BACKGROUND, THPK_BACKGROUND_TOP, &T.bgTop) == THPK_OK &&
                thpk_find_section(&T.pkg, THPK_SECTION_BACKGROUND, THPK_BACKGROUND_BOTTOM, &T.bgBottom) == THPK_OK &&
                thpk_find_section(&T.pkg, THPK_SECTION_SPRITE, THPK_SPRITE_BOX, &T.box) == THPK_OK &&
                thpk_find_section(&T.pkg, THPK_SECTION_SPRITE, THPK_SPRITE_START_BORDER, &T.startBorder) == THPK_OK &&
                thpk_find_section(&T.pkg, THPK_SECTION_SPRITE, THPK_SPRITE_START_TEXT, &T.startText) == THPK_OK &&
                thpk_find_section(&T.pkg, THPK_SECTION_FONT, 0, &T.font) == THPK_OK)
                T.haveTheme = 1;
        } else if (type == HOME_PACK_SECTION_SHC1) {
            T.catBytes = data; T.catLen = bytes;
            if (shc_open(&T.cat, catRead, NULL, bytes) == SHC_OK) T.haveCatalogue = 1;
        } else if (type == HOME_PACK_SECTION_ICON) {
            if (bytes >= 16 && le32(data) == HOME_ICON_MAGIC && le32(data + 8) == HOME_ICON_ENTRY_BYTES &&
                le32(data + 4) <= (bytes - 16) / HOME_ICON_ENTRY_BYTES) {
                T.icons = data; T.iconCount = le32(data + 4); T.haveIcons = 1;
            }
        } else if (type == HOME_PACK_SECTION_GEOM) {
            if (bytes >= sizeof(HomePackGeometry) && le32(data) == HOME_GEOM_MAGIC) memcpy(&T.geom, data, sizeof(T.geom));
        }
    }
    /* Bitmap OBJ pixels need bit 15. Every background pixel in the package
     * already carries it, so text and sprite palettes are made opaque once here
     * and in blit4 instead of sweeping each drawn band afterwards. */
    for (unsigned i = 0; i < 4; ++i) {
        T.geom.fontPalette[i] |= 0x8000u; T.geom.fontPaletteTitlebox[i] |= 0x8000u;
        T.geom.fontPaletteDialog[i] |= 0x8000u; T.geom.fontPaletteOverlay[i] |= 0x8000u;
    }
    /* The band redrawn every motion frame is what the theme actually draws into,
     * not a fixed guess: with the DSi geometry the focus border spans 81..161
     * while the old constants repainted and republished 80..171, so eleven rows
     * of background were being rewritten with the same pixels every frame. The
     * first frame fills the whole screen, so rows outside the band already hold
     * the background and stay correct. */
    {   const int boxTop = T.geom.titleboxRenderY, boxBottom = boxTop + 64;
        const int borderTop = T.geom.startBorderRenderY, borderBottom = borderTop + T.geom.startBorderSpriteH;
        const int textTop = T.geom.startTextRenderY, textBottom = textTop + 16;
        int y0 = boxTop < borderTop ? boxTop : borderTop; if (textTop < y0) y0 = textTop;
        int y1 = boxBottom > borderBottom ? boxBottom : borderBottom; if (textBottom > y1) y1 = textBottom;
        if (y0 < 0) y0 = 0; if (y1 > 192) y1 = 192; if (y1 <= y0) { y0 = ROW_Y0; y1 = ROW_Y1; }
        T.rowY0 = y0; T.rowY1 = y1;
    }
    if (!T.haveTheme) { setReason(ctx, "theme missing"); return HOME_THEMED_BAD_THEME; }
    if (!T.haveCatalogue) { setReason(ctx, "catalogue missing"); worst = HOME_THEMED_BAD_CATALOGUE; }
    if (!T.haveIcons && worst == HOME_THEMED_OK) { setReason(ctx, "icons missing"); worst = HOME_THEMED_BAD_ICONS; }
    return worst;
}

/* ---- rendering ----------------------------------------------------------- */
static const uint16_t *palTitlebox(void) { return (T.geom.flags & HOME_GEOM_TITLEBOX_PALETTE) ? T.geom.fontPaletteTitlebox : T.geom.fontPalette; }
/* Top-screen text sits over the theme art, which is light in Persona and pale in
 * Cinnamoroll: the regular FontPalette (light outline, dark ink) is the role
 * TWiLight uses for text over backgrounds. Overlay/dialog roles are kept in the
 * pack for later dialog-box art. */
static const uint16_t *palOverlay(void) { return T.geom.fontPalette; }
static const uint16_t *palDialog(void) { return T.geom.fontPalette; }

/* The row belongs to the library view a confirmation was opened from; the
 * dialog only covers the top screen. */
static hf_view_t rowView(void) {
    const hf_view_t v = hf_view(&T.flow);
    return (v == HF_BROWSE || v == HF_RECENT) ? v : T.flow.confirmReturnView;
}
static uint32_t stripCount(void) {
    if (rowView() == HF_RECENT) return T.flow.recentCount;
    return T.haveCatalogue ? T.cat.entry_count : 0;
}
static uint32_t stripCursor(void) {
    if (rowView() == HF_RECENT) return T.flow.recentCursor;
    return T.flow.browsePage * SHC_PAGE_ENTRIES + T.flow.browseCursor;
}
static uint32_t stripCatalogueIndex(uint32_t pos) {
    if (rowView() == HF_RECENT) return pos < T.flow.recentCount ? T.flow.recentIndices[pos] : HOME_LAUNCH_NO_INDEX;
    return pos;
}

static void drawPauseMark(uint16_t *px, int x, int y) { /* two bars, titlebox light colour */
    const uint16_t c = (uint16_t)(palTitlebox()[3] | 0x8000u);
    for (int yy = 0; yy < 8; ++yy) for (int xx = 0; xx < 7; ++xx) {
        if (xx == 3) continue;
        const int dx = x + xx, dy = y + yy;
        if (dx >= 0 && dx < 256 && dy >= hr_clip_y0 && dy < hr_clip_y1) px[dy * 256 + dx] = c;
    }
}

static void drawRow(uint16_t *px) {
    HT_PROF(8, 1);
    hr_surface_t s = surface(px);
    hr_fill_background(s, &T.bgBottom, rect(0, T.rowY0, 256, T.rowY1 - T.rowY0)); HT_PROF(0, (T.rowY1 - T.rowY0) * 256);
    const uint32_t count = stripCount();
    const int realCurPos = (T.rowPos + 32) / ROW_SPACING;
    const int offset = realCurPos * ROW_SPACING - T.rowPos;
    const int boxY = T.geom.titleboxRenderY;
    for (int pos = realCurPos - VISIBLE; pos <= realCurPos + VISIBLE; ++pos) {
        if (pos < 0 || (uint32_t)pos >= count + TRAILING_EMPTY) continue;
        int x = BOX_X + pos * ROW_SPACING, ix = ICON_X + pos * ROW_SPACING;
        if (offset >= 22 && offset <= 32 && (pos == realCurPos || pos == realCurPos - 1)) {
            const int adjust = pos == realCurPos ? (offset - 22) * 7 / 10 : -((10 - (offset - 22)) * 7 / 10);
            x += adjust; ix += adjust;
        } else if (pos < realCurPos) { x -= SIDE_SHIFT; ix -= SIDE_SHIFT; }
        else if (pos > realCurPos) { x += SIDE_SHIFT; ix += SIDE_SHIFT; }
        x -= T.rowPos; ix -= T.rowPos;
        if ((uint32_t)pos < count) {
            blit4(px, &T.box, 0, 64, 64, x, boxY, 0);
            const uint32_t ci = stripCatalogueIndex((uint32_t)pos);
            const HomeIconEntry *icon = iconFor(ci);
            if (icon) blitIcon(px, icon->icon, icon->palette, ix, boxY + ICON_DY);
            if (T.haveLaunch && ci == T.launch->catalogueIndex) drawPauseMark(px, x + 52, boxY + 4);
        } else {
            blit4(px, &T.box, 1, 64, 64, x, boxY, 0);
        }
        pollInput();
    }
    /* Focus frame and start text (DSi theme: static frame 0). */
    blit4(px, &T.startBorder, 0, T.geom.startBorderSpriteW, T.geom.startBorderSpriteH, BOX_X, T.geom.startBorderRenderY, 0);
    blit4(px, &T.startBorder, 0, T.geom.startBorderSpriteW, T.geom.startBorderSpriteH, BOX_X + T.geom.startBorderSpriteW, T.geom.startBorderRenderY, 1);
    /* start_text frames follow TWiLight's language order (0 ja, 1 en, ...); English until
     * the launch record carries the GUI language. */
    blit4(px, &T.startText, START_TEXT_FRAME, 64, 16, BOX_X, T.geom.startTextRenderY, 0);
    pollInput();
}

static const char *focusedLabel(void) {
    const shc_page_item_t *item = hf_selected_item(&T.flow);
    if (item) return item->label;
    if (rowView() == HF_RECENT && !T.flow.recentCount) return "No recent games";
    if (!T.haveCatalogue) return T.haveLaunch ? T.launch->title : "No catalogue";
    return "";
}

static void drawLabel(uint16_t *px) {
    hr_surface_t s = surface(px);
    const int y = T.geom.titleboxTextY, w = T.geom.titleboxTextW, x0 = (256 - w) / 2;
    hr_fill_background(s, &T.bgBottom, rect(0, y, 256, LABEL_H)); HT_PROF(0, LABEL_H * 256);
    const char *label = focusedLabel();
    const int width = hr_text_width(&T.font, label, (uint16_t)w);
    hr_draw_text_ellipsis_palette(s, &T.font, (int16_t)(x0 + (w - width) / 2), (int16_t)y, label, palTitlebox(), rect(0, y, 256, LABEL_H), (uint16_t)w);
    pollInput();
}

/* The controller hides the selected item while a confirmation is open; the
 * dialog still has to name the candidate, so read it from the page the
 * candidate was taken from, verified by catalogue index. */
static const char *candidateLabel(void) {
    const home_flow_t *f = &T.flow;
    if (!f->candidateValid || !f->pageReady) return "";
    const uint32_t slot = f->candidateIndex % SHC_PAGE_ENTRIES;
    if (f->candidateIndex / SHC_PAGE_ENTRIES != f->loadedPage || slot >= f->pageData.item_count) return "";
    const shc_page_item_t *item = &f->pageData.items[slot];
    return item->catalogue_index == f->candidateIndex ? item->label : "";
}

/* Only the panel rows (PANEL_Y0..192) ever change after the first frame; a
 * live top band is therefore 92 rows, not 192. */
static void drawTop(uint16_t *px, int wholeScreen) {
    HT_PROF(9, 1);
    hr_surface_t s = surface(px);
    const int y0 = wholeScreen ? 0 : PANEL_Y0;
    hr_fill_background(s, &T.bgTop, rect(0, y0, 256, 192 - y0)); HT_PROF(0, (192 - y0) * 256);
    pollInput();
    const hr_rect_t clip = rect(0, 0, 256, 192);
    char line[96]; char *w;
    if (T.confirmOpen) {
        const int closing = T.confirmOpen == 2;
        hr_draw_text_palette(s, &T.font, 16, 104, closing ? "Close game" : "Switch game", palDialog(), clip, 224);
        hr_draw_text_ellipsis_palette(s, &T.font, 16, 122, closing ? (T.haveLaunch ? T.launch->title : "current game") : candidateLabel(), palDialog(), clip, 224);
        pollInput();
        const int accept = hf_confirm_choice(&T.flow) == HF_CONFIRM_ACCEPT;
        hr_draw_text_palette(s, &T.font, 16, 146, accept ? "  Cancel" : "> Cancel", palDialog(), clip, 100);
#ifdef HOME_SWITCH
        /* Switching closes the paused game too, so it says so the same way. */
        hr_draw_text_palette(s, &T.font, 128, 146, closing ? (accept ? "> Close" : "  Close") : (accept ? "> Switch" : "  Switch"), palDialog(), clip, 100);
        hr_draw_text_ellipsis_palette(s, &T.font, 16, 168,
                             closing ? (T.unavailableNote ? "Close is not available" : "Unsaved progress will be lost")
                                     : (T.unavailableNote ? switchRefusalText() : "Paused game closes, progress lost"),
                             palDialog(), clip, 224);
#else
        if (closing) hr_draw_text_palette(s, &T.font, 128, 146, accept ? "> Close" : "  Close", palDialog(), clip, 100);
        else hr_draw_text_palette(s, &T.font, 128, 146, accept ? "> Accept" : "  Accept", palDialog(), clip, 100);
        hr_draw_text_palette(s, &T.font, 16, 168,
                             closing ? (T.unavailableNote ? "Close is not available" : "Unsaved progress will be lost")
                                     : (T.unavailableNote ? "Switching is not available yet" : "B keeps the paused game"),
                             palDialog(), clip, 224);
#endif
    } else {
        w = put(line, "Paused  ");
        put(w, T.haveLaunch ? T.launch->title : "current game");
        if (T.haveLaunch && (T.launch->flags & HOME_LAUNCH_FLAG_ICON)) {
            blitIcon(px, T.launch->icon, T.launch->palette, 8, 146);
            hr_draw_text_ellipsis_palette(s, &T.font, 46, 150, line, palOverlay(), clip, 202);
        } else {
            hr_draw_text_ellipsis_palette(s, &T.font, 8, 150, line, palOverlay(), clip, 240);
        }
        if (hf_view(&T.flow) == HF_RECENT) {
            w = put(line, "Recent  ");
            if (T.flow.recentCount) { w = putDec(w, T.flow.recentCursor + 1); w = put(w, " of "); putDec(w, T.flow.recentCount); }
            else put(w, "empty");
        } else if (T.haveCatalogue) {
            w = put(line, "Browse  page "); w = putDec(w, hf_page_index(&T.flow) + 1); w = put(w, " of "); w = putDec(w, shc_page_count(&T.cat));
            if (T.haveLaunch && T.launch->catalogueIndex == HOME_LAUNCH_NO_INDEX) put(w, "  (paused game not in catalogue)");
        } else put(line, "Browse unavailable  B resumes");
        hr_draw_text_ellipsis_palette(s, &T.font, 8, 172, line, palOverlay(), clip, 240);
    }
    pollInput();
}

/* Read-only CP15 report: which protection region covers an address and whether
 * that region is cacheable. Nothing is written to CP15 and no policy changes;
 * this only records the mapping the paused game already had, because the cost
 * per memory transaction in the hold is what decides whether the render fits a
 * frame. Result: bit0 D-cache on, bit1 I-cache on, bit2 region found,
 * bits4-7 region number, bit8 region D-cacheable, bit9 region I-cacheable,
 * bit10 region bufferable. Zero means "not measured". */
#if defined(ARM9) && !defined(HOME_THEMED_HOST_TEST)
__attribute__((target("arm"))) static uint32_t cacheReport(uint32_t address) {
    uint32_t control, dcache, icache, buffer, region[8];
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(control));
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 0" : "=r"(dcache));
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 1" : "=r"(icache));
    __asm__ volatile("mrc p15, 0, %0, c3, c0, 0" : "=r"(buffer));
    __asm__ volatile("mrc p15, 0, %0, c6, c0, 0" : "=r"(region[0]));
    __asm__ volatile("mrc p15, 0, %0, c6, c1, 0" : "=r"(region[1]));
    __asm__ volatile("mrc p15, 0, %0, c6, c2, 0" : "=r"(region[2]));
    __asm__ volatile("mrc p15, 0, %0, c6, c3, 0" : "=r"(region[3]));
    __asm__ volatile("mrc p15, 0, %0, c6, c4, 0" : "=r"(region[4]));
    __asm__ volatile("mrc p15, 0, %0, c6, c5, 0" : "=r"(region[5]));
    __asm__ volatile("mrc p15, 0, %0, c6, c6, 0" : "=r"(region[6]));
    __asm__ volatile("mrc p15, 0, %0, c6, c7, 0" : "=r"(region[7]));
    uint32_t flags = (control >> 2 & 1u) | ((control >> 12 & 1u) << 1);
    for (int i = 7; i >= 0; --i) {           /* highest numbered enabled match wins */
        if (!(region[i] & 1u)) continue;
        const uint32_t size = (region[i] >> 1) & 31u;
        if (size < 11u) continue;            /* 4 KiB is the smallest legal region */
        const uint32_t base = region[i] & 0xFFFFF000u;
        const uint32_t span = size >= 31u ? 0xFFFFFFFFu : (2u << size) - 1u;
        if (address >= base && address - base <= span) {
            flags |= 4u | ((uint32_t)i << 4) | ((dcache >> i & 1u) << 8)
                   | ((icache >> i & 1u) << 9) | ((buffer >> i & 1u) << 10);
            break;
        }
    }
    return flags;
}
#else
static uint32_t cacheReport(uint32_t address) { (void)address; return 0; }
#endif

/* Everything drawTop draws is a function of these values and of things fixed for
 * the whole hold (the paused title, its icon, the catalogue size). A cursor move
 * inside one page changes none of them, yet it marks the panel dirty, so the
 * panel was being repainted to produce exactly the pixels already on screen on
 * about two frames in five of a navigation. Comparing the signature skips the
 * repaint only when the output is provably identical; it never skips a frame
 * whose content differs. */
static uint32_t topSignature(void) {
    const home_flow_t *f = &T.flow;
    uint32_t v[8]; unsigned n = 0;
    v[n++] = (uint32_t)T.confirmOpen;
    if (T.confirmOpen) {   /* the dialog names the candidate and offers a choice */
        v[n++] = (uint32_t)hf_confirm_choice(f);
        v[n++] = (uint32_t)T.unavailableNote;
#ifdef HOME_SWITCH
        v[n++] = (uint32_t)switchRefusal;   /* the refusal line names its reason */
#endif
        v[n++] = f->candidateIndex;
        v[n++] = f->loadedPage;
        v[n++] = (uint32_t)f->candidateValid;
        v[n++] = (uint32_t)f->pageReady;
    } else {               /* the panel names the paused game and the position */
        v[n++] = (uint32_t)hf_view(f);
        v[n++] = f->recentCursor;
        v[n++] = f->recentCount;
        v[n++] = (uint32_t)hf_page_index(f);
    }
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t w = v[i];
        for (unsigned b = 0; b < 4; ++b) { h = (h ^ (w & 0xFFu)) * 16777619u; w >>= 8; }
    }
    return h;
}

#ifdef HOME_THEMED_HOST_TEST
/* Redraw the top panel into a caller-supplied buffer: the oracle uses it to
 * prove that a frame whose panel repaint was skipped holds exactly the pixels
 * a repaint would have produced. */
void homeThemedRedrawTopForTest(uint16_t *dst);
void homeThemedRedrawTopForTest(uint16_t *dst) { drawTop(dst, 1); }
#endif

/* ---- remembered Home state ------------------------------------------------
 * The supervisor zeroes the payload's BSS on every entry, so anything that must
 * survive between entries lives in its own block at the top of the BSS region.
 * It is bound to the suspended game's identity: the first Home of a session
 * focuses that game, later ones reopen where the player left Home. A block that
 * fails any check is rebuilt rather than trusted. */
static uint32_t sessionChecksum(const HomeSession *h) {
    const uint32_t *w = (const uint32_t *)(const void *)h;
    const unsigned n = offsetof(HomeSession, checksum) / 4u;
    uint32_t v = 2166136261u;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t x = w[i];
        for (unsigned b = 0; b < 4; ++b) { v = (v ^ (x & 0xFFu)) * 16777619u; x >>= 8; }
    }
    return v;
}

static HomeSession *sessionBlock(void) { return HT_PTR(HomeSession, HOME_SESSION_BASE); }

static int sessionMatches(const HomeSession *h, uint32_t lo, uint32_t hi) {
    return h->magic == HOME_SESSION_MAGIC && h->version == 1u && h->bytes == sizeof(HomeSession)
        && h->identityLo == lo && h->identityHi == hi && h->checksum == sessionChecksum(h);
}

static void sessionStore(void) {
    HomeSession *h = sessionBlock();
    if (h->magic != HOME_SESSION_MAGIC) return;   /* not ours this entry */
    const home_flow_t *f = &T.flow;
    const hf_view_t v = rowView();
    h->view = (v == HF_RECENT) ? 1u : 0u;
    h->browsePage = f->browsePage;
    h->browseCursor = f->browseCursor;
    h->recentCursor = f->recentCursor;
    h->rowPos = T.rowTarget;   /* settled position, not a mid-flight pose */
    h->checksum = sessionChecksum(h);
}


#if HOME_CARD
static void cardBackdropBase(uint16_t *pixels) {
    hr_fill_background(surface(pixels),&T.bgTop,rect(0,0,256,192));
}
#include "home_card.inc"
#endif

/* ---- entry points --------------------------------------------------------- */
int homeThemedBegin(HomeThemedContext *ctx) {
    if (!ctx || ctx->magic != HOME_THEMED_CTX_MAGIC || !ctx->top || !ctx->bottom) return HOME_THEMED_BAD_CTX;
    const uint32_t beginStart = htClock(ctx);
    memset(&T, 0, sizeof(T));
    hr_clip_rows(0, 192);
    T.ctx = ctx; T.mailbox = ctx->mailbox;
    ctx->action = HOME_THEMED_NONE; ctx->reason[0] = 0;
#ifdef HOME_SWITCH
    HT_PTR(HomeSwitchRequest, HOME_SWITCH_BASE)->magic = 0;   /* no request survives into a new entry */
    switchRefusal = SW_OK;
#endif
    const int packStatus = bindPack(ctx);
    if (packStatus == HOME_THEMED_BAD_PACK || packStatus == HOME_THEMED_BAD_THEME) { ctx->status = (uint32_t)packStatus; return packStatus; }
    ctx->status = (uint32_t)packStatus;
    const HomeLaunchRecord *l = ctx->launch ? HT_PTR(const HomeLaunchRecord, ctx->launch) : NULL;
    uint32_t currentIndex = HOME_LAUNCH_NO_INDEX; uint64_t identity = 0; const char *title = NULL;
    const uint16_t *recent = NULL; uint32_t recentCount = 0;
    if (l && l->magic == HOME_LAUNCH_MAGIC && l->version == HOME_LAUNCH_VERSION && l->bytes == sizeof(*l)) {
        T.launch = l; T.haveLaunch = 1;
        currentIndex = l->catalogueIndex; identity = ((uint64_t)l->identityHi << 32) | l->identityLo; title = l->title;
        recent = l->recent; recentCount = l->recentCount <= HOME_LAUNCH_RECENT ? l->recentCount : HOME_LAUNCH_RECENT;
        T.launchSeal = launchRecordSeal(l);
        HomeIconEntry *cur = (HomeIconEntry *)T.currentIconEntry;
        cur->flags = HOME_ICON_PRESENT; memcpy(cur->icon, l->icon, sizeof(cur->icon)); memcpy(cur->palette, l->palette, sizeof(cur->palette));
    } else if (ctx->status == HOME_THEMED_OK) { ctx->status = HOME_THEMED_BAD_LAUNCH; setReason(ctx, "no launch record"); }
    home_flow_callbacks_t cb = {cbEvent, cbPage, cbCancelPage, cbPreview, cbCancelPreview, cbReval, NULL};
    hf_init(&T.flow, T.haveCatalogue ? &T.cat : NULL, currentIndex, identity, title, recent, recentCount, cb);
    T.prevKeys = ctx->keys & KEY_MASK;
    T.rearm = T.prevKeys & HOME_ACTION_KEYS;   /* the hotkey combo must be released before it acts */
    hf_enter(&T.flow, (uint16_t)T.prevKeys);
    settle();
    {   /* First Home of a session focuses the suspended game, as hf_init left it.
         * A later Home reopens where this session's Home was last left. */
        HomeSession *h = sessionBlock();
        const uint32_t lo = (uint32_t)(identity & 0xFFFFFFFFu), hi = (uint32_t)(identity >> 32);
        if (sessionMatches(h, lo, hi) && h->entries) {
            if (hf_restore_position(&T.flow, h->view ? HF_RECENT : HF_BROWSE,
                                    h->browsePage * SHC_PAGE_ENTRIES + h->browseCursor,
                                    h->recentCursor)) {
                settle();
                ctx->sessionRestored = 1u;
            }
        } else {
            memset(h, 0, sizeof(*h));
            h->magic = HOME_SESSION_MAGIC; h->version = 1u; h->bytes = sizeof(HomeSession);
            h->identityLo = lo; h->identityHi = hi;
        }
        if (h->entries != 0xFFFFFFFFu) ++h->entries;
        ctx->sessionEntries = h->entries;
        sessionStore();
    }
    T.rowTarget = T.rowPos = (int)stripCursor() * ROW_SPACING;   /* opens at its destination, no staged slide */
#ifdef HOME_SERVED_READ
    /* The served-read record sits after the launch record in the menu image tail;
     * the ARM7's command word is the mailbox word before the key word. */
    hsrBegin(ctx->launch ? ctx->launch + (HOME_CATALOGUE_IO_OFFSET - HOME_LAUNCH_OFFSET) : 0u,
             ctx->mailbox ? ctx->mailbox - 4u : 0u, T.haveCatalogue ? T.catBytes : NULL, T.haveCatalogue ? T.catLen : 0u);
    servedFocus = stripCatalogueIndex(stripCursor());   /* the entry focus is not a navigation */
#endif
    drawTop(HT_PTR(uint16_t, ctx->top), 1);
    {   /* whole bottom background first: the frame buffer holds stale pixels */
        uint16_t *px = HT_PTR(uint16_t, ctx->bottom);
        hr_fill_background(surface(px), &T.bgBottom, rect(0, 0, 256, 192));
    }
    drawLabel(HT_PTR(uint16_t, ctx->bottom));
    drawRow(HT_PTR(uint16_t, ctx->bottom));
    T.dirtyRow = T.dirtyLabel = T.dirtyTop = 0;
    T.topSig = topSignature();
    ctx->dirtyTop0 = 0; ctx->dirtyTop1 = 192; ctx->dirtyBottom0 = 0; ctx->dirtyBottom1 = 192;
    ctx->renders = 1;
    htPhase(ctx, 5u, beginStart);
    ctx->version = 2u; ctx->transitionBrightness = 0;
    ctx->frameMemory = (uint16_t)cacheReport(ctx->bottom);              /* where the pixels are written */
    ctx->codeMemory = (uint16_t)cacheReport((uint32_t)HOME_PAYLOAD_BASE); /* where this code is fetched */
#if HOME_CARD
    cardBegin(ctx);
    if (cardCapture.result == HC_FAIL_RESTORE) return HOME_THEMED_BAD_CTX;
#endif
    return HOME_THEMED_OK;
}

static void fire(uint32_t key) {
    const uint16_t held = (uint16_t)(T.prevKeys);
    if (key & KEY_LEFT) hf_action(&T.flow, HF_LEFT, held);
    else if (key & KEY_RIGHT) hf_action(&T.flow, HF_RIGHT, held);
    else if (key & KEY_UP) hf_action(&T.flow, HF_UP, held);
    else if (key & KEY_DOWN) hf_action(&T.flow, HF_DOWN, held);
    settle();
}

int homeThemedFrame(HomeThemedContext *ctx) {
    if (!ctx || ctx->magic != HOME_THEMED_CTX_MAGIC) return HOME_THEMED_BAD_CTX;
#if HOME_CARD
    if (ctx->keys == 0x20000000u) return cardFinishResume(ctx);
    if (ctx->keys == 0x80000000u) return cardLeave(ctx);
    if (ctx->keys & 0x40000000u) {
        if (cardReady && !cardActive) cardEnter(ctx);
        return HOME_THEMED_OK; /* owner installs the card before lifting darkness */
    }
    if (cardReady && !cardActive) cardEnter(ctx);
#endif
    const uint32_t keys = ctx->keys & KEY_MASK;
    T.ctx = ctx;
    const uint32_t phaseStart = htClock(ctx);
    /* Edges: against the last state seen (frame sample or in-render poll),
     * plus presses that began and ended while the previous frame rendered. */
    const uint32_t pressed = (keys & ~T.prevKeys) | T.latched;
    T.latched = 0;
    T.prevKeys = keys; /* hf_action reads this as the held mask */
    ++ctx->frames;
    ctx->action = HOME_THEMED_NONE;
    ctx->dirtyTop0 = ctx->dirtyTop1 = ctx->dirtyBottom0 = ctx->dirtyBottom1 = 0;
#if HOME_CARD
    if(cardActive) {
        unsigned hotkey=(keys&644u)==644u;
        if(hotkey && !cardHotkeyHeld && !T.action) {
            hf_action(&T.flow,HF_HOME_KEY,(uint16_t)keys);settle();
        }
        cardHotkeyHeld=hotkey;
        cardAdvance();
        if(cardDelayResume((unsigned)T.action))return HOME_THEMED_OK;
    }
#endif
    /* A hand-off already reported is final: no later sample may replace a
     * confirmed Close with Resume or the legacy menu, or the reverse. */
#ifdef HOME_SERVED_READ
    hsrPoll();
    if (T.action) { if (!hsrHoldForAction()) ctx->action = (uint32_t)T.action; return HOME_THEMED_OK; }
#else
    if (T.action) { ctx->action = (uint32_t)T.action; return HOME_THEMED_OK; }
#endif
    if (!keys) hf_release(&T.flow, 0);

    /* ---- one semantic command per sample --------------------------------
     * The old dispatch ran direction, then A, then B, then SELECT, each with a
     * settle between them, so a single sample could navigate and then act on
     * where it had just navigated to. Right+A on a displayed Cancel moved the
     * choice to Accept and activated it, starting validation without Confirm
     * ever being shown, and A+B opened a dialog and cancelled it in one sample.
     *
     * Now exactly one command is chosen, from the view as it was BEFORE the
     * sample, with B ahead of A and every action ahead of navigation. The other
     * presses in that sample are discarded rather than queued, so a cancel can
     * never be followed by an unintended activation. A short press latched by
     * an in-render poll still acts, which is the case latching exists for.
     *
     * A key held across an ownership change (the view changing under it) must
     * be released before it can act again, so a held A cannot carry into the
     * dialog it just opened. */
    const hf_view_t viewAtSample = hf_view(&T.flow);
    T.rearm &= keys;                       /* released keys become usable again */
    const uint32_t usable = pressed & ~T.rearm;
    const uint32_t dirs = usable & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN);

    uint32_t command = 0;
    if (usable & KEY_B) command = KEY_B;             /* cancel and resume win */
    else if (usable & KEY_A) command = KEY_A;
    else if (usable & KEY_X) command = KEY_X;
    else if (usable & KEY_START) command = KEY_START;
    else if (usable & KEY_SELECT) command = KEY_SELECT;
    else if (dirs) command = dirs;

    if (command & (KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN)) {
        T.repeatKey = command; T.repeatTimer = REPEAT_DELAY; fire(command);
    } else {
        /* A direction that lost this sample still arms its repeat, so holding it
         * scrolls after the normal delay instead of being ignored. */
        if (dirs) { T.repeatKey = dirs; T.repeatTimer = REPEAT_DELAY; }
        else if (!command && T.repeatKey && (keys & T.repeatKey)) {
            if (--T.repeatTimer <= 0) { T.repeatTimer = REPEAT_RATE; fire(T.repeatKey); }
        } else if (!(keys & T.repeatKey)) T.repeatKey = 0;

        if (command == KEY_B) { hf_action(&T.flow, HF_B, (uint16_t)keys); settle(); }
        else if (command == KEY_A) { hf_action(&T.flow, HF_A, (uint16_t)keys); settle(); }
        else if (command == KEY_X) { if (!T.flow.inputGate) T.action = HOME_THEMED_LEGACY; }
        else if (command == KEY_START) { hf_action(&T.flow, HF_TOUCH_CLOSE, (uint16_t)keys); settle(); }  /* Close the suspended game: opens its confirmation */
        else if (command == KEY_SELECT) {
            hf_action(&T.flow, viewAtSample == HF_RECENT ? HF_TOUCH_BROWSE : HF_TOUCH_RECENT, (uint16_t)keys);
            settle();
        }
    }
    /* Ownership changed under whatever is still held: re-arm it. */
    if (hf_view(&T.flow) != viewAtSample) T.rearm |= keys & HOME_ACTION_KEYS;
    if (T.action) { /* Resume, confirmed Close or the legacy hand-off: nothing was drawn */
#if HOME_CARD
        if(cardDelayResume((unsigned)T.action))return HOME_THEMED_OK;
#endif
#ifdef HOME_SERVED_READ
        if (!hsrHoldForAction())   /* a read in flight completes before the hand-off */
#endif
        ctx->action = (uint32_t)T.action;
        htPhase(ctx, 0u, phaseStart);
        return HOME_THEMED_OK;
    }

    T.rowTarget = (int)stripCursor() * ROW_SPACING;
#ifdef HOME_SERVED_READ
    {   /* A focus move by the player asks for that title's entry and path from SD. */
        const uint32_t focus = stripCatalogueIndex(stripCursor());
        if (focus != servedFocus && focus != HOME_LAUNCH_NO_INDEX) { servedFocus = focus; hsrWant(focus); }
    }
#endif
    if (T.rowPos != T.rowTarget) { T.rowPos = follow(T.rowPos, T.rowTarget); T.dirtyRow = 1; }
    if (T.dirtyTop) { const uint32_t sig = topSignature(); if (sig == T.topSig) T.dirtyTop = 0; else T.topSig = sig; }
#if HOME_CARD
    if (cardActive) {
        /* The paused game remains on top. Dialog controls own the lower screen. */
        if (T.confirmOpen || T.unavailableNote) {
            if (T.dirtyTop || !cardPanel) {
                drawTop(HT_PTR(uint16_t, ctx->bottom), 1);
                ctx->dirtyBottom0=0;ctx->dirtyBottom1=192;++ctx->renders;
            }
            cardPanel=1;T.dirtyLabel=T.dirtyRow=0;
        } else if (cardPanel) {
            uint16_t *px=HT_PTR(uint16_t,ctx->bottom);
            hr_fill_background(surface(px),&T.bgBottom,rect(0,0,256,192));
            drawLabel(px);drawRow(px);ctx->dirtyBottom0=0;ctx->dirtyBottom1=192;
            cardPanel=0;++ctx->renders;
        }
        T.dirtyTop=0;
    }
#endif
    if (T.dirtyTop) { drawTop(HT_PTR(uint16_t, ctx->top), 0); ctx->dirtyTop0 = PANEL_Y0; ctx->dirtyTop1 = 192; }
    int b0 = 192, b1 = 0;
    if (T.dirtyLabel) { drawLabel(HT_PTR(uint16_t, ctx->bottom)); if (T.geom.titleboxTextY < b0) b0 = T.geom.titleboxTextY; if (T.geom.titleboxTextY + LABEL_H > b1) b1 = T.geom.titleboxTextY + LABEL_H; }
    if (T.dirtyRow) { drawRow(HT_PTR(uint16_t, ctx->bottom)); if (T.rowY0 < b0) b0 = T.rowY0; if (T.rowY1 > b1) b1 = T.rowY1; }
    if (b1 > b0) { ctx->dirtyBottom0 = (uint16_t)b0; ctx->dirtyBottom1 = (uint16_t)b1; }
    if (T.dirtyTop || T.dirtyLabel || T.dirtyRow) sessionStore();   /* remember what the player sees */
    if (T.dirtyTop || T.dirtyLabel || T.dirtyRow) ++ctx->renders;
    htPhase(ctx, T.dirtyTop ? (T.confirmOpen ? 4u : 3u) : T.dirtyLabel ? 2u : T.dirtyRow ? 1u : 0u, phaseStart);
    T.dirtyTop = T.dirtyLabel = T.dirtyRow = 0;
    return HOME_THEMED_OK;
}
