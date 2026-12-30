#pragma once
// porchNews.h - "What's new": the news of every version, as the update brings them (porchPack.h, behind the data), and where they lie on the card.
//
//   The text    UTF-8. "# 0.3 2026-12-12" begins a version, the newest first; every other line is one piece of news. No breaks inside one, no other marks.
//               A line that begins with "@" ends the English text: other languages can follow behind it later, "@de" and so on. All of them come at once, so
//               the page never learns which one is read.
//   On the card update/whatsnew.bin, always the same 32 KB: a head with the sum, then the text. It is made firm once and written over in place, so the power
//               may go at any time: what is not whole does not fit its sum and is not shown. update/news.txt is another thing, the state.
//   All of them  gameinfo/versions.bin, a file of the update like any other, so what lies there is the history up to the version that runs. A table first, so that a
//               list needs only that, and one version's text when it is opened. tools/whatsnew.py makes both out of one text.
#include "porchPack.h"
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
#include "common/firmFile.h"

namespace PorchPack {
struct WhatsNew {
	static constexpr const char *kPath = "/_nds/TWiLightMenu/update/whatsnew.bin";
	static constexpr uint32_t kFile = 32768, kHead = 64;
	struct Top { char word[4]; uint32_t bytes; uint8_t sum[32], rest[24]; };
	static_assert(sizeof(Top) == kHead && kFile - kHead == kMostTextBytes, "whatsnew.bin");

	// Into to (room bytes, one more than kMostTextBytes is always enough): how long it is, with a 0 behind it. 0: there is none, or it is not whole.
	static uint32_t read(const char *path, char *to, uint32_t room) {
		Top t; FILE *f = fopen(path, "rb"); if (!f) return 0;
		const bool ok = fread(&t, 1, sizeof t, f) == sizeof t && !memcmp(t.word, "PNW1", 4) && t.bytes && t.bytes <= kMostTextBytes && t.bytes < room && fread(to, 1, t.bytes, f) == t.bytes;
		fclose(f); if (!ok) return 0;
		uint8_t s[32]; Sha256::of(to, t.bytes, s); if (memcmp(s, t.sum, 32)) return 0;
		to[t.bytes] = 0; return t.bytes;
	}
	// text: its sum is right. False: the card did not take it; then it is simply not shown.
	static bool write(const char *path, const uint8_t *text, uint32_t bytes) {
		Top t{}; memcpy(t.word, "PNW1", 4); t.bytes = bytes; Sha256::of(text, bytes, t.sum); if (!bytes || bytes > kMostTextBytes) return false;
		uint8_t b[512]; struct stat st; FILE *f = fopen(path, "rb"); bool same = f && !stat(path, &st) && (uint32_t)st.st_size == kFile; const bool placed = same;
		if (same) same = fread(b, 1, sizeof t, f) == sizeof t && !memcmp(b, &t, sizeof t);
		for (uint32_t at = 0; same && at < bytes; at += sizeof b) { const uint32_t n = bytes - at < sizeof b ? bytes - at : (uint32_t)sizeof b; same = fread(b, 1, n, f) == n && !memcmp(b, text + at, n); }
		if (f) fclose(f);
		if (same) return true;                                              // it lies there already: nothing is written
		if (!placed) {
			if (!(f = fopen(path, "wb"))) return false;
			memset(b, 0, sizeof b); bool ok = true; for (uint32_t at = 0; ok && at < kFile; at += sizeof b) ok = fwrite(b, 1, sizeof b, f) == sizeof b;
			firmFile(f, path); if (fclose(f) || !ok) { ::remove(path); return false; }
		}
		if (!(f = fopen(path, "r+b"))) return false;
		const bool ok = fwrite(&t, 1, sizeof t, f) == sizeof t && fwrite(text, 1, bytes, f) == bytes && !fflush(f) && !fsync(fileno(f));
		return !fclose(f) && ok;
	}

