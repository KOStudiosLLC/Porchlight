/* The memory card's driver (../dldi), built before this. */
	.section .rodata.driverImage, "a", %progbits
	.balign 4
	.global driverImage, driverImageEnd
driverImage:
	.incbin "../dldi/card.bin"
	.balign 4
driverImageEnd:
