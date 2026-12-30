@ The menu's first instructions. Unlaunch clears the palettes and video memory right before it starts a program,
@ so both screens are black until the program makes them white. When Home's Close or Switch opens the menu
@ directly, white is on the screens before and must stay: set it here, before the start-up code copies the
@ program (the ordinary start is __ds9_bootstub, right behind). The link's entry point is menuEntry (arm9/Makefile).
@ A Switch keeps the paper of the next game's scene on them instead (homePaper.c, which looks more closely a moment later).
@ After a Close the menu's own ground is on them (home_close.h), after the Settings or the manual too (pagePaper.h):
@ those are started by the menu's own loader, which leaves the palettes and the display as they are.
@ .bootstub begins 0x800 bytes into the file; Unlaunch overwrites everything before that.
@ Not in a Home image: naming __ds9_bootstub alone would link the whole start-up code into it.
#ifndef HOME_GUEST
	.section .bootstub, "ax", %progbits
	.arm
	.align	2
	.global	menuEntry
	.type	menuEntry, %function
menuEntry:
	b	.Lbegin
	.word	0x54535248		@ 'HRST': this menu starts the last game again without showing itself (home_close.h)
.Lbegin:
	mov	r4, #0x04000000
	add	r5, r4, #0x1000
#ifdef START_PICTURE
	ldr	r0, =0x02000200		@ boot.nds has put its pictures on (start_picture.h)
	ldmia	r0, {r1, r2}
	ldr	r3, =0x54434950
	cmp	r1, r3
	mvneq	r1, r1
	cmpeq	r1, r2
	beq	__ds9_bootstub
#endif
	mov	r3, #0x05000000		@ a page's mark: everything is on already
	add	r0, r3, #0x400
	ldrh	r1, [r3, #2]
	ldr	r2, =0x4150
	cmp	r1, r2
	ldreqh	r1, [r0, #2]
	ldreq	r2, =0x4547
	cmpeq	r1, r2
	beq	__ds9_bootstub
	mov	r0, #0x02000000		@ the reboot area: a Switch's bit, 'RSET', the request
	ldmia	r0, {r1, r2}
	ldr	r3, =0x54455352
	cmp	r2, r3
	bne	.Lwhite
	add	r0, r0, #0x100
	tst	r1, #0x20
	bne	.Lswitch
	ldmia	r0, {r1, r2, r3}	@ a Close's mark, its complement and the two colours
	ldr	r0, =0x534C4348
	cmp	r1, r0
	mvneq	r1, r1
	cmpeq	r1, r2
	bne	.Lwhite
	mov	r1, r3, lsl #16
	mov	r1, r1, lsr #16
	mov	r2, r3, lsr #16
	b	.Lcolours
.Lswitch:
	ldr	r1, [r0]
	ldr	r2, =0x31575348
	cmp	r1, r2
	bne	.Lwhite
	ldrh	r1, [r0, #36]		@ pathBytes: the colours lie behind the path (home_switch.h)
	cmp	r1, #208
	bhs	.Lwhite
	ldrh	r1, [r0, #0xF8]
	ldrh	r2, [r0, #0xFA]
.Lcolours:
	and	r3, r1, r2
	tst	r3, #0x8000
	beq	.Lwhite
	ldr	r0, =0x8203
	add	r3, r4, #0x300
	strh	r0, [r3, #4]		@ REG_POWERCNT: both engines, the first above
	mov	r3, #0x05000000
	strh	r1, [r3]
	add	r3, r3, #0x400
	strh	r2, [r3]
	mov	r0, #0x10000		@ on, without a layer
	str	r0, [r4]
	str	r0, [r5]
	mov	r0, #0
	b	.Lbright
.Lwhite:
#ifdef PAGE_ENTRY			// the Settings or the manual (pageEntry.s): anything else is as it was
	b	__ds9_bootstub
#endif
	ldr	r0, =0x401F
.Lbright:
	strh	r0, [r4, #0x6C]		@ REG_MASTER_BRIGHT
	strh	r0, [r5, #0x6C]
	b	__ds9_bootstub
	.pool
#endif
