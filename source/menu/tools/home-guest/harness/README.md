# Home guest harness (ABI 2.0)

A bare-metal test double of the Home supervisor (ARM9) and the ARM7 key
service. It loads a guest image (`.hgi`) the way the Home loader does, enters it
following `homeGuestAbi.h` 2.0 sections 3-7, serves `present()` and the IRQ
tail the way the real supervisor does (stage1 g1e `hsvPresent`, `hsvIrqTail`,
hand-back), and checks the guest came back clean. It is not a second
supervisor: no SD, no nds-bootstrap, no real game.

    make -C tools/home-guest/harness GUEST=<path.hgi> OUT=<build dir> [NO_SERVICE=1]
    python3 tools/home-guest/harness/run_harness.py --hgi PATH --out DIR \
        [--no-service] [--expect-abort --elf GUEST.elf] [--frames 600] [--press-a 300] [--label NAME]

`run_harness.py` builds into `DIR/build`, runs `ds/emurig` (headless melonDS,
DSi mode) into `DIR/run`, echoes every `HGH` print, adds screen checks made
from the captured frames, writes `DIR/summary.json` and copies the PNGs of the
last dimmed game frame (top and bottom), the guest's first frame, the lit A
box, the first resumed game frame and the result band. Exit 0 only when the
run matches the mode: normal = `HGH RESULT PASS` and every screen check PASS;
`--no-service` = no RESULT line, the guest still presenting at the end;
`--expect-abort` = `HGH RESULT ABORT-CAUGHT` with the pc in the guest's `main`.

## What one run does

1. ARM7 (`arm7/`): sets SCFG_ROM bit 1 (NTR ARM9 BIOS), then publishes
   `HomeGuestKeys` at 0x02AD0000 once per scanline while the ARM9's command
   word (0x02AD0040) is 1 (never with `NO_SERVICE=1`).
2. ARM9 (`arm9/harness.c`): copies the launcher leftovers, checks 16 MiB RAM
   and the BIOS switch, loads and checks the image; runs a small game (patterned
   RAM at 0x02100000, DTCM, ITCM; VBlank IRQ moves a square on bank A; Timer1
   ~200 Hz; bank D holds leftovers and is never displayed); leaves one Timer1
   IRQ pending; calls the guest with a bad-magic boot block (must return
   0x80000001 without touching lent memory or presenting).
3. The request: at a VBlank both engines go to MASTER_BRIGHT 0x8006; at the
   next VBlank (VCOUNT 192) the guest is entered with fbBank = D, `present` =
   `sv_present`, `fbAddress` = 0 and `[DTCM+3FFC]` = `sv_irq_tail`. A TM0->TM1
   F/1 cascade started right before the BLX dates every present() copy in
   VBlanks from the entry VBlank (2130 ticks per line, 263 lines).
4. After the return: record, restore, hand the display back (rows behind the
   beam, then VRAMCNT/DISPCNT A/DISPCAPCNT/brightness at the next VBlank),
   IME=1, then one `HGH CHECK` line per check and one `HGH RESULT` line; the
   game shows again with a green (PASS) or red band.

`arm9/sv.S` (entry trampoline, abort catcher, IRQ tail) and `arm9/svpresent.c`
run from the supervisor reserve (0x02460000): the session MPU makes the rest of
the harness no-access.

## Notes

- `ABI_DIR` defaults to the guest tree's copy (`universal/home_guest/include`).
- Unit code 0x02 (DSi mode, 16 MiB in melonDS) comes from the ARM9 ELF's TWL
  segment (`arm9.ld`); the ARM9 binary starts with 0x800 bytes of padding
  because melonDS's direct boot overwrites the secure area.
