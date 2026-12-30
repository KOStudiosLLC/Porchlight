// A trial build for a console with nobody at it (UPDATES_ALONE=1, with the test key only): started without an argument it looks, fetches what is newer, and
// restarts; whatever else comes, it goes back to the menu by itself. It says in the menu's log how far it is, one short line at a time, each on the card before it goes on:
//   UP <number> begun <version>    UP at <step>    UP: <a line of the result>    UP <number> end lines L bytes B sum S       (S: CRC-32 of the B bytes before it)
// Without an "end" line the last "at" is the step it got to.
#pragma once
#if UPDATES_ALONE
#if !PORCH_TEST_KEY
#error "UPDATES_ALONE is for trials: it needs PORCH_TEST_KEY=1"
#endif
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <cstdint>
namespace Alone {
constexpr bool is = true;
constexpr const char *kLog = "sd:/_nds/TWiLightMenu/preview.log"; constexpr unsigned kMost = 3900;
inline uint32_t sum = ~0u, bytes, lines; inline unsigned long number; inline bool ended;
inline void put(const char *f, ...) {
	if (ended || !number) return;
	char l[132]; va_list a; va_start(a, f); int n = vsnprintf(l, sizeof l - 2, f, a); va_end(a); if (n > (int)sizeof l - 3) n = sizeof l - 3;
	l[n++] = '\r'; l[n++] = '\n'; if (bytes + n > kMost) return;
	FILE *o = fopen(kLog, "ab"); if (!o) return;
	const bool all = fwrite(l, 1, n, o) == (size_t)n; if (fclose(o) || !all) return;
	for (int i = 0; i < n; i++) { sum ^= (uint8_t)l[i]; for (int k = 0; k < 8; k++) sum = sum >> 1 ^ (sum & 1 ? 0xEDB88320 : 0); }
	bytes += n; lines++;
}
inline void begin(const char *runs) { number = (unsigned long)time(nullptr); put("UP %lu begun %s", number, runs); }
inline void end(const char *way) {
	if (ended || !number) return;
	put("UP: goes: %s", way); ended = true;
	FILE *o = fopen(kLog, "ab"); if (o) { fprintf(o, "UP %lu end lines %lu bytes %lu sum %08lX\r\n", number, (unsigned long)lines, (unsigned long)bytes, (unsigned long)~sum); fclose(o); }
}
} // namespace Alone
#else
namespace Alone { constexpr bool is = false; inline void put(const char *, ...) {} inline void begin(const char *) {} inline void end(const char *) {} }
#endif
