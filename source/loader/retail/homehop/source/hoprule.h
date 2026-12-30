/* hoprule.h - THE RULE FOR SAVES (lanes/SWITCH/SAVES.md), alone: may a game that waits on the card come back?
 * It holds in its memory what its save was when it left, and where on the card that save lies. It comes back only if the path it was started with
 * still leads to the same file, in the same clusters, with the same bytes. Else its next save would be written over a newer one, or into a file
 * that is no longer its save. In doubt: no. Nothing here writes.
 * Included by hop7.c (the second processor: no library routines, no division, no 64 bits), by the menu (homeWaits.cpp), which looks before a start
 * whether the game will go on, and by lanes/SWITCH/tests/rule.c, which runs it on ordinary card pictures. All give: static bool ruleRead(uint32_t sector, void *to, uint32_t bytes); and uint32_t ruleFat[128]. */
#ifndef HOPRULE_H
#define HOPRULE_H
#include "home_hop.h"

static void words(volatile uint32_t *to, const volatile uint32_t *from, unsigned n) { while (n--) *to++ = *from++; }
static bool sameWords(const uint32_t *a, const uint32_t *b, unsigned n) { while (n--) if (a[n] != b[n]) return false; return true; }
/* 64 bits. Each half turns AND multiplies in every step, by other numbers: until n22 one half only turned and the other only added, and a change of a top
 * bit with its answer in the next word went unseen every time (tests/stamp.c). The same two halves as the packing's (lanes/Z2). */
static void stamp(uint32_t *s, const uint32_t *w, uint32_t words)
{
    uint32_t a = s[0], b = s[1];
    while (words--) { const uint32_t v = *w++; a = ((a >> 13 | a << 19) ^ v) * 0x030004BBu; b = ((b >> 19 | b << 13) + v + 1u) * 0xC2B2AE3Du; }
    s[0] = a; s[1] = b;
}

/* Over all that says what the pieces are and whose: the table, the paths, the number of sectors. */
static void sealOf(uint32_t s[2], const uint32_t *t, const HopPaths *paths, const HopOthers *others, uint32_t done)
{
    s[0] = s[1] = HOP_HEAD_MAGIC;
    stamp(s, t, HOP_TABLE_WORDS); stamp(s, (const uint32_t *)paths, 128u); stamp(s, (const uint32_t *)others, 128u); stamp(s, &done, 1u);
}

static bool ruleBad;                                           /* the card could not be read: that says nothing about the save */
static bool look(uint32_t sector, void *to, uint32_t bytes) { if (ruleRead(sector, to, bytes)) return true; ruleBad = true; return false; }
/* The card's own order: FAT32, 512 bytes a sector, read only. */
#define RULE_END 0x0FFFFFF8u
static uint32_t fatStart, clusterStart, clusterSectors, rootCluster, volume, fatHeld;
#define RULE_READ 8u                                            /* sectors at once */
#ifdef RULE_PART_AT                                            /* our own: Home may still stand, and all other memory is its */
#define rulePart ((uint32_t *)RULE_PART_AT)
_Static_assert(RULE_READ * 512u <= HOP_REC_AT - HOP_SPARE_AT, "a page");
#else
static uint32_t rulePart[RULE_READ * 512u / 4u] __attribute__((aligned(32)));
#endif
static uint32_t rule16(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8; }
static uint32_t rule32(const uint8_t *b) { return rule16(b) | rule16(b + 2) << 16; }
/* The folder looked into last, by its name, and which sectors of a folder lie in rulePart: most of what is looked for lies in one. Only from one volumeRead to the next. */
static char folderPath[44];
static uint32_t folderLong, folderHeld, partHeld;
static bool volumeRead(void)
{
    const uint8_t *b = (const uint8_t *)ruleFat;
    fatHeld = folderHeld = partHeld = 0;
    if (!look(0, ruleFat, 512u)) return false;
    uint32_t p = 0;
    if (!(b[82] == 'F' && b[85] == '3')) {                     /* a partition table first */
        p = rule32(b + 454);
        if (!look(p, ruleFat, 512u)) return false;
    }
    if (b[11] != 0 || b[12] != 2 || b[82] != 'F' || b[85] != '3' || !b[13]) return false;
    clusterSectors = b[13];
    fatStart = p + rule16(b + 14);
    clusterStart = fatStart + b[16] * rule32(b + 36);
    rootCluster = rule32(b + 44);
    volume = rule32(b + 67);
    return rootCluster >= 2u;
}
static uint32_t nextCluster(uint32_t c)                        /* 0: could not be read */
{
    const uint32_t s = fatStart + (c >> 7);
    if (s != fatHeld) { fatHeld = 0; if (!look(s, ruleFat, 512u)) return 0; fatHeld = s; }
    return ruleFat[c & 127u] & 0x0FFFFFFFu;
}
static uint32_t sectorOf(uint32_t c) { return clusterStart + (c - 2u) * clusterSectors; }

/* cluster and bytes given; a stamp of the clusters it lies in and, if asked for, of what is in it. In steps: one reading of up to RULE_READ sectors, or
 * one cluster. 0: no, 1: there is more, 2: done */
static struct { HopFile *f; uint32_t c, left, n, at; bool content; } on;      /* n, at: what is still to be read of cluster c */
static void stampBegin(HopFile *f, bool content)
{
    f->chain[0] = f->bytes; f->chain[1] = 0x484F5046u; f->sum[0] = f->bytes; f->sum[1] = 0x53415645u;
    on.f = f; on.content = content; on.c = f->cluster; on.left = (f->bytes + 511u) >> 9; on.n = 0;
    if (on.c < 2u) on.left = 0;                                /* a game without a save */
}
static uint32_t stampOn(void)
{
    HopFile *f = on.f;
    if (on.n) {
        const uint32_t k = on.n < RULE_READ ? on.n : RULE_READ;
        partHeld = 0;
        if (!look(on.at, rulePart, k << 9)) return 0;
        stamp(f->sum, rulePart, k << 7);
        on.n -= k; on.at += k;
        if (on.n) return 1u;
    } else {
        if (!on.left) return 2u;
        if (on.c < 2u || on.c >= RULE_END) return 0;
        stamp(f->chain, &on.c, 1u);
        const uint32_t n = on.left < clusterSectors ? on.left : clusterSectors;
        on.left -= n;
        if (on.content) { on.n = n; on.at = sectorOf(on.c); return 1u; }
    }
    on.c = nextCluster(on.c);                                  /* of the last one too: a file that lies elsewhere now has given it back (0) */
    if (on.c < 2u) return 0;
    if (on.left) return 1u;
    const uint32_t c = on.c >= RULE_END ? RULE_END : on.c;
    stamp(f->chain, &c, 1u);
    return 2u;
}
static bool fileStamp(HopFile *f, bool content)
{
    uint32_t r;
    stampBegin(f, content);
    do r = stampOn(); while (r == 1u);
    return r != 0;
}

/* One name of a path in a folder. Long names as they are written there (UTF-16, last piece first), short ones as NAME.EXT; a to z as A to Z,
 * every other letter as it is. */
