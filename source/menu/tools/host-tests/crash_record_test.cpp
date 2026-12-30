// Crash records (lane G6): universal/include/common/crashRecord.h - THE header
// the firmware uses, not a copy. Driven by crash_record_test.py, which also runs
// it against broken copies of both headers (each must fail).
//
//   format     the text file, line by line; hostile trace bytes; the worst case
//              fits CRASH_RECORD_TEXT_MAX; a buffer one byte short is refused
//   parse      the sequence number back from a file's head, and what is refused
//   seal       every single-byte change of a sealed block is refused; a block
//              from another version, a cleared one and a torn copy too
//   reset      the block survives a simulated reset (its bytes copied into a
//              fresh "RAM"); the next boot writes it once, and never again
//   rotation   40 crashes, each followed by a boot: 8 files, the newest 8, file
//              i holds a record whose number is i mod 8, the newest reported
//   attempts   a card that refuses the write: 3 boots try, the 4th drops it
//   quiet      no record and no folder: nothing is created, nothing written
//   stack      where the handler may read the stack
//   allowlist  rows 5..12 are crash-0.txt .. crash-7.txt in the crash folder,
//              servable; nothing else in or beside that folder is
#include "common/crashRecord.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static int g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

// ---- a fake card ------------------------------------------------------------
struct FakeCard {
    bool folder = false;
    bool refuseWrites = false;
    int folderCreates = 0, writes = 0, reads = 0;
    std::map<uint32_t, std::string> files;
};
static int fcFolder(void *ctx, int create) {
    FakeCard *c = static_cast<FakeCard *>(ctx);
    if (!c->folder && create) { c->folder = true; ++c->folderCreates; }
    return c->folder ? 1 : 0;
}
static int fcRead(void *ctx, uint32_t file, char *buf, uint32_t n) {
    FakeCard *c = static_cast<FakeCard *>(ctx);
    ++c->reads;
    auto it = c->files.find(file);
    if (it == c->files.end()) return -1;
    const uint32_t k = (uint32_t)it->second.size() < n ? (uint32_t)it->second.size() : n;
    std::memcpy(buf, it->second.data(), k);
    return (int)k;
}
static int fcWrite(void *ctx, uint32_t file, const char *text, uint32_t n) {
    FakeCard *c = static_cast<FakeCard *>(ctx);
    ++c->writes;
    if (c->refuseWrites) return 0;
    c->files[file] = std::string(text, n);
    return 1;
}
static CrashCollect boot(CrashRecordRam *ram, FakeCard &card) {
    const CrashRecordOps ops = { &card, fcFolder, fcRead, fcWrite };
    static char text[CRASH_RECORD_TEXT_MAX];
    return crashRecordCollect(ram, &ops, text, sizeof text);
}

// What the handler does (navCrashRecord.cpp crashRecordCapture), with made-up values.
static void capture(CrashRecordRam *rec, uint32_t salt, uint32_t kind = CRASH_KIND_ABORT) {
    std::memset(rec, 0, sizeof *rec);
    rec->kind = kind;
    for (int i = 0; i < 16; ++i) rec->r[i] = 0x02000000u + salt * 0x100u + (uint32_t)i * 4u;
    rec->r[13] = 0x02FF3D00u;
    rec->cpsr = 0x6000001Fu; rec->spsr = 0x2000003Fu; rec->excptCpsr = 0x000000D7u; rec->cp15cr = 0x0005707Du;
    rec->codeAddress = 0x02093C6Cu + salt; rec->faultAddress = 0x00000010u;
    rec->stackAddress = 0x02FF3D00u; rec->stackWords = 8;
    for (uint32_t i = 0; i < 8; ++i) rec->stack[i] = 0xA0000000u + i;
    rec->uptimeMs = 12345u + salt;
    std::strcpy(rec->build, "Sep 26 2026 08:00:00");
    rec->buildId = crashRecordFnv1a(rec->build);
    rec->traceCount = 2;
    std::strcpy(rec->trace[0], "state browse held=0 action=1");
    std::strcpy(rec->trace[1], "evil\r\nline\x01\x7f end");
    crashRecordSeal(rec);
}

static std::vector<std::string> lines(const std::string &s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a < s.size()) { size_t b = s.find('\n', a); if (b == std::string::npos) b = s.size(); out.push_back(s.substr(a, b - a)); a = b + 1; }
    return out;
}

static void testFormat() {
    CrashRecordRam rec; capture(&rec, 0);
    char out[CRASH_RECORD_TEXT_MAX];
    const uint32_t n = crashRecordFormat(&rec, 7, out, sizeof out);
    CHECK(n > 0 && n == std::strlen(out));
    const std::vector<std::string> l = lines(out);
    CHECK(l.size() == 2 + 1 + 1 + 1 + 1 + 1 + 1 + 8 + 1 + 2 + 1 + 2 + 1);
    CHECK(l[0] == "TWiLight Menu crash record 1");
    CHECK(l[1] == "seq 7");
    CHECK(l[2] == "kind abort");
    char want[96];
    std::snprintf(want, sizeof want, "build %08X Sep 26 2026 08:00:00", (unsigned)crashRecordFnv1a("Sep 26 2026 08:00:00"));
    CHECK(l[3] == want);
    CHECK(l[4] == "uptime_ms 12345");
    CHECK(l[5] == "pc 02093C6C");
    CHECK(l[6] == "addr 00000010");
    CHECK(l[7] == "cpsr 6000001F spsr 2000003F mode 000000D7 cp15 0005707D");
    CHECK(l[8] == "r0 02000000  r8 02000020");
    CHECK(l[13] == "r5 02000014  sp 02FF3D00");
    CHECK(l[15] == "r7 0200001C  pc 0200003C");
    CHECK(l[16] == "stack 02FF3D00 8 words");
    CHECK(l[17] == "02FF3D00: A0000000 A0000001 A0000002 A0000003");
    CHECK(l[18] == "02FF3D10: A0000004 A0000005 A0000006 A0000007");
    CHECK(l[19] == "trace 2");
    CHECK(l[20] == "| state browse held=0 action=1");
    CHECK(l[21] == "| evilline?? end");           // no line break or control byte gets into the file
    CHECK(l[22] == "end");
    CHECK(out[n - 1] == '\n');
    for (uint32_t i = 0; i < n; ++i) CHECK(out[i] == '\n' || (out[i] >= 0x20 && out[i] < 0x7F));
    CHECK(crashRecordParseSeq(out, n) == 7);

    // undefined instruction, no stack
    rec.kind = CRASH_KIND_UNDEFINED; rec.stackWords = 0; crashRecordSeal(&rec);
    CHECK(crashRecordFormat(&rec, 1, out, sizeof out) > 0);
    CHECK(std::strstr(out, "\nkind undefined instruction\n") && std::strstr(out, "\nstack 02FF3D00 0 words\ntrace"));

    // the two ends the program chooses itself, and the memory line (only when a request was refused)
    rec.kind = CRASH_KIND_NO_MEMORY; rec.refusedCount = 3; rec.refusedBytes = 74800; rec.refusedAgoMs = 12; crashRecordSeal(&rec);
    CHECK(crashRecordFormat(&rec, 1, out, sizeof out) > 0);
    CHECK(std::strstr(out, "\nkind out of memory\n") && std::strstr(out, " words\nmemory refused 3 last 74800 bytes 12 ms before\ntrace"));
    rec.kind = CRASH_KIND_STOPPED; rec.refusedCount = 0; crashRecordSeal(&rec);
    CHECK(crashRecordFormat(&rec, 1, out, sizeof out) > 0);
    CHECK(std::strstr(out, "\nkind stopped\n") && !std::strstr(out, "\nmemory "));

    // the worst case fits, and one byte short is refused (never a torn file)
    CrashRecordRam big; capture(&big, 9);
    big.refusedCount = big.refusedBytes = big.refusedAgoMs = 0xFFFFFFFFu;
    big.stackWords = CRASH_RECORD_STACK_WORDS;
    std::memset(big.build, 'B', sizeof big.build);
    big.traceCount = CRASH_RECORD_TRACE_LINES;
    for (auto &t : big.trace) std::memset(t, 'x', sizeof t);
    crashRecordSeal(&big);
    const uint32_t m = crashRecordFormat(&big, 999999999u, out, sizeof out);
    CHECK(m > 0 && m < CRASH_RECORD_TEXT_MAX);
    std::vector<char> tight(m + 1);
    CHECK(crashRecordFormat(&big, 999999999u, tight.data(), m + 1) == m);
    CHECK(crashRecordFormat(&big, 999999999u, tight.data(), m) == 0);
    std::printf("PASS format: every line, hostile trace bytes, worst case %u of %u bytes, one short refused\n",
                (unsigned)m, (unsigned)CRASH_RECORD_TEXT_MAX);
}

static void testParse() {
    const char ok[] = "TWiLight Menu crash record 1\nseq 42\nkind abort\n";
    CHECK(crashRecordParseSeq(ok, sizeof ok - 1) == 42);
    const char *bad[] = {
        "TWiLight Menu crash record 2\nseq 42\n", "TWiLight Menu crash record 1\nseq 0x2\n",
        "TWiLight Menu crash record 1\nseq \n", "TWiLight Menu crash record 1\nseq 42",
        "TWiLight Menu crash record 1\r\nseq 42\n", "TWiLight Menu crash record 1\nseq 1234567890\n",
        "setting00001=pink\r\n", "",
    };
    for (const char *b : bad) CHECK(crashRecordParseSeq(b, (uint32_t)std::strlen(b)) == 0);
    CHECK(crashRecordParseSeq("TWiLight Menu crash record 1\nseq 0\n", 36) == 0);
    std::printf("PASS parse: the sequence number back, 9 malformed heads refused\n");
}

static void testSeal() {
    CrashRecordRam rec; capture(&rec, 1);
    CHECK(crashRecordValid(&rec));
    uint8_t *raw = reinterpret_cast<uint8_t *>(&rec);
    unsigned flips = 0;
    for (uint32_t i = 0; i < sizeof rec; ++i) {
        for (uint8_t bit = 1; bit; bit = (uint8_t)(bit << 1)) {
            raw[i] ^= bit;
            CHECK(!crashRecordValid(&rec));
            raw[i] ^= bit;
            ++flips;
        }
    }
    CHECK(crashRecordValid(&rec));
    CrashRecordRam v = rec; v.version = 2; v.crc = crashRecordCrc32(&v, crashRecordSealedBytes()); CHECK(!crashRecordValid(&v));
    CrashRecordRam k = rec; k.kind = 7; k.crc = crashRecordCrc32(&k, crashRecordSealedBytes()); CHECK(!crashRecordValid(&k));
    CrashRecordRam c = rec; crashRecordClear(&c); CHECK(!crashRecordValid(&c));
    CrashRecordRam z; std::memset(&z, 0, sizeof z); CHECK(!crashRecordValid(&z));
    CrashRecordRam f; std::memset(&f, 0xFF, sizeof f); CHECK(!crashRecordValid(&f));
    std::printf("PASS seal: all %u single-bit changes refused; another version, a bad kind, cleared, zero and 0xFF RAM refused\n", flips);
}

static void testReset() {
    // The handler seals the block; a reset keeps RAM; the next boot sees the bytes.
    CrashRecordRam before; capture(&before, 2);
    std::vector<uint8_t> ram(CRASH_RECORD_RAM_BYTES, 0x5A);            // what else was in the 4 KiB
    std::memcpy(ram.data(), &before, sizeof before);
    CrashRecordRam *after = reinterpret_cast<CrashRecordRam *>(ram.data());
    FakeCard card;
    CrashCollect r = boot(after, card);
    CHECK(r.writtenSeq == 1 && r.newestSeq == 1 && r.writtenFile == 1 && !r.gaveUp);
    CHECK(card.folderCreates == 1 && card.files.size() == 1);
    CHECK(card.files[1].find("\npc 02093C6E\n") != std::string::npos);
    CHECK(!crashRecordValid(after));                                   // the seal is broken once written
    r = boot(after, card);                                             // and the next boot adds nothing
    CHECK(r.writtenSeq == 0 && r.newestSeq == 1 && card.writes == 1);

    // A torn copy (a reset in the middle of the handler's writes): refused.
    CrashRecordRam torn; capture(&torn, 3);
    std::vector<uint8_t> ram2(CRASH_RECORD_RAM_BYTES, 0);
    std::memcpy(ram2.data(), &torn, sizeof torn / 2);
    FakeCard card2;
    r = boot(reinterpret_cast<CrashRecordRam *>(ram2.data()), card2);
    CHECK(r.writtenSeq == 0 && card2.writes == 0 && card2.folderCreates == 0);
    std::printf("PASS reset: the block survives a simulated reset and is written once; a torn copy is ignored\n");
}

