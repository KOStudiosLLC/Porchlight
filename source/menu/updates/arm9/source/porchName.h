#pragma once
// porchName.h - the one question to a name server: which numbers has the update page (DNS, an A record over UDP). Pure: bytes in, bytes out; whoever holds
// the socket sends and waits (updates/arm9/source/main.cpp). What comes back is a stranger's: every place is checked against the end before it is read.
#include <stdint.h>
#include <string.h>

namespace PorchUpdate {
struct NameQuestion {
	static constexpr int kMost = 512;
	uint8_t b[300]; int size = 0;                   // the question, ready to be sent
	bool ask(const char *host, uint16_t id) {       // false: that is no name
		static constexpr uint8_t kHead[12] = {0, 0, 1, 0, 0, 1}, kEnd[4] = {0, 1, 0, 1};
		size = 0; memcpy(b, kHead, 12); b[0] = (uint8_t)(id >> 8); b[1] = (uint8_t)id; int n = 12;
		if (!*host || strlen(host) > 253) return false;
		for (;;) {
			const size_t l = strcspn(host, "."); if (!l || l > 63) return false;
			b[n++] = (uint8_t)l; memcpy(b + n, host, l); n += (int)l; host += l;
			if (!*host || !*++host) break;                  // a dot at the end is allowed
		}
		b[n++] = 0; memcpy(b + n, kEnd, 4); size = n + 4; return true;
	}
	// 1: ip has the four numbers in the order they are written. 0: not an answer to this question, wait on. -1: the server says that there is none
	int answer(const uint8_t *a, int n, uint8_t (&ip)[4]) const {
		if (!size || n < size || a[0] != b[0] || a[1] != b[1] || (a[2] & 0xF8) != 0x80 || a[4] || a[5] != 1) return 0;
		for (int i = 12; i < size; i++) if (low(a[i]) != low(b[i])) return 0;           // the question comes back with it, in whatever letters
		if ((a[3] & 15) == 3) return -1;                                                // no such name
		if (a[3] & 15 || a[2] & 2) return 0;                                            // this server cannot, or it was cut short: the other one may
		int at = size;
		for (int left = a[6] << 8 | a[7]; left > 0; left--) {                           // its own name may be another one, by way of CNAME: the first A record counts
			for (;;) {
				if (at >= n) return 0;
				const int l = a[at]; if (l >= 0xC0) { at += 2; break; }
				if (l > 63) return 0;
				at += l + 1; if (!l) break;
			}
			if (at + 10 > n) return 0;
			const int kind = a[at] << 8 | a[at + 1], net = a[at + 2] << 8 | a[at + 3], size_ = a[at + 8] << 8 | a[at + 9]; at += 10;
			if (at + size_ > n) return 0;
			if (kind == 1 && net == 1 && size_ == 4) { memcpy(ip, a + at, 4); return 1; }
			at += size_;
		}
		return -1;
	}
private:
	static uint8_t low(uint8_t c) { return c >= 'A' && c <= 'Z' ? (uint8_t)(c + 32) : c; }
};
} // namespace PorchUpdate