#ifndef RULE_NAME_HERE                                          /* (the hop has it outside its own file) */
static uint16_t ruleName[256];
#endif
static unsigned ruleNameLong;
static uint32_t upper(uint32_t c) { return c - 'a' < 26u ? c - 32u : c; }
static bool nameFrom(const char **path)                        /* the next part of it, UTF-8 */
{
    const uint8_t *p = (const uint8_t *)*path;
    unsigned n = 0;
    while (*p && *p != '/') {
        uint32_t c = *p++, more = c < 0x80u ? 0u : c < 0xC0u ? 9u : c < 0xE0u ? 1u : c < 0xF0u ? 2u : c < 0xF8u ? 3u : 9u;
        if (more == 9u) return false;
        if (more) c &= 0x3Fu >> more;
        while (more--) { if ((*p & 0xC0u) != 0x80u) return false; c = c << 6 | (*p++ & 0x3Fu); }
        if (n > 253u) return false;
        if (c >= 0x10000u) { ruleName[n++] = (uint16_t)(0xD7C0u + (c >> 10)); c = 0xDC00u | (c & 0x3FFu); }
        ruleName[n++] = (uint16_t)upper(c);
    }
    ruleNameLong = n;
    while (*p == '/') ++p;
    *path = (const char *)p;
    return n != 0;
}
static bool shortSame(const uint8_t *e)
{
    unsigned n = 0;
    for (unsigned i = 0; i < 8u && e[i] != ' '; ++i) if (n >= ruleNameLong || ruleName[n++] != upper(e[i])) return false;
    if (e[8] != ' ') { if (n >= ruleNameLong || ruleName[n++] != '.') return false; }
    for (unsigned i = 8; i < 11u && e[i] != ' '; ++i) if (n >= ruleNameLong || ruleName[n++] != upper(e[i])) return false;
    return n == ruleNameLong;
}
static bool longSame(const uint8_t *e, unsigned from)          /* the 13 letters of one piece of a long name */
{
    static const uint8_t at[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    for (unsigned i = 0; i < 13u; ++i) {
        const uint32_t c = rule16(e + at[i]), k = from + i;
        if (k < ruleNameLong ? upper(c) != ruleName[k] : c != (k == ruleNameLong ? 0u : 0xFFFFu)) return false;
    }
    return true;
}
static bool inFolder(uint32_t folder, HopEntry *out, bool *isFolder)
{
    unsigned want = 0, sum = 0;                                /* the piece of a long name that must come next; 99: all have come and are right */
    uint32_t c = folder;
    for (unsigned clusters = 0; clusters < 4096u; ++clusters) {      /* (a ring in a damaged card ends too) */
        if (c < 2u || c >= RULE_END) return false;
        for (uint32_t s = 0; s < clusterSectors; s += RULE_READ) {
            const uint32_t k = clusterSectors - s < RULE_READ ? clusterSectors - s : RULE_READ;
            if (partHeld != sectorOf(c) + s) { partHeld = 0; if (!look(sectorOf(c) + s, rulePart, k << 9)) return false; partHeld = sectorOf(c) + s; }
            for (const uint8_t *e = (const uint8_t *)rulePart, *end = e + (k << 9); e < end; e += 32) {
                if (!e[0]) return false;
                if (e[0] == 0xE5u) { want = 0; continue; }
                if ((e[11] & 0x3Fu) == 0x0Fu) {
                    const unsigned piece = e[0] & 0x3Fu;
                    if (e[0] & 0x40u) { want = piece && (piece - 1u) * 13u < ruleNameLong && ruleNameLong <= piece * 13u ? piece : 0u; sum = e[13]; }
                    if (!want || want == 99u || piece != want || e[13] != sum || !longSame(e, (piece - 1u) * 13u)) { want = 0; continue; }
                    want = want == 1u ? 99u : want - 1u;
                    continue;
                }
                unsigned own = 0;
                for (unsigned i = 0; i < 11u; ++i) own = (((own & 1u) << 7 | own >> 1) + e[i]) & 0xFFu;
                const bool hit = !(e[11] & 0x08u) && ((want == 99u && own == sum) || shortSame(e));
                want = 0;
                if (!hit) continue;
                out->cluster = rule16(e + 20) << 16 | rule16(e + 26); out->bytes = rule32(e + 28);
                out->when[0] = rule16(e + 22) << 16 | rule16(e + 24); out->when[1] = rule32(e + 14);      /* written (time, day), made */
                *isFolder = (e[11] & 0x10u) != 0;
                return true;
            }
        }
        c = nextCluster(c);
    }
    return false;
}
/* "sd:/a/b/c.nds": the file at its end. false: no such file, or the card could not be read. */
static bool atPath(const char *path, HopEntry *out)
{
    if (path[0] != 's' || path[1] != 'd' || path[2] != ':' || path[3] != '/') return false;
    unsigned n = 0, name = 0, same = 0;                        /* name: where the last one begins */
    while (n < HOP_PATH_BYTES && path[n]) if (path[n++] == '/') name = n;
    if (n == HOP_PATH_BYTES) return false;
    while (same < folderLong && path[same] == folderPath[same]) ++same;
    const char *const whole = path;
    uint32_t folder = rootCluster;
    if (folderHeld && same == name && same == folderLong) { folder = folderHeld; path += name; } else path += 4;
    for (;;) {
        bool isFolder;
        if (path == whole + name && name <= sizeof folderPath) { folderHeld = folder; folderLong = name; for (n = 0; n < name; ++n) folderPath[n] = whole[n]; }
        if (!nameFrom(&path) || !inFolder(folder, out, &isFolder)) return false;
        if (!*path) return !isFolder && out->cluster >= 2u;
        if (!isFolder) return false;
        folder = out->cluster ? out->cluster : rootCluster;
    }
}

/* THE OTHER FILES (lanes/SWITCH/ONCE.md). The loader's part writes to them too, by their first cluster alone: page, reset record and overlays are this
 * place's own; the note of what was found in the game, the picture of the memory and the screenshots are looked at like them. */
static void otherPathsAt(HopOthers *o, uint32_t k, const uint8_t *g)      /* g: the game's header */
{
    static const char *const at[HOP_F_COUNT] = { HOP_PAGE_PATH, HOP_RESET_PATH, HOP_OVER_PATH, "sd:/_nds/nds-bootstrap/patchOffsetCache/", "sd:/_nds/nds-bootstrap/ramDump.bin", "sd:/_nds/nds-bootstrap/screenshots.tar" };
    for (unsigned i = 0; i < sizeof *o / 4u; ++i) ((uint32_t *)o)[i] = 0;
    for (unsigned f = 0; f < HOP_F_COUNT; ++f) {
        char *p = o->path[f];
        unsigned n = 0;
        while (at[f][n]) { p[n] = at[f][n]; ++n; }
        if (f <= HOP_F_OVER) p[n - HOP_DIGIT] = (char)('1' + k);
        if (f != HOP_F_CACHE) continue;                        /* the game's code and its header's check word, as at every start (arm9 conf_sd.cpp) */
        const uint32_t check = g[0x15E] | (uint32_t)g[0x15F] << 8;
        for (unsigned i = 0; i < 4u; ++i) p[n++] = (char)g[0x0C + i];
        p[n++] = '-';
        for (unsigned i = 4; i--;) { const uint32_t d = check >> (4u * i) & 15u; p[n++] = (char)(d < 10u ? '0' + d : 'A' - 10u + d); }
        p[n++] = '.'; p[n++] = 'b'; p[n++] = 'i'; p[n] = 'n';
    }
}
/* `cluster`: where the loader's part has it. Fills what the head keeps. true: it is there, or the game has none. */
static bool otherThere(HopOther *t, uint32_t cluster, const char *path)
{
    HopEntry e;
    HopFile f;
    t->cluster = t->bytes = t->chain[0] = t->chain[1] = 0;
    if (cluster < 2u || cluster >= RULE_END) return true;
    if (!atPath(path, &e) || e.cluster != cluster) return false;
    f.cluster = t->cluster = cluster; f.bytes = t->bytes = e.bytes;
    if (!fileStamp(&f, false)) return false;
    words(t->chain, f.chain, 2);
    return true;
}
/* No save at all is a state of the save too: nothing may stand at its path, neither when the game leaves nor when it comes back. (Without a path of its
 * own the loader gives the game's.) */
static bool noSaveThere(const HopPaths *paths)
{
    HopEntry e;
    return sameWords((const uint32_t *)paths->game, (const uint32_t *)paths->save, HOP_PATH_BYTES / 4u) || !atPath(paths->save, &e);
}

/* LEAVING. files: what the loader says the game runs on; paths: the two it was started with (game, save). Fills the head's part of the rule.
 * content false: only whether it could wait at all (asked while Home stands), the save's bytes are read when it leaves. 0: yes. */
static uint32_t mayLeave(HopHead *h, const volatile HopFiles *files, const HopPaths *paths, bool content)
{
    h->save.cluster = files->saveCluster; h->save.bytes = files->saveBytes; h->rom.cluster = files->romCluster; h->rom.bytes = files->romBytes;
    if (h->rom.cluster < 2u) return HOP_NO_GAME;
    if (!volumeRead()) return HOP_NO_FAT;
    h->volume = volume;
    if (!atPath(paths->game, &h->romAt) || h->romAt.cluster != h->rom.cluster) return HOP_NO_GAME;
    if (h->save.cluster >= 2u && h->save.bytes ? !atPath(paths->save, &h->saveAt) || h->saveAt.cluster != h->save.cluster : !noSaveThere(paths)) return HOP_NO_GAME;
    return fileStamp(&h->save, content) && fileStamp(&h->rom, false) ? 0u : HOP_NO_FAT;
}
static uint32_t ruleLeave(HopHead *h, const volatile HopFiles *files, const HopPaths *paths, bool content) { ruleBad = false; const uint32_t no = mayLeave(h, files, paths, content); return ruleBad ? HOP_NO_CARD : no; }
/* COMING BACK. h: its head as it lies on the card; paths: as they lie in its place. 0: yes. */
static uint32_t mayCome(const HopHead *h, const HopPaths *paths)
{
    if (!volumeRead()) return HOP_NO_FAT;
    if (h->volume != volume) return HOP_NO_VOLUME;
    HopEntry e;
    HopFile f;
    if (h->save.cluster >= 2u && h->save.bytes) {
        if (!atPath(paths->save, &e) || !sameWords(&e.cluster, &h->saveAt.cluster, 2)) return HOP_NO_SAVE_PLACE;
        words(&f.cluster, &h->save.cluster, 2);
        if (!fileStamp(&f, true) || !sameWords(f.chain, h->save.chain, 2)) return HOP_NO_SAVE_PLACE;
        if (!sameWords(f.sum, h->save.sum, 2)) return HOP_NO_SAVE_BYTES;
    } else if (!noSaveThere(paths)) return HOP_NO_SAVE_PLACE;
    if (!atPath(paths->game, &e) || !sameWords(&e.cluster, &h->romAt.cluster, 4)) return HOP_NO_ROM;      /* its times too: nobody writes into a game */
    words(&f.cluster, &h->rom.cluster, 2);
    return fileStamp(&f, false) && sameWords(f.chain, h->rom.chain, 2) ? 0u : HOP_NO_ROM;
}
static uint32_t ruleCome(const HopHead *h, const HopPaths *paths) { ruleBad = false; const uint32_t no = mayCome(h, paths); return ruleBad ? HOP_NO_CARD : no; }
/* ... and its other files. After ruleCome: the volume is known. */
static uint32_t othersCome(const HopHead *h, const HopOthers *o)
{
    ruleBad = false;
    uint32_t no = 0;
    for (unsigned f = 0; f < HOP_F_COUNT && !no; ++f) {
        HopOther t;
        if (h->other[f].cluster && (!otherThere(&t, h->other[f].cluster, o->path[f]) || !sameWords(&t.cluster, &h->other[f].cluster, 4))) no = HOP_NO_OTHER;
    }
    return ruleBad ? HOP_NO_CARD : no;
}
/* One that can never come back is gone at once, without a word: it is an ordinary closed game with its save. A card that could not be read says nothing. */
static bool ruleGone(uint32_t no) { return no >= HOP_NO_VOLUME && no != HOP_NO_FAT && no != HOP_NO_NOW && no != HOP_NO_GAME; }
#endif
