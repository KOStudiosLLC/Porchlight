028957b4 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette>:
 28957b4:	b5f0      	push	{r4, r5, r6, r7, lr}
 28957b6:	4657      	mov	r7, sl
 28957b8:	46de      	mov	lr, fp
 28957ba:	464e      	mov	r6, r9
 28957bc:	4645      	mov	r5, r8
 28957be:	001c      	movs	r4, r3
 28957c0:	b5e0      	push	{r5, r6, r7, lr}
 28957c2:	0017      	movs	r7, r2
 28957c4:	2201      	movs	r2, #1
 28957c6:	468a      	mov	sl, r1
 28957c8:	21c0      	movs	r1, #192	@ 0xc0
 28957ca:	4b53      	ldr	r3, [pc, #332]	@ (2895918 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x164>)
 28957cc:	b08b      	sub	sp, #44	@ 0x2c
 28957ce:	551a      	strb	r2, [r3, r4]
 28957d0:	9b17      	ldr	r3, [sp, #92]	@ 0x5c
 28957d2:	0489      	lsls	r1, r1, #18
 28957d4:	069b      	lsls	r3, r3, #26
 28957d6:	0e1a      	lsrs	r2, r3, #24
 28957d8:	185b      	adds	r3, r3, r1
 28957da:	0e1b      	lsrs	r3, r3, #24
 28957dc:	9308      	str	r3, [sp, #32]
 28957de:	2300      	movs	r3, #0
 28957e0:	4683      	mov	fp, r0
 28957e2:	9d14      	ldr	r5, [sp, #80]	@ 0x50
 28957e4:	9e15      	ldr	r6, [sp, #84]	@ 0x54
 28957e6:	9306      	str	r3, [sp, #24]
 28957e8:	2c00      	cmp	r4, #0
 28957ea:	d005      	beq.n	28957f8 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x44>
 28957ec:	3201      	adds	r2, #1
 28957ee:	3b80      	subs	r3, #128	@ 0x80
 28957f0:	4313      	orrs	r3, r2
 28957f2:	061b      	lsls	r3, r3, #24
 28957f4:	0e1b      	lsrs	r3, r3, #24
 28957f6:	9306      	str	r3, [sp, #24]
 28957f8:	23d0      	movs	r3, #208	@ 0xd0
 28957fa:	465a      	mov	r2, fp
 28957fc:	005b      	lsls	r3, r3, #1
 28957fe:	5cd0      	ldrb	r0, [r2, r3]
 2895800:	2800      	cmp	r0, #0
 2895802:	d102      	bne.n	289580a <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x56>
 2895804:	4658      	mov	r0, fp
 2895806:	f7ff fcf7 	bl	28951f8 <_ZN11FontGraphic12capCentreRowEv.part.0>
 289580a:	19c0      	adds	r0, r0, r7
 289580c:	1d03      	adds	r3, r0, #4
 289580e:	9309      	str	r3, [sp, #36]	@ 0x24
 2895810:	23a2      	movs	r3, #162	@ 0xa2
 2895812:	465a      	mov	r2, fp
 2895814:	33ff      	adds	r3, #255	@ 0xff
 2895816:	56d0      	ldrsb	r0, [r2, r3]
 2895818:	2800      	cmp	r0, #0
 289581a:	db00      	blt.n	289581e <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x6a>
 289581c:	e073      	b.n	2895906 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x152>
 289581e:	4659      	mov	r1, fp
 2895820:	2200      	movs	r2, #0
 2895822:	54ca      	strb	r2, [r1, r3]
 2895824:	23ce      	movs	r3, #206	@ 0xce
 2895826:	005b      	lsls	r3, r3, #1
 2895828:	58cb      	ldr	r3, [r1, r3]
 289582a:	2b00      	cmp	r3, #0
 289582c:	d04b      	beq.n	28958c6 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x112>
 289582e:	68cb      	ldr	r3, [r1, #12]
 2895830:	2b00      	cmp	r3, #0
 2895832:	dd48      	ble.n	28958c6 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x112>
 2895834:	4658      	mov	r0, fp
 2895836:	f7ff fd79 	bl	289532c <_ZN11FontGraphic9stemsBoldEv.part.0.constprop.0>
 289583a:	4681      	mov	r9, r0
 289583c:	23c0      	movs	r3, #192	@ 0xc0
 289583e:	4264      	negs	r4, r4
 2895840:	021b      	lsls	r3, r3, #8
 2895842:	401c      	ands	r4, r3
 2895844:	4b35      	ldr	r3, [pc, #212]	@ (289591c <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x168>)
 2895846:	18e3      	adds	r3, r4, r3
 2895848:	9307      	str	r3, [sp, #28]
 289584a:	2300      	movs	r3, #0
 289584c:	4698      	mov	r8, r3
 289584e:	2d00      	cmp	r5, #0
 2895850:	d008      	beq.n	2895864 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0xb0>
 2895852:	0034      	movs	r4, r6
 2895854:	2300      	movs	r3, #0
 2895856:	8822      	ldrh	r2, [r4, #0]
 2895858:	2a0a      	cmp	r2, #10
 289585a:	d037      	beq.n	28958cc <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x118>
 289585c:	3301      	adds	r3, #1
 289585e:	3402      	adds	r4, #2
 2895860:	429d      	cmp	r5, r3
 2895862:	d1f8      	bne.n	2895856 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0xa2>
 2895864:	2401      	movs	r4, #1
 2895866:	002f      	movs	r7, r5
 2895868:	4264      	negs	r4, r4
 289586a:	9b16      	ldr	r3, [sp, #88]	@ 0x58
 289586c:	2b01      	cmp	r3, #1
 289586e:	d036      	beq.n	28958de <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x12a>
 2895870:	9a16      	ldr	r2, [sp, #88]	@ 0x58
 2895872:	4653      	mov	r3, sl
 2895874:	2a02      	cmp	r2, #2
 2895876:	d106      	bne.n	2895886 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0xd2>
 2895878:	464a      	mov	r2, r9
 289587a:	0039      	movs	r1, r7
 289587c:	0030      	movs	r0, r6
 289587e:	f7fe fe5d 	bl	289453c <_ZL15navSysTextWidthPKDsji>
 2895882:	4653      	mov	r3, sl
 2895884:	1a1b      	subs	r3, r3, r0
 2895886:	464a      	mov	r2, r9
 2895888:	9205      	str	r2, [sp, #20]
 289588a:	9a06      	ldr	r2, [sp, #24]
 289588c:	9702      	str	r7, [sp, #8]
 289588e:	9204      	str	r2, [sp, #16]
 2895890:	9a08      	ldr	r2, [sp, #32]
 2895892:	9601      	str	r6, [sp, #4]
 2895894:	9203      	str	r2, [sp, #12]
 2895896:	465a      	mov	r2, fp
 2895898:	79d1      	ldrb	r1, [r2, #7]
 289589a:	9807      	ldr	r0, [sp, #28]
 289589c:	4642      	mov	r2, r8
 289589e:	434a      	muls	r2, r1
 28958a0:	9909      	ldr	r1, [sp, #36]	@ 0x24
 28958a2:	1852      	adds	r2, r2, r1
 28958a4:	2180      	movs	r1, #128	@ 0x80
 28958a6:	9200      	str	r2, [sp, #0]
 28958a8:	0049      	lsls	r1, r1, #1
 28958aa:	22c0      	movs	r2, #192	@ 0xc0
 28958ac:	f7fe fc3e 	bl	289412c <_ZL14navSysTextDrawPhiiiiPKDsjhhi>
 28958b0:	1c63      	adds	r3, r4, #1
 28958b2:	d021      	beq.n	28958f8 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x144>
 28958b4:	3401      	adds	r4, #1
 28958b6:	42ac      	cmp	r4, r5
 28958b8:	d828      	bhi.n	289590c <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x158>
 28958ba:	2301      	movs	r3, #1
 28958bc:	1b2d      	subs	r5, r5, r4
 28958be:	0064      	lsls	r4, r4, #1
 28958c0:	1936      	adds	r6, r6, r4
 28958c2:	4498      	add	r8, r3
 28958c4:	e7c3      	b.n	289584e <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x9a>
 28958c6:	2300      	movs	r3, #0
 28958c8:	4699      	mov	r9, r3
 28958ca:	e7b7      	b.n	289583c <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x88>
 28958cc:	1ba4      	subs	r4, r4, r6
 28958ce:	002f      	movs	r7, r5
 28958d0:	1064      	asrs	r4, r4, #1
 28958d2:	42a5      	cmp	r5, r4
 28958d4:	d9c9      	bls.n	289586a <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0xb6>
 28958d6:	9b16      	ldr	r3, [sp, #88]	@ 0x58
 28958d8:	0027      	movs	r7, r4
 28958da:	2b01      	cmp	r3, #1
 28958dc:	d1c8      	bne.n	2895870 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0xbc>
 28958de:	464a      	mov	r2, r9
 28958e0:	0039      	movs	r1, r7
 28958e2:	0030      	movs	r0, r6
 28958e4:	f7fe fe2a 	bl	289453c <_ZL15navSysTextWidthPKDsji>
 28958e8:	2380      	movs	r3, #128	@ 0x80
 28958ea:	005b      	lsls	r3, r3, #1
 28958ec:	1a18      	subs	r0, r3, r0
 28958ee:	0fc3      	lsrs	r3, r0, #31
 28958f0:	181b      	adds	r3, r3, r0
 28958f2:	105b      	asrs	r3, r3, #1
 28958f4:	4453      	add	r3, sl
 28958f6:	e7c6      	b.n	2895886 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0xd2>
 28958f8:	b00b      	add	sp, #44	@ 0x2c
 28958fa:	bcf0      	pop	{r4, r5, r6, r7}
 28958fc:	46bb      	mov	fp, r7
 28958fe:	46b2      	mov	sl, r6
 2895900:	46a9      	mov	r9, r5
 2895902:	46a0      	mov	r8, r4
 2895904:	bdf0      	pop	{r4, r5, r6, r7, pc}
 2895906:	1e43      	subs	r3, r0, #1
 2895908:	4198      	sbcs	r0, r3
 289590a:	e796      	b.n	289583a <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x86>
 289590c:	002b      	movs	r3, r5
 289590e:	0022      	movs	r2, r4
 2895910:	4903      	ldr	r1, [pc, #12]	@ (2895920 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x16c>)
 2895912:	4804      	ldr	r0, [pc, #16]	@ (2895924 <_ZN11FontGraphic12printControlEiibSt17basic_string_viewIDsSt11char_traitsIDsEE9Alignment11FontPalette+0x170>)
 2895914:	f76a fcaa 	bl	280026c <_ZSt24__throw_out_of_range_fmtPKcz>
 2895918:	02b0d610 	.word	0x02b0d610
 289591c:	02c01250 	.word	0x02c01250
 2895920:	0292e0a8 	.word	0x0292e0a8
 2895924:	0292e0c4 	.word	0x0292e0c4

028951f8 <_ZN11FontGraphic12capCentreRowEv.part.0>:
 28951f8:	b5f0      	push	{r4, r5, r6, r7, lr}
 28951fa:	464e      	mov	r6, r9
 28951fc:	46de      	mov	lr, fp
 28951fe:	4657      	mov	r7, sl
 2895200:	4645      	mov	r5, r8
 2895202:	b5e0      	push	{r5, r6, r7, lr}
 2895204:	0006      	movs	r6, r0
 2895206:	79c0      	ldrb	r0, [r0, #7]
 2895208:	b093      	sub	sp, #76	@ 0x4c
 289520a:	2800      	cmp	r0, #0
 289520c:	d002      	beq.n	2895214 <_ZN11FontGraphic12capCentreRowEv.part.0+0x1c>
 289520e:	3801      	subs	r0, #1
 2895210:	05c0      	lsls	r0, r0, #23
 2895212:	0e00      	lsrs	r0, r0, #24
 2895214:	23d0      	movs	r3, #208	@ 0xd0
 2895216:	005b      	lsls	r3, r3, #1
 2895218:	54f0      	strb	r0, [r6, r3]
 289521a:	3b04      	subs	r3, #4
 289521c:	58f5      	ldr	r5, [r6, r3]
 289521e:	2d00      	cmp	r5, #0
 2895220:	d019      	beq.n	2895256 <_ZN11FontGraphic12capCentreRowEv.part.0+0x5e>
 2895222:	68f2      	ldr	r2, [r6, #12]
 2895224:	2a00      	cmp	r2, #0
 2895226:	dd16      	ble.n	2895256 <_ZN11FontGraphic12capCentreRowEv.part.0+0x5e>
 2895228:	2300      	movs	r3, #0
 289522a:	3a01      	subs	r2, #1
 289522c:	e002      	b.n	2895234 <_ZN11FontGraphic12capCentreRowEv.part.0+0x3c>
 289522e:	1c4b      	adds	r3, r1, #1
 2895230:	429a      	cmp	r2, r3
 2895232:	db0b      	blt.n	289524c <_ZN11FontGraphic12capCentreRowEv.part.0+0x54>
 2895234:	1ad1      	subs	r1, r2, r3
 2895236:	1049      	asrs	r1, r1, #1
 2895238:	18c9      	adds	r1, r1, r3
 289523a:	004c      	lsls	r4, r1, #1
 289523c:	5b64      	ldrh	r4, [r4, r5]
 289523e:	2c48      	cmp	r4, #72	@ 0x48
 2895240:	d010      	beq.n	2895264 <_ZN11FontGraphic12capCentreRowEv.part.0+0x6c>
 2895242:	2c47      	cmp	r4, #71	@ 0x47
 2895244:	d9f3      	bls.n	289522e <_ZN11FontGraphic12capCentreRowEv.part.0+0x36>
 2895246:	1e4a      	subs	r2, r1, #1
 2895248:	429a      	cmp	r2, r3
 289524a:	daf3      	bge.n	2895234 <_ZN11FontGraphic12capCentreRowEv.part.0+0x3c>
 289524c:	8a31      	ldrh	r1, [r6, #16]
 289524e:	004b      	lsls	r3, r1, #1
 2895250:	5b5b      	ldrh	r3, [r3, r5]
 2895252:	2b48      	cmp	r3, #72	@ 0x48
 2895254:	d00c      	beq.n	2895270 <_ZN11FontGraphic12capCentreRowEv.part.0+0x78>
 2895256:	b013      	add	sp, #76	@ 0x4c
 2895258:	bcf0      	pop	{r4, r5, r6, r7}
 289525a:	46bb      	mov	fp, r7
 289525c:	46b2      	mov	sl, r6
 289525e:	46a9      	mov	r9, r5
 2895260:	46a0      	mov	r8, r4
 2895262:	bdf0      	pop	{r4, r5, r6, r7, pc}
 2895264:	0409      	lsls	r1, r1, #16
 2895266:	0c09      	lsrs	r1, r1, #16
 2895268:	004b      	lsls	r3, r1, #1
 289526a:	5b5b      	ldrh	r3, [r3, r5]
 289526c:	2b48      	cmp	r3, #72	@ 0x48
 289526e:	d1f2      	bne.n	2895256 <_ZN11FontGraphic12capCentreRowEv.part.0+0x5e>
 2895270:	0030      	movs	r0, r6
 2895272:	aa02      	add	r2, sp, #8
 2895274:	f7ff ff90 	bl	2895198 <_ZN11FontGraphic7tileForEtPh>
 2895278:	4684      	mov	ip, r0
 289527a:	2800      	cmp	r0, #0
 289527c:	d03c      	beq.n	28952f8 <_ZN11FontGraphic12capCentreRowEv.part.0+0x100>
 289527e:	79f3      	ldrb	r3, [r6, #7]
 2895280:	469b      	mov	fp, r3
 2895282:	2b00      	cmp	r3, #0
 2895284:	d038      	beq.n	28952f8 <_ZN11FontGraphic12capCentreRowEv.part.0+0x100>
 2895286:	2302      	movs	r3, #2
 2895288:	2202      	movs	r2, #2
 289528a:	4699      	mov	r9, r3
 289528c:	2503      	movs	r5, #3
 289528e:	79b7      	ldrb	r7, [r6, #6]
 2895290:	9200      	str	r2, [sp, #0]
 2895292:	9601      	str	r6, [sp, #4]
 2895294:	2f00      	cmp	r7, #0
 2895296:	d029      	beq.n	28952ec <_ZN11FontGraphic12capCentreRowEv.part.0+0xf4>
 2895298:	2301      	movs	r3, #1
 289529a:	425b      	negs	r3, r3
 289529c:	0039      	movs	r1, r7
 289529e:	469a      	mov	sl, r3
 28952a0:	2000      	movs	r0, #0
 28952a2:	2700      	movs	r7, #0
 28952a4:	4698      	mov	r8, r3
 28952a6:	2400      	movs	r4, #0
 28952a8:	43c3      	mvns	r3, r0
 28952aa:	4666      	mov	r6, ip
 28952ac:	1822      	adds	r2, r4, r0
 28952ae:	1092      	asrs	r2, r2, #2
 28952b0:	5cb6      	ldrb	r6, [r6, r2]
 28952b2:	1b1a      	subs	r2, r3, r4
 28952b4:	402a      	ands	r2, r5
 28952b6:	0052      	lsls	r2, r2, #1
 28952b8:	4116      	asrs	r6, r2
 28952ba:	402e      	ands	r6, r5
 28952bc:	454e      	cmp	r6, r9
 28952be:	db0a      	blt.n	28952d6 <_ZN11FontGraphic12capCentreRowEv.part.0+0xde>
 28952c0:	4643      	mov	r3, r8
 28952c2:	1c5a      	adds	r2, r3, #1
 28952c4:	d100      	bne.n	28952c8 <_ZN11FontGraphic12capCentreRowEv.part.0+0xd0>
 28952c6:	003b      	movs	r3, r7
 28952c8:	1c7a      	adds	r2, r7, #1
 28952ca:	4593      	cmp	fp, r2
 28952cc:	dd1b      	ble.n	2895306 <_ZN11FontGraphic12capCentreRowEv.part.0+0x10e>
 28952ce:	46ba      	mov	sl, r7
 28952d0:	1840      	adds	r0, r0, r1
 28952d2:	0017      	movs	r7, r2
 28952d4:	e7e6      	b.n	28952a4 <_ZN11FontGraphic12capCentreRowEv.part.0+0xac>
 28952d6:	3401      	adds	r4, #1
 28952d8:	428c      	cmp	r4, r1
 28952da:	dbe6      	blt.n	28952aa <_ZN11FontGraphic12capCentreRowEv.part.0+0xb2>
 28952dc:	1c7a      	adds	r2, r7, #1
 28952de:	4643      	mov	r3, r8
 28952e0:	455a      	cmp	r2, fp
 28952e2:	db1f      	blt.n	2895324 <_ZN11FontGraphic12capCentreRowEv.part.0+0x12c>
 28952e4:	001a      	movs	r2, r3
 28952e6:	000f      	movs	r7, r1
 28952e8:	1c53      	adds	r3, r2, #1
 28952ea:	d117      	bne.n	289531c <_ZN11FontGraphic12capCentreRowEv.part.0+0x124>
 28952ec:	2301      	movs	r3, #1
 28952ee:	4699      	mov	r9, r3
 28952f0:	9b00      	ldr	r3, [sp, #0]
 28952f2:	2b01      	cmp	r3, #1
 28952f4:	d104      	bne.n	2895300 <_ZN11FontGraphic12capCentreRowEv.part.0+0x108>
 28952f6:	9e01      	ldr	r6, [sp, #4]
 28952f8:	23d0      	movs	r3, #208	@ 0xd0
 28952fa:	005b      	lsls	r3, r3, #1
 28952fc:	5cf0      	ldrb	r0, [r6, r3]
 28952fe:	e7aa      	b.n	2895256 <_ZN11FontGraphic12capCentreRowEv.part.0+0x5e>
 2895300:	2301      	movs	r3, #1
 2895302:	9300      	str	r3, [sp, #0]
 2895304:	e7c6      	b.n	2895294 <_ZN11FontGraphic12capCentreRowEv.part.0+0x9c>
 2895306:	003c      	movs	r4, r7
 2895308:	9e01      	ldr	r6, [sp, #4]
 289530a:	18e4      	adds	r4, r4, r3
 289530c:	23d0      	movs	r3, #208	@ 0xd0
 289530e:	0fe0      	lsrs	r0, r4, #31
 2895310:	1900      	adds	r0, r0, r4
 2895312:	05c0      	lsls	r0, r0, #23
 2895314:	0e00      	lsrs	r0, r0, #24
 2895316:	005b      	lsls	r3, r3, #1
 2895318:	54f0      	strb	r0, [r6, r3]
 289531a:	e79c      	b.n	2895256 <_ZN11FontGraphic12capCentreRowEv.part.0+0x5e>
 289531c:	0013      	movs	r3, r2
 289531e:	4654      	mov	r4, sl
 2895320:	9e01      	ldr	r6, [sp, #4]
 2895322:	e7f2      	b.n	289530a <_ZN11FontGraphic12capCentreRowEv.part.0+0x112>
 2895324:	0017      	movs	r7, r2
 2895326:	1840      	adds	r0, r0, r1
 2895328:	e7bc      	b.n	28952a4 <_ZN11FontGraphic12capCentreRowEv.part.0+0xac>
 289532a:	46c0      	nop			@ (mov r8, r8)
