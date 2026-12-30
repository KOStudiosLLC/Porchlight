#include <nds/ndstypes.h>
#include <nds/arm9/exceptions.h>
#include "igm_text.h"
#include "locations.h"
#include "cardengine_header_arm9.h"
#if defined(HOME_KEEPER) && defined(TWLSDK) && !defined(DLDI)
#include "home_keeper.h"
#define EXCEPTIONS_TAKEN KPR_WATCHES()
#else
#define EXCEPTIONS_TAKEN 0
#endif

#define dsiBios BIT(11)
#define bypassExceptionHandler BIT(16)
#define resetOnFirstException BIT(19)
#define resetOnEveryException BIT(20)

#define EXCEPTION_VECTOR_SDK1	(*(VoidFn *)(0x27FFD9C))

extern cardengineArm9* volatile ce9;

extern u32 exceptionAddr;

extern s8 mainScreen;
extern vu32* volatile sharedAddr;

//---------------------------------------------------------------------------------
void userException() {
//---------------------------------------------------------------------------------
	sharedAddr[0] = 0x524F5245; // 'EROR'

	#ifndef TWLSDK
	if ((ce9->valueBits & resetOnFirstException) || (ce9->valueBits & resetOnEveryException)) {
		ce9->valueBits &= ~resetOnFirstException;

		extern void reset(u32 param, u32 tid2);
		reset(0, 0);
	}
	#endif

	extern void inGameMenu(s32* exRegisters);
	while (1) {
		sharedAddr[5] = 0x4C4D4749; // 'IGML'
		inGameMenu(exceptionRegisters);
	}
}

#if defined(HOME_GUEST) && !defined(TWLSDK) && !defined(DLDI)
/* The pointer leads through homeWatchEntry (exceptionHandler.s): to enterException, or to the write watch (home_supervisor.h) once
 * that stands. Then in any case, whatever the game's library has put there meanwhile. */
void setExceptionHandler2() {
	extern u32 homeWatchEntry[2];
	const u32 pointer = (ce9->valueBits & dsiBios) ? 0x02FFFD9C : 0x027FFD9C;
	u32 entry = (u32)homeWatchEntry;
	if (homeWatchEntry[1] == (u32)enterException) {
		if (ce9->valueBits & bypassExceptionHandler) entry = 0;
		exceptionAddr = pointer - 12;
		exceptionStack = (u32)EXCEPTION_STACK_LOCATION;
		*exceptionC = userException;
	}
	*(vu32*)pointer = entry;
}
#else
//---------------------------------------------------------------------------------
void setExceptionHandler2() {
//---------------------------------------------------------------------------------
	#ifdef TWLSDK
	if (EXCEPTIONS_TAKEN) return;
	if (EXCEPTION_VECTOR == ((ce9->valueBits & bypassExceptionHandler) ? 0 : enterException) && *exceptionC == userException) return;
	#else
	if (!(ce9->valueBits & dsiBios)) {
		if (EXCEPTION_VECTOR_SDK1 == ((ce9->valueBits & bypassExceptionHandler) ? 0 : enterException) && *exceptionC == userException) return;
	} else {
		if (EXCEPTION_VECTOR == ((ce9->valueBits & bypassExceptionHandler) ? 0 : enterException) && *exceptionC == userException) return;
	}
	#endif

	#ifndef TWLSDK
	if (!(ce9->valueBits & dsiBios)) {
		exceptionAddr = 0x027FFD90;
	}
	#endif
	#ifdef TWLSDK
	exceptionStack = (u32)EXCEPTION_STACK_LOCATION_SDK5;
	EXCEPTION_VECTOR = (ce9->valueBits & bypassExceptionHandler) ? 0 : enterException;
	#else
	exceptionStack = (u32)EXCEPTION_STACK_LOCATION;
	if (!(ce9->valueBits & dsiBios)) {
		EXCEPTION_VECTOR_SDK1 = (ce9->valueBits & bypassExceptionHandler) ? 0 : enterException;
	} else {
		EXCEPTION_VECTOR = (ce9->valueBits & bypassExceptionHandler) ? 0 : enterException;
	}
	#endif
	*exceptionC = userException;
}
#endif
