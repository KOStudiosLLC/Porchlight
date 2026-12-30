// Planted faults for stage 1b's write watch and image check (product/lanes/M3). TEST IMAGES ONLY:
// emulator, never a card. Compiled in only with make HG_HW_PLANT=<n> in a hardware guest
// (HOME_GUEST_HW=1); a normal build never includes this file, so its bytes do not change.
//
// About 60 vertical blanks into a visit Home's own code makes ONE hardware write that
// homeGuestAbi.h section 6c forbids (kind 13: a second one two blanks later). The write watch
// (lanes/M3/tools/watch-run.py) must fail the run and name the word; the image check
// (guest_image_check.py --kind menu-hw) must refuse the image for the kinds it can see.
//   0  nothing (the control: the image with the switch in, no write)
//   1  main engine mosaic              2  main engine rotation word      3  main engine window edge
//   4  main engine layer 0 scroll      5  block-transfer channel 1       6  a 3D port
//   7  timer 0                         8  second engine's hidden scroll  9  a power bit of the screen power word
//  10  a DSi configuration word       11  the 3D bit of display control 12  mosaic through an address worked out
//  13  the capture word in two frames 14  timer 0's interrupt enabled       at run time (the image check cannot see it)
#pragma once
#if defined(HOME_GUEST_HW) && defined(HG_HW_PLANT)
#define HG_PLANT_W16(a) (*(volatile unsigned short *)(a))
#define HG_PLANT_W32(a) (*(volatile unsigned long *)(a))
static inline void hgHwPlant(unsigned long vblanks)
{
	static unsigned char fired;
	static volatile unsigned long offset = 0x4E;
	if (vblanks < 60u || fired >= 2u) return;
	if (fired == 1u) {
		if (HG_HW_PLANT == 13 && vblanks >= 62u) { fired = 2u; HG_PLANT_W32(0x04000064) = 0; }
		return;
	}
	fired = 1u;
	switch (HG_HW_PLANT) {
	case 1:  HG_PLANT_W16(0x0400004C) = 0; break;
	case 2:  HG_PLANT_W16(0x04000020) = 0x100; break;
	case 3:  HG_PLANT_W16(0x04000040) = 0; break;
	case 4:  HG_PLANT_W16(0x04000010) = 0; break;
	case 5:  HG_PLANT_W16(0x040000C6) = 0; break;
	case 6:  HG_PLANT_W32(0x04000350) = 0; break;
	case 7:  HG_PLANT_W16(0x04000102) = 0; break;
	case 8:  HG_PLANT_W16(0x04001010) = 0; break;
	case 9:  HG_PLANT_W16(0x04000304) = HG_PLANT_W16(0x04000304) ^ 0x0008u; break;
	case 10: HG_PLANT_W16(0x04004004) = HG_PLANT_W16(0x04004004); break;
	case 11: HG_PLANT_W32(0x04000000) = HG_PLANT_W32(0x04000000) | 8u; break;
	case 12: HG_PLANT_W16(0x04000000u + offset) = 0; break;
	case 13: HG_PLANT_W32(0x04000064) = 0; break;
	case 14: HG_PLANT_W32(0x04000210) = HG_PLANT_W32(0x04000210) | 8u; break;
	default: break;
	}
}
#endif
