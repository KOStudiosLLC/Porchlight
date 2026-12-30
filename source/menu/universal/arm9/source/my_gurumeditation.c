/*---------------------------------------------------------------------------------

  Copyright (C) 2005
  	Dave Murphy (WinterMute)

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any
  damages arising from the use of this software.

  Permission is granted to anyone to use this software for any
  purpose, including commercial applications, and to alter it and
  redistribute it freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you
     must not claim that you wrote the original software. If you use
     this software in a product, an acknowledgment in the product
     documentation would be appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and
     must not be misrepresented as being the original software.
  3. This notice may not be removed or altered from any source
     distribution.

---------------------------------------------------------------------------------*/

#include <nds/ndstypes.h>
#include <nds/memory.h>
#include <nds/bios.h>

#include <nds/arm9/video.h>
#include <nds/arm9/console.h>
#include <nds/arm9/exceptions.h>
#include <nds/arm9/background.h>

#include <stdio.h>

// Modern-toolchain port: old libnds's exceptionRegisters (a global array
// the assembly exception trampoline populated before calling the
// handler) is gone from modern libnds (confirmed absent from nds/system.h
// and nds/ipc.h). The real modern replacement is nds/arm9/exceptions.h's
// own ExcptContext struct (r[16]/cpsr/spsr/cp15cr/excpt_cpsr), passed
// directly to the handler callback instead of read from a global.
//
// This file's own hand-rolled ARMShift()/getExceptionAddress() (opcode-
// decoding logic to recover a data-abort's real fault address) are
// REMOVED, not ported field-by-field: modern nds/arm9/exceptions.h now
// ships a real, maintained getExceptionAddress(const ExcptContext*, u32
// opcodeAddress) of its own (confirmed present, not merely declared -
// it's the direct evolution of this same function, deriving thumb/ARM32
// mode from ctx itself instead of a separate caller-supplied flag). Using
// the real library implementation instead of a hand-rolled copy avoids
// re-deriving the modern ExcptContext-based opcode decoder by hand here,
// the same "prefer the maintained implementation" choice already made
// for dldiFixDriverAddresses in dldi.c.

static const char *registerNames[] =
	{	"r0","r1","r2","r3","r4","r5","r6","r7",
		"r8 ","r9 ","r10","r11","r12","sp ","lr ","pc " };

extern const char __itcm_start[];

// What the dump worked out, for the crash record (set by myGuruMeditationDump).
static u32 s_codeAddress, s_exceptionAddress, s_kind;
static volatile int s_inHandler;

static void SetBrightness(u8 screen, s8 bright) {
	u16 mode = 1 << 14;

	if (bright < 0) {
		mode = 2 << 14;
		bright = -bright;
	}
	if (bright > 31)
		bright = 31;
	*(vu16 *)(0x0400006C + (0x1000 * screen)) = bright + mode;
}

