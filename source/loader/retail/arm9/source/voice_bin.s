@ NOT USED ANY MORE: the sound is a file of the loader's own now (nitro:/0voice.bin, waitScene.c). Nothing refers to this, so the linker leaves it out.
	.section .data
	.balign 32
	.global voice_bin
voice_bin:
	.incbin "../../beadsound/voice.bin"
	.balign 32
