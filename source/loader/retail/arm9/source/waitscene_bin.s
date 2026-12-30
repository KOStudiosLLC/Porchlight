@ NOT USED ANY MORE: the menu brings the wait's scene along, or it is read from this program's own files (nitro:/0scene.bin, waitScene.c). Nothing refers to this, so the linker leaves it out.
	.section .rodata
	.balign 4
	.global waitscene_bin
	.global waitscene_bin_end
waitscene_bin:
	.incbin "../../waitscene/waitscene.bin"
	.balign 4
waitscene_bin_end:
