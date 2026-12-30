@ Nothing, as long as it takes (../../pack.sh). Nobody uses it: the Makefile's -u keeps it in.
	.section .rodata.packPad, "a"
	.balign 4
	.global packPad
packPad:
	.incbin "../pad.bin"
