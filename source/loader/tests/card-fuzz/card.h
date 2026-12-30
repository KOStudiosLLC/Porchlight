#pragma once
// A card for one reader under test, on this machine (tools/card-fuzz/run.py).
//
// The reader is the menu's own source file, included or linked by the target. What this gives it:
//   - a folder in memory whose "sd:" is the card. fopen() goes through cardOpen(): a folder is no file, as on the console.
//   - the menu's memory: one request over Largest or more than Whole altogether is refused. A refused `new` ends the menu on
//     the console (navNoMemory.cpp), so here it is a fault; malloc() and new (nothrow) give null, as there.
//   - char without a sign, 32-bit pointers and long where run.py finds a compiler for them, and every read of a number from
//     an address that is not a multiple of its size is a fault (the ARM9 turns the bytes round without a word).
// A target has: seeds(add) = the good files; one(data, size) = put the file on the card, run the reader, use what it gave.
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <new>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

static_assert(CHAR_MIN == 0, "build with -funsigned-char");

namespace Card {
extern unsigned cuts;   // at about so many lengths each good file is cut; a test whose every file is a whole start sets fewer in seeds()
extern unsigned fields; // in so many of the good files, the first ones, every number at the front is changed
constexpr size_t Largest = 5u << 20, Whole = 9u << 20;

// The console's card library answers EISDIR or ENOENT for a folder; the reader gets no file.
inline FILE *open(const char *path, const char *mode) {
	struct stat st;
	if (path && stat(path, &st) == 0 && S_ISDIR(st.st_mode)) { errno = EISDIR; return nullptr; }
	return ::fopen(path, mode);
}
// Makes the folders above it too.
inline void folder(const std::string &path) {
	for (size_t at = 0; (at = path.find('/', at + 1)) != std::string::npos;) mkdir(path.substr(0, at).c_str(), 0777);
}
inline void put(const std::string &path, const void *data, size_t size) {
	folder(path);
	FILE *f = ::fopen(path.c_str(), "wb");
	if (!f || fwrite(data, 1, size, f) != size || fclose(f) != 0) { perror(path.c_str()); _exit(3); }
}
inline void put(const std::string &path, const std::string &text) { put(path, text.data(), text.size()); }
inline std::string slurp(const std::string &path) {
	std::string out; char part[4096]; size_t n;
	if (FILE *f = open(path.c_str(), "rb")) { while ((n = fread(part, 1, sizeof part, f)) > 0) out.append(part, n); fclose(f); }
	return out;
}

void *plain(size_t bytes);            // malloc: null when refused
void *room(size_t bytes);             // new: the end when refused
void *again(void *old, size_t bytes);  // realloc
void give(void *p);
size_t held();
bool counting(bool on);                // off while the target itself sets up or looks at the card; gives what it was
[[noreturn]] void fault(const char *what);
inline void must(bool ok, const char *what) { if (!ok) fault(what); }

// Every byte of it is read: a buffer shorter than what is said of it shows here.
inline void touch(const void *p, size_t bytes) {
	volatile uint8_t sum = 0;
	for (size_t i = 0; i < bytes; ++i) sum = sum + static_cast<const uint8_t *>(p)[i];
}

// Little-endian pieces for the good files.
struct Bytes : std::string {
	Bytes &u8(unsigned v) { push_back(char(v)); return *this; }
	Bytes &u16(unsigned v) { return u8(v & 255).u8(v >> 8 & 255); }
	Bytes &u32(uint32_t v) { return u16(v & 65535).u16(v >> 16); }
	Bytes &text(const char *s) { append(s); return *this; }
	Bytes &fill(size_t n, unsigned v = 0) { append(n, char(v)); return *this; }
	Bytes &pattern(size_t n) { for (size_t i = 0; i < n; ++i) push_back(char(i * 37 + (i >> 8))); return *this; }
};
} // namespace Card

using Add = std::function<void(const std::string &)>;
void seeds(const Add &add);
void one(const uint8_t *data, size_t size);
extern const unsigned headerBytes;    // so many at the front hold the numbers: each is tried with every awkward value
