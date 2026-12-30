#pragma once
// The folders of _nds/TWiLightMenu/preview: one for each first letter or digit, and "_" (gamePreviewBucket).
#include <cstdint>
struct PreviewPlaces {
	uint64_t there = 0;
	bool asked = false, known = false;   // asked: it has been read, or cannot be; known: `there` is all there is
	unsigned step = 0;                   // of the reading; 0: from the start
	static int bit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 36; }
	void none(bool sure) { there = 0; known = sure; }
	void note(const char *name) {
		if (!name[0] || name[1] || name[0] == '.') return;
		const char c = name[0] >= 'a' && name[0] <= 'z' ? name[0] - 32 : name[0];
		there |= uint64_t(1) << bit(c);
	}
	bool has(char bucket) const { return there >> bit(bucket) & 1; }
};
