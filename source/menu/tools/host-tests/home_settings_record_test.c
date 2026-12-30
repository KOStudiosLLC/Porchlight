/*
 * home_settings_record_test.c - host tests for homeSettingsRecord.h
 *
 * Build (exact command):
 *   clang -std=c99 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
 *         -fno-sanitize-recover=all -I universal/include/common \
 *         tools/host-tests/home_settings_record_test.c -o <out>
 */
#include "homeSettingsRecord.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        g_checks++;                                                       \
        if (!(cond)) {                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

/* Independent test-side CRC32 (IEEE/zlib) used to craft records with a
 * deliberately correct CRC so that non-CRC rejections can be isolated. */
static uint32_t tcrc(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    unsigned b;
    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (b = 0; b < 8u; b++) {
            if (crc & 1u) { crc = (crc >> 1) ^ 0xEDB88320u; }
            else          { crc >>= 1; }
        }
    }
    return ~crc;
}

static uint32_t tcrc_record(uint8_t *r) /* CRC word treated as zero */
{
    uint8_t tmp[HGS_RECORD_SIZE];
    uint32_t c;
    memcpy(tmp, r, HGS_RECORD_SIZE);
    memset(tmp + HGS_OFF_CRC, 0, 4);
    c = tcrc(tmp, HGS_RECORD_SIZE);
    return c;
}

/* Craft a raw record: fields as given, then fix up the CRC. Lets tests
 * exercise validation checks independently of CRC failure. */
static void craft(uint8_t r[HGS_RECORD_SIZE], const char *key,
                  uint32_t gen, uint32_t mask, const int32_t v[29])
{
    unsigned i;
    memset(r, 0, HGS_RECORD_SIZE);
    hgsPutU32(r + 0u, HGS_MAGIC);
    hgsPutU32(r + HGS_OFF_GEN, gen);
    hgsPutU32(r + HGS_OFF_MASK, mask);
    for (i = 0; key[i] != 0; i++) { r[HGS_OFF_KEY + i] = (uint8_t)key[i]; }
    for (i = 0; i < HGS_NUM_VALUES; i++) {
        hgsPutI32(r + HGS_OFF_VALUES + 4u * i, v[i]);
    }
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
}