#ifdef START_PICTURE
void startPictureOff(void);	// the menu's start scene (startPicture.h)
#endif
//---------------------------------------------------------------------------------
void myGuruMeditationDump(const ExcptContext *ctx) {
//---------------------------------------------------------------------------------
#ifdef START_PICTURE
	startPictureOff();
#endif
	consoleDemoInit();

	BG_PALETTE_SUB[0] = RGB15(31,0,0);
	BG_PALETTE_SUB[255] = RGB15(31,31,31);

	iprintf("\x1b[5CGuru Meditation Error!\n");
	// getCPSR() (old libnds) is gone; the CPU mode the exception vector
	// put us in (what this check is actually testing - data abort mode
	// 0x17 vs undefined-instruction mode) is now delivered directly as
	// ctx->excpt_cpsr (ExcptContext's own field for exactly this),
	// rather than read live via a function call from inside the handler.
	u32	currentMode = ctx->excpt_cpsr & 0x1f;
	u32 thumbState = ((*(u32*)0x02FFFD90) & 0x20);

	u32 codeAddress, exceptionAddress = 0;

	int offset = 8;

	// Modern-toolchain fix (lead-flagged, source-verified against
	// Calico's own real exception vector - source/nds/arm9/
	// excpt_handler.32.s, fetched and read directly, not guessed):
	//   __arm_excpt_dabt: sub lr, lr, #8
	//   __arm_excpt_pabt: sub lr, lr, #4
	// Both run BEFORE __excpt_entry pushes {r12, lr} to build the saved
	// ExcptContext - so ctx->r[15] (mode 0x17, abort - this branch
	// covers both data and prefetch abort, which land in the same CPU
	// mode) is ALREADY the corrected fault-instruction address by the
	// time this C handler ever runs. This is a genuine Calico-vs-legacy
	// difference: classic libnds's own trampoline did not pre-correct,
	// so this hand-written "- offset" was correct there; ported
	// unchanged here it double-subtracts, landing 8 bytes (4 Thumb
	// instructions) before the real fault instruction. Confirmed against
	// a real captured fault (native-sdk-cd5a92a6-20260917): raw
	// ctx->r[15] = 0x02093c6c, addr2line/disassembly-verified as the
	// actual faulting `ldr r3,[r1,#0]` (systemdetails.cpp's WRAM-B
	// probe); the old "- 8" produced 0x02093c64 (`movs r1,#220`, not a
	// memory instruction at all - the "fault address" it then decoded
	// from that wrong opcode was itself meaningless, not a real
	// diagnostic). The undefined-instruction branch below is unchanged:
	// __arm_excpt_und applies no lr correction at all in the same real
	// vector source, so that branch's own existing offset=2/4 logic is
	// still correct and still needed there.
	if ( currentMode == 0x17 ) {
		iprintf ("\x1b[10Cdata abort!\n\n");
		codeAddress = ctx->r[15];
		if (	(codeAddress > 0x02000000 && codeAddress < 0x02400000) ||
				(codeAddress > (u32)__itcm_start && codeAddress < (u32)(__itcm_start + 32768)) )
			exceptionAddress = getExceptionAddress( ctx, codeAddress);
		else
			exceptionAddress = codeAddress;

	} else {
		if (thumbState)
			offset = 2;
		else
			offset = 4;
		iprintf("\x1b[5Cundefined instruction!\n\n");
		codeAddress = ctx->r[15] - offset;
		exceptionAddress = codeAddress;
	}

	s_codeAddress = codeAddress;
	s_exceptionAddress = exceptionAddress;
	s_kind = (currentMode == 0x17) ? 1u : 2u;	// CRASH_KIND_ABORT : CRASH_KIND_UNDEFINED
	iprintf("  pc: %08lX addr: %08lX\n\n",codeAddress,exceptionAddress);

	int i;
	for ( i=0; i < 8; i++ ) {
		iprintf(	"  %s: %08lX   %s: %08lX\n",
		registerNames[i], ctx->r[i],
		registerNames[i+8],ctx->r[i+8]);
	}
	iprintf("\n");
	u32 *stack = (u32 *)ctx->r[13];
	for ( i=0; i<10; i++ ) {
		iprintf( "\x1b[%d;2H%08lX:  %08lX %08lX", i + 14, (u32)&stack[i*2],stack[i*2], stack[(i*2)+1] );
	}

	SetBrightness(0, 0);
	SetBrightness(1, 0);
}

// setExceptionHandler() (nds/arm9/exceptions.h) now requires this exact
// signature (ExcptHandler = void(*)(ExcptContext*, unsigned)) - the
// incompatible-pointer-type error this fixes is real: the old bare
// void(*)() this handler used to be does not match it.
// Crash records (lane G6, universal/include/common/crashRecord.h). The menu
// (romsel_dsimenutheme/arm9/source/navCrashRecord.cpp) supplies the real one; every
// other program linking this file gets this no-op and behaves exactly as before.
__attribute__((weak)) int crashRecordCapture(const ExcptContext *ctx, u32 kind, u32 codeAddress, u32 faultAddress) {
	(void)ctx; (void)kind; (void)codeAddress; (void)faultAddress;
	return 0;
}

//---------------------------------------------------------------------------------
static void myHandler(ExcptContext *ctx, unsigned flags) {
//---------------------------------------------------------------------------------
	(void)flags;
	// A second exception while this one is being reported (a bad stack read,
	// say) must not start over: the first report already shows.
	if (s_inHandler) while(1) swiDelay(100);
	s_inHandler = 1;
	myGuruMeditationDump(ctx);
	// RAM only, no card, no heap: the next boot writes the file.
	if (crashRecordCapture(ctx, s_kind, s_codeAddress, s_exceptionAddress))
		iprintf("\x1b[13;2HCrash record kept.");
	while(1) swiDelay(100);
}

//---------------------------------------------------------------------------------
void myExceptionHandler() {
//---------------------------------------------------------------------------------
	setExceptionHandler(myHandler) ;
}
