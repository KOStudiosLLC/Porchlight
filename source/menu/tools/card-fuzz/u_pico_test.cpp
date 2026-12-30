// The two files of a DSpico flashcard's own loader (DSpicoLauncher.cpp): whole and of a size its memory takes, or none.
// include: universal/include
// cut: universal/arm9/source/DSpicoLauncher.cpp picoLoaderRead
#include "card.h"
#include <malloc.h>
#include <nds.h>
#include "common/picoLoader7.h"
#include "memory.h"
#include "cut/picoLoaderRead.inc"
#undef malloc
#undef free
const unsigned headerBytes = 64;
void seeds(const Add &add) { add(std::string(5000, 'p')); add(std::string(sizeof(pload_header7_t), 'p')); }
void one(const uint8_t *data, size_t size) {
	for (const size_t bytes : {size, size * 100}) {      // the second is too large from 2622 bytes on
		{ Card::Aside own; std::string s; while (s.size() < bytes) s.append((const char *)data, size); Card::put("fat:/_pico/picoLoader7.bin", s); }
		long got = -1;
		u8 *const loader = picoLoaderRead("fat:/_pico/picoLoader7.bin", sizeof(pload_header7_t), got);
		Card::must((loader != nullptr) == (bytes >= sizeof(pload_header7_t) && bytes <= 0x40000), "a loader that cannot be one is started, or a good one is not");
		if (loader) { Card::must(got == (long)bytes && !memcmp(loader, data, size), "another loader"); Card::touch(loader, got); free(loader); }
	}
}