static const int32_t kGoodVals[29] = {
    0, 2, 1, 7, 5, 9, 9, 1, 1, -1, 0, 1, 1, 1, 1, 2, 1,
    0, 5, 11, 0, 0, 0, 0, 0, 0, 0, 0, 11
};
static const int32_t kRangeLo[29] = {
    0, -1, -1, -2, -2, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
static const int32_t kRangeHi[29] = {
    1, 2, 1, 7, 5, 9, 9, 1, 1, 1, 1, 1, 1, 1, 1, 2, 1,
    11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11
};

static void test_crc_vectors(void)
{
    /* Known-answer vector: CRC32("123456789") == 0xCBF43926 */
    static const uint8_t v[] = "123456789";
    CHECK(hgsCrc32(v, 9u) == 0xCBF43926u);
    CHECK(hgsCrc32(NULL, 9u) == 0u);

    /* python-zlib crosscheck for a full record (see crc_vector.py):
     * key "Tloz3d.nds", gen 0x12345678, mask 0x1FFFFFFF, kGoodVals. */
    uint8_t r[HGS_RECORD_SIZE];
    CHECK(hgsRecordBuild(r, "Tloz3d.nds", 0x12345678u, 0x1FFFFFFFu,
                         kGoodVals) == 1);
    CHECK(hgsGetU32(r + HGS_OFF_CRC) == 0x3130EEC3u);
    CHECK(hgsRecordCrc(r) == 0x3130EEC3u);
}

static void test_build_reopen(void)
{
    uint8_t a[HGS_RECORD_SIZE], b[HGS_RECORD_SIZE];
    unsigned i;
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b); /* fresh zero pair */

    CHECK(hgsRecordBuild(a, "game.nds", 7u, 0x1FFFFFFFu, kGoodVals) == 1);
    CHECK(hgsRecordValid(a) == 1);
    CHECK(hgsRecordGeneration(a) == 7u);
    CHECK(hgsRecordMask(a) == 0x1FFFFFFFu);
    CHECK(hgsRecordKeyEq(a, "game.nds") == 1);
    CHECK(hgsRecordKeyEq(a, "other.nds") == 0);
    for (i = 0; i < HGS_NUM_VALUES; i++) {
        CHECK(hgsRecordValue(a, i) == kGoodVals[i]);
    }
    CHECK(hgsRecordValue(a, 29u) == 0);   /* out of bounds */
    CHECK(hgsRecordValue(a, 9999u) == 0);
    CHECK(a[0] == 0x48u && a[1] == 0x47u && a[2] == 0x53u && a[3] == 0x31u);

    /* reopen path: copy to a second zeroed slot, revalidate */
    memcpy(b, a, HGS_RECORD_SIZE);
    CHECK(hgsRecordValid(b) == 1);
    CHECK(hgsRecordKeyEq(b, "game.nds") == 1);

    /* two valid identical copies choose 0 both ways */
    CHECK(hgsRecordChoose(a, b) == 0);
    CHECK(hgsRecordChoose(b, a) == 0);

    /* boundary generations accepted */
    CHECK(hgsRecordBuild(a, "g", 1u, 1u, (int32_t[HGS_NUM_VALUES]){0}) == 1);
    CHECK(hgsRecordValid(a) == 1);
    CHECK(hgsRecordBuild(a, "g", 0xFFFFFFFEu, 1u,
                         (int32_t[HGS_NUM_VALUES]){0}) == 1);
    CHECK(hgsRecordValid(a) == 1);

    /* boundary ranges accepted (lo and hi for every index) */
    CHECK(hgsRecordBuild(a, "lo", 2u, 0x1FFFFFFFu, kRangeLo) == 1);
    CHECK(hgsRecordValid(a) == 1);
    CHECK(hgsRecordBuild(a, "hi", 2u, 0x1FFFFFFFu, kRangeHi) == 1);
    CHECK(hgsRecordValid(a) == 1);

    /* 255-byte key accepted, 256 rejected */
    char k255[256], k256[257];
    memset(k255, 'a', 255); k255[255] = 0;
    memset(k256, 'a', 256); k256[256] = 0;
    CHECK(hgsRecordBuild(a, k255, 3u, 1u, (int32_t[HGS_NUM_VALUES]){0}) == 1);
    CHECK(hgsRecordValid(a) == 1);
    CHECK(hgsRecordKeyEq(a, k255) == 1);
    CHECK(hgsRecordBuild(a, k256, 3u, 1u, (int32_t[HGS_NUM_VALUES]){0}) == 0);
    for (i = 0; i < HGS_RECORD_SIZE; i++) { CHECK(a[i] == 0u); }

    /* partial mask: only masked values carried, unmasked must be zero */
    int32_t v[29];
    memcpy(v, kGoodVals, sizeof v);
    memset(v, 0, sizeof v);
    v[0] = 1; v[6] = -1; v[28] = 11;
    CHECK(hgsRecordBuild(a, "pm", 9u, (1u << 0) | (1u << 6) | (1u << 28),
                         v) == 1);
    CHECK(hgsRecordValid(a) == 1);
    CHECK(hgsRecordValue(a, 0) == 1);
    CHECK(hgsRecordValue(a, 6) == -1);
    CHECK(hgsRecordValue(a, 28) == 11);
    CHECK(hgsRecordValue(a, 1) == 0);
}

