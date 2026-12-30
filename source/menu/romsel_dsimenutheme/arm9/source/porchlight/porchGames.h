#pragma once
// porchGames.h - games that wait on the card (the loader's home_hop.h, which has the last word) and an update. A game comes back only to the very loader and Home
// it was left by: the loader compares both files, and the hop's own. So an update that changes one of these ends every game that waits: it starts from its last save.
#include <cstdint>
#include <cstdio>
#include <strings.h>
#include <unistd.h>

namespace PorchUpdate {
struct Games {
	static constexpr const char *kPlace = "sd:/_nds/nds-bootstrap/home/wait%u.bin"; static constexpr unsigned kPlaces = 7;
	static constexpr uint32_t kMagic = 0x35504F48, kWaits = 1; static constexpr unsigned kState = 3, kRefused = 57, kWords = 128;     // HopHead, in words: 'HOP5', state, and why it could not come back when it was asked to
	static bool endedBy(const char *path) {         // is that one of the files they need as they are
		for (const char *p : {"/_nds/nds-bootstrap-nightly.nds", "/_nds/nds-bootstrap-release.nds", "/_nds/nds-bootstrap/home/homehop.bin", "/_nds/nds-bootstrap/home/guest.hgi"}) if (!strcasecmp(p, path)) return true;
		return false;
	}
	// How many wait and can come back. close: they do not wait any more, as Home's own Close leaves their places.
	static unsigned waiting(bool close = false) {
		unsigned n = 0; char p[64]; static uint32_t head[kWords];
		for (unsigned k = 1; k <= kPlaces; k++) {
			snprintf(p, sizeof p, kPlace, k); FILE *f = fopen(p, close ? "r+b" : "rb"); if (!f) continue;
			if (fread(head, 1, sizeof head, f) == sizeof head && head[0] == kMagic && head[kState] == kWaits && !head[kRefused]) {
				n++;
				if (close) { for (uint32_t &w : head) w = 0; if (!fseek(f, 0, SEEK_SET) && fwrite(head, 1, sizeof head, f) == sizeof head && !fflush(f)) fsync(fileno(f)); }
			}
			fclose(f);
		}
		return n;
	}
};
} // namespace PorchUpdate