	struct Part { const char *at; uint32_t bytes; };
	// The versions newer than the one that runs, all of them if that one is no longer in the list. offered: the version of news.txt; nothing if the text is about
	// another one (it stays on the card when a later version was found and its text did not come).
	static Part newer(const char *t, uint32_t n, const char *runs, const char *offered) { const uint32_t e = english(t, n); return {t, find(t, e, offered) ? 0 : find(t, e, runs)}; }
	// The version that runs and those before it. Nothing if it is not in the list.
	static Part upTo(const char *t, uint32_t n, const char *runs) { const uint32_t e = english(t, n), a = find(t, e, runs); return {t + a, e - a}; }
private:
	static uint32_t english(const char *t, uint32_t n) { for (uint32_t i = 0; i < n; i++) if (t[i] == '@' && (!i || t[i - 1] == '\n')) return i; return n; }
	static uint32_t find(const char *t, uint32_t n, const char *runs) {       // where "# runs" begins, or n
		const uint32_t l = (uint32_t)strlen(runs);
		for (uint32_t i = 0; i + 2 + l <= n; i++) if (t[i] == '#' && (!i || t[i - 1] == '\n') && t[i + 1] == ' ' && !memcmp(t + i + 2, runs, l) && (i + 2 + l == n || t[i + 2 + l] == '\n' || t[i + 2 + l] == ' ')) return i;
		return n;
	}
};
// Every version up to the one that runs, the newest first.
struct History {
	static constexpr const char *kPath = "/_nds/TWiLightMenu/gameinfo/versions.bin";
	static constexpr uint32_t kMost = 512, kMostText = 4095;                  // versions; bytes of one version's text
	struct Top { char word[4]; uint32_t count, text, bytes; };
	struct Version { char name[16]; uint32_t date, at, bytes, sum; };         // date: 20261212
	static_assert(sizeof(Top) == 16 && sizeof(Version) == 32, "versions.bin");
	static uint32_t count(const char *path) { Top t; FILE *f = open(path, t); if (f) fclose(f); return f ? t.count : 0; }
	// The first of them, room at most: how many. 0: there is no history, or it is not right.
	static uint32_t list(const char *path, Version *to, uint32_t room) {
		Top t; FILE *f = open(path, t); if (!f) return 0;
		const uint32_t n = t.count < room ? t.count : room; bool ok = fread(to, sizeof *to, n, f) == n; fclose(f);
		for (uint32_t i = 0; ok && i < n; i++) ok = to[i].name[0] && !to[i].name[15] && to[i].at >= t.text && to[i].bytes && to[i].bytes <= kMostText && to[i].at <= t.bytes && to[i].bytes <= t.bytes - to[i].at;
		return ok ? n : 0;
	}
	// One version's text, written as above, its "# " line first; a 0 behind it. room: kMostText + 1 is always enough. 0: it is not right.
	static uint32_t text(const char *path, const Version &v, char *to, uint32_t room) {
		if (!v.bytes || v.bytes >= room) return 0;
		FILE *f = fopen(path, "rb"); if (!f) return 0;
		const bool ok = !fseek(f, (long)v.at, SEEK_SET) && fread(to, 1, v.bytes, f) == v.bytes; fclose(f); if (!ok) return 0;
		uint8_t s[32]; Sha256::of(to, v.bytes, s); if (memcmp(s, &v.sum, 4)) return 0;
		to[v.bytes] = 0; return v.bytes;
	}
private:
	static FILE *open(const char *path, Top &t) {
		FILE *f = fopen(path, "rb"); if (!f) return nullptr;
		if (fread(&t, 1, sizeof t, f) == sizeof t && !memcmp(t.word, "PVH1", 4) && t.count && t.count <= kMost && t.text == sizeof t + t.count * sizeof(Version) && t.bytes > t.text) return f;
		fclose(f); return nullptr;
	}
};
} // namespace PorchPack