static void test_bad_build_inputs(void)
{
    uint8_t r[HGS_RECORD_SIZE];
    int32_t v[29];
    unsigned i;
    memcpy(v, kGoodVals, sizeof v);

    /* NULL arguments: no crash, output zeroed */
    CHECK(hgsRecordBuild(NULL, "k", 1u, 1u, v) == 0);
    memset(r, 0xA5, sizeof r);
    CHECK(hgsRecordBuild(r, NULL, 1u, 1u, v) == 0);
    for (i = 0; i < HGS_RECORD_SIZE; i++) { CHECK(r[i] == 0u); }
    CHECK(hgsRecordBuild(r, "k", 1u, 1u, NULL) == 0);
    for (i = 0; i < HGS_RECORD_SIZE; i++) { CHECK(r[i] == 0u); }

    /* bad keys */
    CHECK(hgsRecordBuild(r, "", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, ".", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "..", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a/b", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a\\b", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a:b", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a\nb", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a\tb", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a\x7f" "b", 1u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "a\x01" "b", 1u, 1u, v) == 0);
    /* "."-prefixed names are fine (only exact . and .. rejected) */
    {
        int32_t vz[29];
        memset(vz, 0, sizeof vz);
        CHECK(hgsRecordBuild(r, ".hidden", 1u, 1u, vz) == 1);
        CHECK(hgsRecordBuild(r, "...", 1u, 1u, vz) == 1);
    }

    /* bad generations */
    CHECK(hgsRecordBuild(r, "k", 0u, 1u, v) == 0);
    CHECK(hgsRecordBuild(r, "k", 0xFFFFFFFFu, 1u, v) == 0);

    /* bad masks */
    CHECK(hgsRecordBuild(r, "k", 1u, 0u, v) == 0);
    CHECK(hgsRecordBuild(r, "k", 1u, 1u << 29, v) == 0);
    CHECK(hgsRecordBuild(r, "k", 1u, 0x80000000u, v) == 0);
    CHECK(hgsRecordBuild(r, "k", 1u, 0xFFFFFFFFu, v) == 0);

    /* masked value out of range, and unmasked value nonzero */
    for (i = 0; i < HGS_NUM_VALUES; i++) {
        int32_t vlo[29], vhi[29];
        memcpy(vlo, kRangeHi, sizeof vlo);
        memcpy(vhi, kRangeHi, sizeof vhi);
        vlo[i] = kRangeLo[i] - 1;
        vhi[i] = kRangeHi[i] + 1;
        CHECK(hgsRecordBuild(r, "k", 1u, 0x1FFFFFFFu, vlo) == 0);
        CHECK(hgsRecordBuild(r, "k", 1u, 0x1FFFFFFFu, vhi) == 0);
        memcpy(v, kRangeLo, sizeof v);
        v[i] = 1; /* nonzero in an unmasked slot (mask=1 masks only bit 0) */
        if (i != 0u) { CHECK(hgsRecordBuild(r, "k", 1u, 1u, v) == 0); }
    }
}

static void test_byte_corruption_rejects(void)
{
    uint8_t good[HGS_RECORD_SIZE], bad[HGS_RECORD_SIZE];
    unsigned pos;
    CHECK(hgsRecordBuild(good, "game.nds", 7u, 0x1FFFFFFFu, kGoodVals) == 1);
    for (pos = 0; pos < HGS_RECORD_SIZE; pos++) {
        unsigned m;
        for (m = 0; m < 2u; m++) {
            uint8_t flip = (m == 0u) ? 0x01u : 0x80u;
            memcpy(bad, good, HGS_RECORD_SIZE);
            bad[pos] ^= flip;
            CHECK(hgsRecordValid(bad) == 0);
        }
    }
}

static void test_mutant_crc_bypass_rejected(void)
{
    /* A mutant that bypasses the CRC check must be caught:
     * (a) record stored with CRC word zeroed must be rejected;
     * (b) single byte flipped inside the key (still printable) must be
     *     rejected - only the CRC can catch this. */
    uint8_t r[HGS_RECORD_SIZE];
    CHECK(hgsRecordBuild(r, "game.nds", 7u, 0x1FFFFFFFu, kGoodVals) == 1);
    CHECK(hgsRecordValid(r) == 1);
    hgsPutU32(r + HGS_OFF_CRC, 0u);
    CHECK(hgsRecordValid(r) == 0);          /* fails iff CRC is enforced */
    CHECK(hgsRecordBuild(r, "game.nds", 7u, 0x1FFFFFFFu, kGoodVals) == 1);
    r[HGS_OFF_KEY + 1] ^= 0x20u;            /* 'g' -> 'G' inside key */
    CHECK(hgsRecordValid(r) == 0);
    CHECK(hgsRecordKeyEq(r, "game.nds") == 0);
}

