// homeGuestFixed.h's guest forms on the host (home_guest_fixed_test.py part 2).
//
// Built by the .py in two ways, both as a guest (-DHOME_GUEST):
//   -DHG_HOST_TEST            every form; HG_TEST_WORDS (the words the sources
//                             relocate) and HG_TEST_EDGES come from the .py
//   no HG_HOST_TEST           PersonalData itself: the header replaces libnds'
//                             definition (a stand-in <nds/system.h> with libnds'
//                             include guard) and the guard keeps it out after
//                             a second include
// Exit 0 = every check held; otherwise each broken one is printed.
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef HG_HOST_TEST
typedef struct PERSONAL_DATA { uint8_t bytes[0x70]; } PERSONAL_DATA;   // what HG_PERSONAL_DATA points at
#endif
#include "common/homeGuestFixed.h"
#ifndef HG_HOST_TEST
#include <nds/system.h>   // again, as every other libnds header would
#endif

HgFixedCopy __hg_fixed;

#define SLOW_RESULT ((uintptr_t)0x5A5A5A00u)
static int slowCalls;
static uintptr_t slowAddr;
uintptr_t hgRelocateFixedSlow(uintptr_t addr)
{
	slowCalls++;
	slowAddr = addr;
	return SLOW_RESULT;
}

static jmp_buf unreachJump;
static unsigned unreachLine;
void hgGuestUnreachable(unsigned line)
{
	unreachLine = line;
	longjmp(unreachJump, 1);
}

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// Where each copied word lives, from HgFixedCopy's layout alone (not from
// hgRelocateFixed): 0 for a word with no copy.
static uintptr_t fieldOf(uint32_t a)
{
	if (a >= 0x02000400u && a <= 0x020004FFu)
		return (uintptr_t)&__hg_fixed.twlSettings[a - 0x02000400u];
	if (a >= 0x02FFFC80u && a <= 0x02FFFCEFu)
		return (uintptr_t)&__hg_fixed.personalData[a - 0x02FFFC80u];
	switch (a) {
	case 0x02003000u: return (uintptr_t)&__hg_fixed.backlightLevel;
	case 0x02FFE1A0u: return (uintptr_t)&__hg_fixed.twlHeaderMbk;
	case 0x02FFFDF0u: return (uintptr_t)&__hg_fixed.twlScfgBackup;
	}
	return 0;
}

#ifdef HG_HOST_TEST
static void checkWord(uint32_t a, uintptr_t viaConstant)
{
	slowCalls = 0;
	uintptr_t r = HG_RELOC(a);
	CHECK(fieldOf(a) != 0, "0x%08X has no field in HgFixedCopy", a);
	CHECK(slowCalls == 0, "HG_RELOC(0x%08X) took the slow path", a);
	CHECK(r == fieldOf(a), "HG_RELOC(0x%08X) is not its field (offset %ld from __hg_fixed)", a,
	      (long)(r - (uintptr_t)&__hg_fixed));
	CHECK(viaConstant == r, "HG_RELOC(0x%08X) written as a constant differs from the computed one", a);
	// read through it (only when it points into the copy: a wrong answer is reported above, not crashed on)
	size_t off = (size_t)(r - (uintptr_t)&__hg_fixed);
	if (fieldOf(a) && off < sizeof(__hg_fixed))
		CHECK(*(const uint8_t *)r == (uint8_t)((fieldOf(a) - (uintptr_t)&__hg_fixed) * 7 + 3),
		      "a read of 0x%08X is not the copy's byte", a);
}

static int reached;
static void skipper(void) { HG_GUEST_SKIP(); reached = 1; }
static int skipperReturn(void) { HG_GUEST_SKIP_RETURN(5); reached = 2; return 9; }
static const unsigned launcherLine = __LINE__; static void launcher(void) { HG_GUEST_UNREACHABLE(); reached = 3; }

static const uint32_t kWords[] = { HG_TEST_WORDS };
static const uint32_t kEdges[] = { HG_TEST_EDGES };
#endif

int main(void)
{
	for (size_t i = 0; i < sizeof(__hg_fixed); i++)
		((uint8_t *)&__hg_fixed)[i] = (uint8_t)(i * 7 + 3);

#ifdef HG_HOST_TEST
	// The spec's words, written as the sources write them (constants).
	checkWord(0x02000400u, HG_RELOC(0x02000400)); checkWord(0x02000401u, HG_RELOC(0x02000401));
	checkWord(0x02000402u, HG_RELOC(0x02000402)); checkWord(0x02000404u, HG_RELOC(0x02000404));
	checkWord(0x02000405u, HG_RELOC(0x02000405)); checkWord(0x02000406u, HG_RELOC(0x02000406));
	checkWord(0x02000444u, HG_RELOC(0x02000444)); checkWord(0x02000448u, HG_RELOC(0x02000448));
	checkWord(0x02003000u, HG_RELOC(0x02003000)); checkWord(0x02FFE1A0u, HG_RELOC(0x02FFE1A0));
	checkWord(0x02FFFDF0u, HG_RELOC(0x02FFFDF0)); checkWord(0x02FFFC80u, HG_RELOC(0x02FFFC80));
	// Every word a guest-built source relocates (from the source scan).
	for (size_t i = 0; i < sizeof(kWords) / sizeof(kWords[0]); i++)
		checkWord(kWords[i], HG_RELOC(kWords[i]));

	slowCalls = 0;
	CHECK((uintptr_t)HG_PERSONAL_DATA == (uintptr_t)__hg_fixed.personalData && slowCalls == 0,
	      "HG_PERSONAL_DATA is not __hg_fixed.personalData");

	// Just outside the copied ranges, and words with no copy: the slow path, with the address.
	for (size_t i = 0; i < sizeof(kEdges) / sizeof(kEdges[0]); i++) {
		slowCalls = 0;
		slowAddr = 0;
		uintptr_t r = HG_RELOC(kEdges[i]);
		CHECK(slowCalls == 1 && slowAddr == kEdges[i] && r == SLOW_RESULT,
		      "HG_RELOC(0x%08X) did not reach hgRelocateFixedSlow with its address (calls %d)", kEdges[i], slowCalls);
	}

	// A guest never evaluates the normal expression.
	int n = 0;
	int v = HG_GUEST_VALUE(++n, 7);
	CHECK(v == 7 && n == 0, "HG_GUEST_VALUE(++n, 7) gave %d and evaluated ++n %d time(s)", v, n);
	HG_NOT_IN_GUEST(n++);
	CHECK(n == 0, "HG_NOT_IN_GUEST(n++) ran its statement");
	__hg_fixed.valid = 0;
	CHECK(!HG_TWL_SETTINGS_CAPTURED, "HG_TWL_SETTINGS_CAPTURED without HGA_FIXED_DSI_SETTINGS");
	__hg_fixed.valid = HGA_FIXED_DSI_SETTINGS;
	CHECK(HG_TWL_SETTINGS_CAPTURED, "HG_TWL_SETTINGS_CAPTURED ignores HGA_FIXED_DSI_SETTINGS");
	CHECK(HG_GUEST_ARM7_STATUS == 0x7u, "HG_GUEST_ARM7_STATUS is 0x%X", HG_GUEST_ARM7_STATUS);

	// The skip forms leave at once; HG_GUEST_UNREACHABLE leaves Home with its line.
	reached = 0;
	skipper();
	CHECK(reached == 0, "HG_GUEST_SKIP() did not return");
	CHECK(skipperReturn() == 5 && reached == 0, "HG_GUEST_SKIP_RETURN(5) did not return 5");
	if (setjmp(unreachJump) == 0) {
		launcher();
		CHECK(0, "HG_GUEST_UNREACHABLE() fell through");
	}
	CHECK(reached == 0 && unreachLine == launcherLine, "HG_GUEST_UNREACHABLE() reported line %u, not %u",
	      unreachLine, launcherLine);
	printf("forms: the 12 named words and the %zu the sources relocate read __hg_fixed, %zu edges reach the slow path, "
	       "PersonalData, the value and skip forms\n", sizeof(kWords) / sizeof(kWords[0]), sizeof(kEdges) / sizeof(kEdges[0]));
#else
	CHECK((uintptr_t)PersonalData == (uintptr_t)__hg_fixed.personalData,
	      "PersonalData is not __hg_fixed.personalData after <nds/system.h> is included again");
	CHECK(fieldOf(0x02FFFC80u) == (uintptr_t)PersonalData, "PersonalData is not the copy of 0x02FFFC80");
	printf("PersonalData: libnds' definition replaced by the copy, and it stays replaced\n");
#endif
	return failures ? 1 : 0;
}
