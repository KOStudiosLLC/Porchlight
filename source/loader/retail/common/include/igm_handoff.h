#ifndef IGM_HANDOFF_H
#define IGM_HANDOFF_H
/* Paired ARM9/ARM7 handshake on sharedAddr[5], for the opening of the in-game menu and for every way out of it (Resume, Reset Game, Quit).
 * No phase is a pulse: the sender holds it until the receiving processor advances. A word that was there only while the ARM7 had the card was
 * missed whenever the ARM9 came later, and then both stood still for good. */
#define IGM_LOADED       0x524D4749u /* IGMR: ARM7 has put the menu into the borrowed RAM */
#define IGM_UNLOAD_READY 0x554D4749u /* IGMU: ARM9 has left the borrowed image */
#define IGM_UNLOAD_DONE  0x444D4749u /* IGMD: ARM7 restored the borrowed RAM */
#endif