static void test_crafted_rejections(void)
{
    /* Records crafted with a CORRECT CRC so each rejection below proves
     * the dedicated check, not a CRC accident. */
    uint8_t r[HGS_RECORD_SIZE];
    int32_t v[29];
    unsigned i;
    memcpy(v, kGoodVals, sizeof v);

    /* sanity: a good craft is valid (proves craft/crc agreement) */
    craft(r, "game.nds", 7u, 0x1FFFFFFFu, v);
    CHECK(hgsRecordValid(r) == 1);

    /* key padding must be zero */
    craft(r, "game.nds", 7u, 0x1FFFFFFFu, v);
    r[HGS_OFF_KEY + 12] = 0x01u; /* after NUL, inside padding */
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
    CHECK(hgsRecordValid(r) == 0);

    /* reserved must be zero */
    craft(r, "game.nds", 7u, 0x1FFFFFFFu, v);
    r[HGS_OFF_RESERVED + 5] = 0xFFu;
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "game.nds", 7u, 0x1FFFFFFFu, v);
    r[HGS_RECORD_SIZE - 1u] = 0x01u;
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
    CHECK(hgsRecordValid(r) == 0);

    /* unmasked value nonzero */
    memcpy(v, kRangeLo, sizeof v);
    memset(v, 0, sizeof v);
    v[0] = 1; v[13] = 1; /* bit 13 not in mask */
    craft(r, "k", 4u, (1u << 0), v);
    CHECK(hgsRecordValid(r) == 0);

    /* masked value out of range */
    memcpy(v, kGoodVals, sizeof v);
    v[3] = -3; /* range [-2,7] */
    craft(r, "k", 4u, 0x1FFFFFFFu, v);
    CHECK(hgsRecordValid(r) == 0);
    v[3] = 8;
    craft(r, "k", 4u, 0x1FFFFFFFu, v);
    CHECK(hgsRecordValid(r) == 0);
    v[3] = 7; v[20] = 12; /* 17..28 range [0,11] */
    craft(r, "k", 4u, 0x1FFFFFFFu, v);
    CHECK(hgsRecordValid(r) == 0);

    /* bad generation / mask in record */
    craft(r, "k", 0u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "k", 0xFFFFFFFFu, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "k", 5u, 0u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "k", 5u, 1u << 29, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "k", 5u, 0x80000000u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);

    /* bad key field in record */
    craft(r, ".", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "..", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "a/b", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "a\\b", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    craft(r, "a:b", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    CHECK(hgsRecordValid(r) == 0);
    /* empty key field (NUL at position 0) */
    craft(r, "k", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    r[HGS_OFF_KEY] = 0u;
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
    CHECK(hgsRecordValid(r) == 0);
    /* key field with no NUL anywhere (256 chars) */
    craft(r, "k", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    for (i = 0; i < HGS_KEY_FIELD_LEN; i++) { r[HGS_OFF_KEY + i] = 'x'; }
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
    CHECK(hgsRecordValid(r) == 0);
    /* magic mismatch */
    craft(r, "k", 5u, 1u, (int32_t[HGS_NUM_VALUES]){0});
    r[0] ^= 0x01u;
    hgsPutU32(r + HGS_OFF_CRC, tcrc_record(r));
    CHECK(hgsRecordValid(r) == 0);
}

static void test_torn_writes(void)
{
    /* Device slot holds OLD (gen 5); a write of NEW (gen 9) is interrupted
     * after p bytes. Invariant proved for every prefix 0..511: the torn
     * state is byte-identical to old, byte-identical to new, or INVALID,
     * and selection never trusts a torn state (old is selected for every
     * genuinely torn prefix). Note bytes 388..511 are zero in EVERY valid
     * record, so a prefix covering every differing byte is byte-identical
     * to a complete write of new; only shorter prefixes can be tears. */
    uint8_t old[HGS_RECORD_SIZE], neu[HGS_RECORD_SIZE], torn[HGS_RECORD_SIZE];
    unsigned p, i, lastDiff = 0;
    int32_t vo[29], vn[29];
    memset(vo, 0, sizeof vo); vo[0] = 1;
    memcpy(vn, kGoodVals, sizeof vn);
    CHECK(hgsRecordBuild(old, "game.nds", 5u, 1u, vo) == 1);
    CHECK(hgsRecordBuild(neu, "game.nds", 9u, 0x1FFFFFFFu, vn) == 1);
    for (i = 0; i < HGS_RECORD_SIZE; i++) {
        if (old[i] != neu[i]) { lastDiff = i; }
    }
    CHECK(hgsRecordChoose(old, neu) == 1); /* newest wins when intact */
    CHECK(hgsRecordChoose(neu, old) == 0);
    for (p = 0; p < HGS_RECORD_SIZE; p++) {
        int sameAsOld, sameAsNeu;
        for (i = 0; i < HGS_RECORD_SIZE; i++) {
            torn[i] = (i < p) ? neu[i] : old[i];
        }
        sameAsOld = (memcmp(torn, old, HGS_RECORD_SIZE) == 0);
        sameAsNeu = (memcmp(torn, neu, HGS_RECORD_SIZE) == 0);
        if (sameAsOld) {
            CHECK(hgsRecordValid(torn) == 1);
            CHECK(hgsRecordChoose(old, torn) == 0);
            CHECK(hgsRecordChoose(torn, old) == 0);
        } else if (sameAsNeu) {
            CHECK(p > lastDiff); /* past last differing byte: complete write */
            CHECK(hgsRecordValid(torn) == 1);
            CHECK(hgsRecordChoose(old, torn) == 1);
            CHECK(hgsRecordChoose(torn, old) == 0);
        } else {
            CHECK(hgsRecordValid(torn) == 0);   /* torn state never valid */
            CHECK(hgsRecordChoose(old, torn) == 0); /* old preserved */
            CHECK(hgsRecordChoose(torn, old) == 1);
        }
    }
    /* full write (p == 512) lands the new record */
    memcpy(torn, neu, HGS_RECORD_SIZE);
    CHECK(hgsRecordValid(torn) == 1);
    CHECK(hgsRecordChoose(old, torn) == 1);
}

static void test_choose_conflicts(void)
{
    uint8_t zero[HGS_RECORD_SIZE], a[HGS_RECORD_SIZE], b[HGS_RECORD_SIZE];
    int32_t v[29];
    unsigned i;
    memset(zero, 0, sizeof zero);
    memset(v, 0, sizeof v);

    /* neither valid */
    CHECK(hgsRecordChoose(zero, zero) == -1);
    CHECK(hgsRecordChoose(NULL, NULL) == -1);

    /* one valid */
    CHECK(hgsRecordBuild(a, "k", 3u, 1u, v) == 1);
    CHECK(hgsRecordChoose(a, zero) == 0);
    CHECK(hgsRecordChoose(zero, a) == 1);

    /* both valid, different keys -> -2 even across generations */
    CHECK(hgsRecordBuild(b, "k2", 9u, 1u, v) == 1);
    CHECK(hgsRecordChoose(a, b) == -2);
    CHECK(hgsRecordChoose(b, a) == -2);

    /* same key, sequence: newest generation wins both orders */
    CHECK(hgsRecordBuild(a, "k", 1u, 1u, v) == 1);
    CHECK(hgsRecordBuild(b, "k", 4u, 1u, v) == 1);
    CHECK(hgsRecordChoose(a, b) == 1);
    CHECK(hgsRecordChoose(b, a) == 0);

    /* same key, same generation, unequal bytes -> -2 */
    CHECK(hgsRecordBuild(b, "k", 4u, 3u, (int32_t[HGS_NUM_VALUES]){0, 1,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0}) == 1);
    CHECK(hgsRecordBuild(a, "k", 4u, 1u, v) == 1);
    CHECK(hgsRecordChoose(a, b) == -2); /* same gen 4, different mask/bytes */
    CHECK(hgsRecordChoose(b, a) == -2);

    /* equal identical records choose 0 */
    memcpy(b, a, HGS_RECORD_SIZE);
    CHECK(hgsRecordChoose(a, b) == 0);
    CHECK(hgsRecordChoose(b, a) == 0);

    /* generation sequence 1..5 all pairwise choose newest */
    {
        uint8_t rec[5][HGS_RECORD_SIZE];
        unsigned g1, g2;
        for (g1 = 0; g1 < 5u; g1++) {
            CHECK(hgsRecordBuild(rec[g1], "seq", g1 + 1u, 1u, v) == 1);
        }
        for (g1 = 0; g1 < 5u; g1++) {
            for (g2 = 0; g2 < 5u; g2++) {
                if (g1 == g2) { CHECK(hgsRecordChoose(rec[g1], rec[g2]) == 0); }
                else {
                    CHECK(hgsRecordChoose(rec[g1], rec[g2]) ==
                          (g1 > g2 ? 0 : 1));
                }
            }
        }
    }
    (void)i;
}

static void test_getters_no_validity(void)
{
    /* Getters read raw fields and do not imply validity. */
    uint8_t r[HGS_RECORD_SIZE];
    memset(r, 0, sizeof r);
    r[HGS_OFF_GEN] = 0xEEu;   /* garbage record, gen LE = 0xEE */
    r[HGS_OFF_MASK] = 0x1Fu;
    CHECK(hgsRecordValid(r) == 0);
    CHECK(hgsRecordGeneration(r) == 0xEEu);
    CHECK(hgsRecordMask(r) == 0x1Fu);
    CHECK(hgsRecordValue(r, 0) == 0);
    CHECK(hgsRecordGeneration(NULL) == 0u);
    CHECK(hgsRecordMask(NULL) == 0u);
    CHECK(hgsRecordValue(NULL, 0) == 0);
    /* negative value roundtrip incl. INT32_MIN via raw field */
    hgsPutI32(r + HGS_OFF_VALUES, (int32_t)0x80000000u);
    CHECK(hgsRecordValue(r, 0) == (-2147483647 - 1));
    /* KeyEq invalid inputs */
    CHECK(hgsRecordKeyEq(r, "x") == 0);           /* invalid record */
    CHECK(hgsRecordBuild(r, "x", 1u, 1u,
                         (int32_t[HGS_NUM_VALUES]){0}) == 1);
    CHECK(hgsRecordKeyEq(r, NULL) == 0);
    CHECK(hgsRecordKeyEq(r, NULL) == 0);
    CHECK(hgsRecordKeyEq(r, "a/b") == 0);         /* invalid key */
    CHECK(hgsRecordKeyEq(r, ".") == 0);
    CHECK(hgsRecordKeyEq(r, "x") == 1);
    CHECK(hgsRecordValid(NULL) == 0);
    CHECK(hgsRecordChoose(NULL, r) == 1);
    CHECK(hgsRecordChoose(r, NULL) == 0);
}

int main(void)
{
    test_crc_vectors();
    test_build_reopen();
    test_bad_build_inputs();
    test_byte_corruption_rejects();
    test_mutant_crc_bypass_rejected();
    test_crafted_rejections();
    test_torn_writes();
    test_choose_conflicts();
    test_getters_no_validity();
    printf("%s: %d checks, %d failures\n",
           g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