static void testRotation() {
    FakeCard card;
    CrashRecordRam ram;
    for (uint32_t crash = 1; crash <= 40; ++crash) {
        capture(&ram, crash);
        const CrashCollect r = boot(&ram, card);
        CHECK(r.writtenSeq == crash && r.newestSeq == crash && r.writtenFile == crash % 8);
        CHECK(card.files.size() == (crash < 8 ? crash : 8));
    }
    CHECK(card.files.size() == CRASH_RECORD_FILES);
    uint32_t seen = 0;
    for (auto &kv : card.files) {
        const uint32_t seq = crashRecordParseSeq(kv.second.data(), (uint32_t)kv.second.size());
        CHECK(seq >= 33 && seq <= 40 && seq % 8 == kv.first);
        seen |= 1u << (seq - 33);
    }
    CHECK(seen == 0xFF);
    // A boot without a crash reports the newest and writes nothing.
    std::memset(&ram, 0, sizeof ram);
    const int writes = card.writes;
    const CrashCollect r = boot(&ram, card);
    CHECK(r.newestSeq == 40 && r.writtenSeq == 0 && card.writes == writes);
    char name[16]; crashRecordFileName(5, name); CHECK(std::string(name) == "crash-5.txt");
    std::printf("PASS rotation: 40 crashes keep the newest 8 (33..40), record s in file s %% 8, oldest replaced\n");
}

static void testAttempts() {
    FakeCard card; card.refuseWrites = true;
    CrashRecordRam ram; capture(&ram, 4);
    for (int b = 1; b <= 3; ++b) {
        const CrashCollect r = boot(&ram, card);
        CHECK(r.writtenSeq == 0 && !r.gaveUp && crashRecordValid(&ram) && ram.attempts == (uint32_t)b);
    }
    const CrashCollect r = boot(&ram, card);
    CHECK(r.gaveUp && !crashRecordValid(&ram) && card.writes == 3);
    std::printf("PASS attempts: a card that refuses the write is tried on 3 boots, then the record is dropped\n");
}

static void testQuiet() {
    FakeCard card;
    CrashRecordRam ram; std::memset(&ram, 0, sizeof ram);
    const CrashCollect r = boot(&ram, card);
    CHECK(r.newestSeq == 0 && card.folderCreates == 0 && card.writes == 0 && card.reads == 0);
    std::printf("PASS quiet: no record and no folder - nothing created, read or written\n");
}

static void testStack() {
    CHECK(crashRecordStackReadable(0x02FF3D00u, 32));
    CHECK(crashRecordStackReadable(0x02000000u, 32));
    CHECK(crashRecordStackReadable(0x03000000u - 128u, 32));
    CHECK(!crashRecordStackReadable(0x03000000u - 124u, 32));
    CHECK(!crashRecordStackReadable(0x02FF3D02u, 32));
    CHECK(!crashRecordStackReadable(0x00000000u, 32));
    CHECK(!crashRecordStackReadable(0x04000000u, 32));
    CHECK(!crashRecordStackReadable(0xFFFFFF80u, 32));
    CHECK(crashRecordStackReadable(0x01FF8000u, 32));
    std::printf("PASS stack: read only when sp is aligned and the dump lies in main RAM or ITCM\n");
}

int main() {
    testFormat();
    testParse();
    testSeal();
    testReset();
    testRotation();
    testAttempts();
    testQuiet();
    testStack();
    std::printf("PASS crash_record_test: %d checks\n", g_checks);
    return 0;
}
