/*
 * sv_turn9.h - the moment a game may be paused at, as its picture says. One text for the two programs that hold a game:
 * the supervisor of a DS-mode game (sv_main.c) and the resident part of a program that owns all of the memory
 * (homekeeper/source9/k9_main.c). The includer has HsvState with turnA, turnLast, turnLooks, turnTaken and turnStood, hsvLink(), and byLines(): does the
 * game change its top picture line by line itself (sv_lines.h)?
 */
/* ---- a game that draws its two screens in turn ---------------------------------
 * Some games draw 3D on both screens: the main engine changes screens at each picture and captures what it shows into
 * block C or D, the second engine shows the other of the two, the picture before. At the vertical blank the hardware
 * puts the NEXT 3D picture in, then the game's handler (or its main loop) exchanges the screens. A pause between the
 * two would show, for as long as it lasts, one screen's picture on both.
 * So such a game is paused at a blank before its handler runs, when the exchange was seen to go on (both the screen
 * and the block differ from the look before, so the block holds the very picture the main engine has just shown), and
 * the main engine shows that block until the game goes on (session). Waiting costs the game nothing: it plays on.
 * TURN_NONE: a game that captures no whole screen: such a pause can not happen to it, wholeMoment decides. TURN_TAKE:
 * now; S->turnA says how (0: a game that may draw in turn, but not in a way known here, is paused as ever: for it the
 * blank before its handler is the wrong moment).
 * A second kind shows a block itself and captures its next 3D picture into that same one (Diamond Trust of London). It orders
 * the other screen's picture as soon as it has exchanged them: paused after that, the hardware puts that picture in while
 * the game is held, and the capture made up for on the way back puts it into the wrong screen's block. At the blank before
 * its handler the capture is done and that block stands on the screen already: nothing to wait for but that blank. */
enum { TURN_NONE, TURN_WAIT, TURN_TAKE };
#ifndef HW_ONCE
#define HW_ONCE HW_SMALL                  /* (the supervisor's room is short: there in 16-bit code; asked only while a press waits) */
#endif
#define HW_TURN_LOOKS  4u               /* so many looks, one a blank, with no exchange between them: a game like any other */
#define HW_TURN_FRAMES 16u              /* and so long, should no look come at all (a card read in flight at every blank) */
HW_ONCE static unsigned turnMoment(HsvState *S)
{
    const uint32_t a = REG32(R_DISPCNT_A), cap = REG32(R_DISPCAPCNT), pw = REG16(R_POWCNT1), z = (cap >> 16) & 3u;
    if ((cap & 0x00300000u) != 0x00300000u) return TURN_NONE;
    const bool shows = (a & 0x000F0080u) == (0x00020000u | z << 18);
    if (z < 2u || (cap & 0x603C0000u) != 0x00300000u || (pw & 0x0203u) != 0x0203u || (!shows && (a & 0x00030080u) != 0x00010000u)) return TURN_TAKE;
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7x);
    const uint32_t wait = L->a7x.waitFrames;                   /* pictures since the press */
    const uint32_t mine = REG8(0x04000240u + z) & 0x87u, other = REG8(0x04000240u + (z ^ 1u)) & 0x87u;
    if (mine != 0x80u || other != 0x84u) {
        if ((mine | 4u) != 0x84u || (other | 4u) != 0x84u || (REG16(R_VCOUNT) >= 192u && (REG32(R_IF) & 1u)) || !(REG32(R_IE) & 1u)) return TURN_TAKE;
        /* it may be in the middle of the exchange (441: both blocks the processor's for some lines): not now, they stand again before the
         * next blank. A game that leaves them so (296 loads its textures there) is taken after two pictures without that */
        return (wait < S->turnStood ? wait : wait - S->turnStood) >= 2u ? TURN_TAKE : TURN_WAIT;
    }
    S->turnStood = wait;
    /* only the 3D layer is captured, and more is shown (another layer, or the 3D layer brighter or darker) */
    if (!shows && (cap & 0x01000000u) && ((a & 0x1F08u) != 0x0108u || (REG16(0x04000050u) & 0x81u) == 0x81u)) return TURN_TAKE;
    if (!(REG32(R_IE) & 1u) || !(REG16(R_DISPSTAT) & 8u)) return TURN_TAKE;   /* it takes no interrupt at the blank: there is no such moment */
    if (REG16(R_VCOUNT) < 192u || !(REG32(R_IF) & 1u) || (shows && (cap & 0x80000000u))) {   /* its handler has run already: the next blank, */
        return wait >= HW_TURN_FRAMES ? TURN_TAKE : TURN_WAIT;
    }
    if (shows) return TURN_TAKE;
    hsvDcInvalidateLine(&L->a7);
    const uint32_t press = L->a7.seq - L->a7.retries;          /* the same through every deferral */
    const uint32_t now = (press << 2) | ((pw >> 14) & 2u) | (z & 1u), d = S->turnLast ^ now;
    const uint32_t taken = (S->turnTaken >> ((pw & 0x8000u) ? 0u : 4u)) & 15u, looks = d > 3u ? 0u : S->turnLooks + 1u;
    S->turnLast = now;
    S->turnLooks = looks;
    if (d == 1u || d == 2u) return TURN_TAKE;                  /* one without the other: something else */
    if (d == 3u && !(cap & 0x80000000u) && (taken != z || looks >= 3u)) {   /* (the photo pieces' own block: the other screen's turn) */
        S->turnA = a;
        return TURN_TAKE;
    }
    return looks >= HW_TURN_LOOKS ? TURN_TAKE : TURN_WAIT;
}

/* ---- the moment of any other pause ----------------------------------------------
 * What the screens show must not be half made. It is whole at a vertical blank before the game's handler has run (it is
 * the picture just shown), and when the interrupted program was halted (it has done its work and waits). Between the
 * two the game may be writing palettes, tiles or display words for the next picture, in its handler or in the program
 * the handler woke, and nothing says when that ends. A request that finds it there waits: for the next blank, less than
 * a frame away. A game that takes no interrupt at the blank has no such moment, and so has one that never comes to it in
 * the time allowed (card reads at every blank): any interrupt, as ever.
 * back: the interrupted program's return address as the BIOS keeps it (the next instruction + 4). */
#define HW_WHOLE_FRAMES 8u              /* ce9 takes any line from then on, too (HG_ANY_LINE_FRAMES) */
#define HW_ARM9_WAIT    0xEE070F90u     /* mcr p15, 0, rX, c7, c0, 4 */
HW_SMALL static bool wholeMoment(uint32_t back)
{
    if ((REG32(R_IF) & 1u) || !(REG32(R_IE) & 1u) || !(REG16(R_DISPSTAT) & 8u)) return true;
    /* (halted in the BIOS's own wait: not looked at, the game's memory map need not let us; it waits for the blank) */
    /* (line by line: only the blank will do, there the picture just shown is whole) */
    if (!byLines() && !(back & 3u) && back >= 0x01000008u && back < 0x03000000u && (REG32(back - 8u) & 0xFFFF0FFFu) == HW_ARM9_WAIT) return true;
    HsvLink *L = hsvLink();
    hsvDcInvalidateLine(&L->a7x);
    return L->a7x.waitFrames >= HW_WHOLE_FRAMES;
}
static bool pauseMoment(HsvState *S, uint32_t back)
{
    const unsigned turn = turnMoment(S);
    const bool now = turn == TURN_NONE ? wholeMoment(back) : turn == TURN_TAKE;
    return byLines() ? hsvLinesReady(now) : now;
}
