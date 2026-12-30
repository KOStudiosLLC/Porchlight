/* Guest Home (HOME_GUEST=1): the supervisor v2 image and the Stage 1 stand-in
 * guest, built before the bootloader (retail/Makefile) and installed into the
 * Home arena at game boot by homeGuestInstall.c. Paths are relative to the
 * bootloader's build folder. */
#if defined(HOME_GUEST) && defined(HOME_RESIDENT_PROOF)
	.section .rodata.homeGuestPayload, "a", %progbits
	.balign 4
#ifdef HOME_KEPT_ONLY	/* loadi2, which starts some of the DSi-only titles: Home only as the resident part's (home_keeper.h) */
	.global homeStandinGuestStart, homeStandinGuestEnd
homeStandinGuestStart:
homeStandinGuestEnd:
#else
#if defined(HOME_KEEPER) && !defined(HOME_HUD)
#error "HOME_KEEPER needs HOME_HUD: the supervisor of a DS-mode game is in homehud.bin"
#endif
#ifndef HOME_HUD                 /* (with it the supervisor is in homehud.bin: homeGuestInstall.c supervisorLoad) */
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
	.global homeSupervisorRawBytes
homeSupervisorRawBytes:
	.incbin "../../homesupervisor/homesupervisor.bin", 8, 4
#endif
	.global homeSupervisorImageStart
	.global homeSupervisorImageEnd
homeSupervisorImageStart:
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
	.incbin "../../homesupervisor/homesupervisor.lz77"
#else
	.incbin "../../homesupervisor/homesupervisor.bin"
#endif
homeSupervisorImageEnd:
	.balign 4
#endif
	.global homeStandinGuestStart
	.global homeStandinGuestEnd
homeStandinGuestStart:
	.incbin "../../homeguest/standin/standin.hgi"
homeStandinGuestEnd:
	.balign 4
#endif
#endif
