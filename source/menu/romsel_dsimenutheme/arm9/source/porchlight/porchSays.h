#pragma once
// porchSays.h - update/news.txt: what Settings tells of updates, written by the menu and by the updates program. Three lines: state, the version that runs, the
// other one; then its news (three lines), or why it was not taken and how many MB more it needs. Always the same 512 bytes: made firm at once (place()), and from
// then on it takes no room and gives none back, so the power may go at any time. At kTold: the number of the version of which it was said that it did not start.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "common/firmFile.h"
#include "porchCopied.h"

namespace PorchUpdate {
struct News {
	static constexpr const char *kPath = "sd:" PORCH_UPDATE "/news.txt"; static constexpr int kBytes = 512, kTold = 500;
	static bool read(char *b) { FILE *f = fopen(kPath, "rb"); const bool ok = f && fread(b, 1, kBytes, f) == (size_t)kBytes && fgetc(f) == EOF; if (f) fclose(f); return ok; }
	static void place(void) {
		char b[kBytes]; if (read(b)) return;
		FILE *f = fopen(kPath, "wb"); if (!f) return;
		memset(b, '\n', sizeof b); fwrite(b, 1, sizeof b, f); firmFile(f, kPath); fclose(f);
	}
	static bool put(const char *state, const Head *runs, const char *other, const char *rest, uint32_t told = 0) {     // true: Settings did not know that yet. Without its place nothing is written
		char b[kBytes + 1], was[kBytes]; if (!read(was)) return false;
		int n = snprintf(b, kTold, "%s\n%.16s\n%.16s\n%s\n", state, runs ? runs->version : "", other, rest); if (n > kTold - 1) n = kTold - 1;
		memset(b + n, '\n', (size_t)(kBytes - n));
		if (told) { char t[12]; memcpy(b + kTold, t, (size_t)snprintf(t, sizeof t, "%lu", (unsigned long)told)); } else memcpy(b + kTold, was + kTold, (size_t)(kBytes - kTold));
		if (!memcmp(b, was, kBytes)) return false;
		FILE *f = fopen(kPath, "r+b"); if (!f) return false;
		const bool ok = fwrite(b, 1, kBytes, f) == (size_t)kBytes; return !fclose(f) && ok;
	}
	static bool put(const char *state, const Head *runs, const Head &other) { char s[3 * 128 + 3]; snprintf(s, sizeof s, "%.128s\n%.128s\n%.128s", other.news[0], other.news[1], other.news[2]); return put(state, runs, other.version, s); }
	static bool refused(const Head *runs, const char *version, uint32_t why, uint32_t lack) { char s[24]; snprintf(s, sizeof s, "%s\n%lu", Copied::word(why), (unsigned long)lack); return put("refused", runs, version, s); }
	static bool says(const char *state) { char b[kBytes]; const size_t n = strlen(state); return read(b) && !memcmp(b, state, n) && b[n] == '\n'; }       // is that what Settings was told last
	static uint32_t told(void) { char b[kBytes + 1]; b[kBytes] = 0; return read(b) ? strtoul(b + kTold, nullptr, 10) : 0; }
};
} // namespace PorchUpdate
