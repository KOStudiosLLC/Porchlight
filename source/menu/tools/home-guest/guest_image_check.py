#!/usr/bin/env python3
"""Guest image check: fail the guest build when the linked image could touch the
paused game's world (STUDY-A-MENU-AS-HOME.md, homeGuestAbi.h ABI 2.0).

    guest_image_check.py <guest.elf> <guest.map> --kind menu|menu-hw|hello [--assets DIR ...] [--report OUT.json]

Checks (each failure is named; exit 1 on any, 2 on bad usage):
 1. placement  every loadable byte lies in the image window 0x02800000-0x029FFFFF
               with load address = run address, except the initialised data,
               whose run copy is in lent_hi (copied from the image at every
               entry); zero-fill and stacks lie in lent_hi. Nothing else.
 2. members    none of the libcalico_ds9.a members Calico guest mode replaces is
               pulled from the archive (they would re-install vectors, program
               the MPU, talk PXI to an ARM7 that is not ours, read 0x02FFFF60...).
               For --kind hello, libnds contributes only the members listed below.
 3. fixed      no fixed address (the game's memory; its palettes, VRAM and OAM,
               which the guest reaches only through present(): the menu's are
               RAM in a guest, homeGuestVideo.h; ARM9 DMA channel 0, never lent;
               and the 3D engine's registers: the menu's gl2d is the software
               one, hgGl2d.c): every word in a
               code literal pool that has NO
               relocation (an integer constant the code uses), and every
               relocated absolute word anywhere (a link-time pointer), is checked
               against the forbidden windows. A constant that only looks like an
               address passes only through ALLOW (value, object, reason). Data
               words without a relocation are not addresses the linker made and
               are mostly pixels, text and tables; they are not checked here
               (the source check sees constants written in the sources).
 4. tracked    no fixed address built in registers: the code is disassembled
               (arm-none-eabi-objdump) and constants are followed through
               MOV/MVN/LSL/ADD/SUB/ORR... within each function; a load, store or
               LDM/STM whose base resolves into a forbidden window, or a call whose
               actual argument carries such an address, fails (a Thumb compiler builds
               0x02100000 as `movs r3, #132; lsls r3, r3, #18`, which check 3
               cannot see). Straight-line tracking, reset at every unconditional
               branch and function start. Calls conservatively check r0-r3,
               except where complete same-ELF compiler/ABI metadata certifies
               actual argument registers; excluded scratch values are audited.
               This trusts ABI-conforming defined C/C++ execution, not arbitrary
               corrupted returns, forged metadata or ABI-violating assembly.
 5. stacks     guest_stacks.py: the main stack opens lent_hi above the read-only
               arena and keeps the menu's measured floor; the interrupt handlers'
               worst case (tools/host-tests/irq_stack_guard.py's analyzer, rooted
               at the guest's IRQ entry, plus the BIOS frame) fits the IRQ stack;
               SVC keeps its floor; five negative controls must fail.

--kind menu-hw is the hardware guest (homeGuestAbi.h 2.5, section 6c: the guest
draws with the console's own two 2D engines). Checks 1 to 5 are the same, with
two differences. The image window ends at HGA_HW_ASIDE_BASE. And in checks 3
and 4 video memory, the palettes and the sprite tables are the guest's to use
(the supervisor has put the game's aside), while the hardware words section 6c
says a hardware guest must never write are forbidden as fixed addresses, base
plus offset followed: the main engine's write-only words outside HGA_HW_MAIN_WO
(scroll of layers 0 and 3, rotation/scale, window edges, mosaic), the capture
word, every 3D port, every block-transfer word, timers 0 and 1, key control,
the link and card words, memory and work-memory control, the DSi configuration
block. What an image check cannot see (an address worked out at run time, a
forbidden BIT in an allowed word: the 3D bit of display control, the power
bits of the screen power word) is the write watch's part: the emulator run
with EMURIG_R1_WATCH (product/lanes/M3/rig-patches).

Needs an ELF linked with --emit-relocs (ds_arm9_guest.specs), its link map, and
arm-none-eabi-objdump (PATH or $DEVKITARM/bin). Optional same-SDK readelf metadata
refines calls only when the supported evidence is complete; Unknown keeps all
r0-r3 checks. The sources are checked too, by
tools/host-tests/home_guest_fixed_test.py.
"""
import bisect
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

IMAGE_LO, IMAGE_HI = 0x02800000, 0x02A00000       # HGA_GUEST_BASE .. + HGA_GUEST_MAX_BYTES
LENT_HI_LO, LENT_HI_HI = 0x02B00000, 0x02FFC000    # HGA_LENT_HI_BASE .. HGA_LENT_HI_END

# Values an image may never carry as a fixed address. 'unlinked' windows are the
# guest's own memory: a relocated word may point there (the linker put it
# there); a bare constant may not.
FORBIDDEN = [
    (0x01FF8000, 0x02000000, 'ITCM (Calico mapping)'),
    (0x02000000, 0x02400000, "the paused game's RAM"),
    (0x02400000, 0x02480000, "the supervisor's reserve"),
    (0x02480000, 0x027C0000, 'lent_lo (reached only through the boot block)'),
    (0x027C0000, 0x02800000, 'the nds-bootstrap block (tables, ce9, the game DTCM)'),
    (0x02800000, 0x02A00000, 'the guest image (hardcoded, not linked)', 'unlinked'),
    (0x02A00000, 0x02B00000, 'the arena: warm set, scratch, supervisor'),
    (0x02B00000, 0x02FF0000, 'lent_hi (hardcoded, not linked)', 'unlinked'),
    (0x02FF0000, 0x02FFC000, 'Calico DTCM mapping'),
    (0x02FFC000, 0x03000000, 'the top 16 KiB (FAT maps, DSi shared area)'),
    (0x03000000, 0x04000000, 'shared and ARM7 WRAM'),
    (0x040000B0, 0x040000BC, "ARM9 DMA channel 0 (reserved: never in boot->dmaFree; the guest copies with the CPU)"),
    (0x04000060, 0x04000064, "the 3D engine's DISP3DCNT (the paused game's; the software gl2d has its own)"),
    (0x04000320, 0x04000700, "the 3D engine's registers (the paused game's; the software gl2d has its own)"),
    (0x05000000, 0x06000000, "palette RAM (the paused game's; the guest's palettes are RAM, homeGuestVideo.h)"),
    (0x06000000, 0x07000000, "VRAM (the paused game's; the guest's is RAM, homeGuestVideo.h; frames go through present())"),
    (0x07000000, 0x08000000, "OAM (the paused game's; the guest's is RAM, homeGuestVideo.h)"),
    (0x08000000, 0x0B000000, 'the GBA slot'),
    (0x0B000000, 0x0C000000, 'DTCM (legacy mapping)'),
    (0x0C000000, 0x0D000000, 'the main RAM uncached mirror'),
]

# The hardware guest (--kind menu-hw), homeGuestAbi.h 2.5 section 6c. The image may
# reach HGA_HW_ASIDE_BASE; video memory, palettes and sprite tables are lent; the
# words a hardware guest must never write are forbidden. Made from FORBIDDEN by
# use_kind(): the entries starting at HW_REPLACED go, HW_FORBIDDEN comes in.
HW_IMAGE_HI = 0x02A13000                           # HGA_HW_ASIDE_BASE
HW_REPLACED = (0x02800000, 0x02A00000, 0x05000000, 0x06000000, 0x07000000)
HW_FORBIDDEN = [
    (0x02800000, 0x02A13000, 'the guest image (hardcoded, not linked)', 'unlinked'),
    (0x02A13000, 0x02B00000, "what is put aside of the game's picture, the arena and the supervisor"),
    (0x04000010, 0x04000014, "the main engine's layer 0 scroll (write-only and not in HGA_HW_MAIN_WO: it cannot be put back)"),
    (0x0400001C, 0x04000020, "the main engine's layer 3 scroll (write-only and not in HGA_HW_MAIN_WO: it cannot be put back)"),
    (0x04000020, 0x04000040, "the main engine's rotation/scale words (write-only: they cannot be put back)"),
    (0x04000040, 0x04000048, "the main engine's window edges (write-only: they cannot be put back)"),
    (0x0400004C, 0x04000050, "the main engine's mosaic word (write-only: it cannot be put back)"),
    (0x04000054, 0x04000056, "the main engine's fade level (write-only: it cannot be put back)"),
    (0x04000064, 0x04000068, "the capture word (shared with the game's 3D picture; Home's one capture at entry is the only use)"),
    (0x040000BC, 0x040000F0, 'ARM9 block-transfer channels 1 to 3 and their fill words (a hardware guest copies with the CPU)'),
    (0x04000100, 0x04000108, "ARM9 timers 0 and 1 (the game's; the guest has timers 2 and 3)"),
    (0x04000132, 0x04000134, 'the key control word'),
    (0x04000180, 0x04000190, 'the link between the two processors'),
    (0x040001A0, 0x040001C0, 'the card words'),
    (0x04000204, 0x04000206, 'the memory control word'),
    (0x04000247, 0x04000248, 'the work-memory control word (between the block-mapping words, not one of them)'),
    (0x04001010, 0x04001048, "the second engine's hidden words: scroll, rotation/scale and window edges (write-only: they cannot be put back)"),
    (0x0400104C, 0x04001050, "the second engine's mosaic word (write-only: it cannot be put back)"),
    (0x04001054, 0x04001056, "the second engine's fade level (write-only: it cannot be put back)"),
    (0x04004000, 0x04005000, 'the DSi configuration block and the new block-transfer channels'),
    (0x04100000, 0x04100014, 'the data words of the link and the card'),
]
_BASE_FORBIDDEN, _BASE_IMAGE_HI = None, None


def use_kind(kind):
    """Set the windows for the kind of guest: 'menu-hw' takes the hardware lists, anything else the painted guest's."""
    global FORBIDDEN, IMAGE_HI, _BASE_FORBIDDEN, _BASE_IMAGE_HI
    if _BASE_FORBIDDEN is None:
        _BASE_FORBIDDEN, _BASE_IMAGE_HI = list(FORBIDDEN), IMAGE_HI
    if kind == 'menu-hw':
        FORBIDDEN = sorted([e for e in _BASE_FORBIDDEN if e[0] not in HW_REPLACED] + HW_FORBIDDEN, key=lambda e: e[0])
        IMAGE_HI = HW_IMAGE_HI
    else:
        FORBIDDEN, IMAGE_HI = list(_BASE_FORBIDDEN), _BASE_IMAGE_HI
    spans = sorted((e[0], e[1]) for e in FORBIDDEN)
    assert all(a[1] <= b[0] for a, b in zip(spans, spans[1:])), 'guest_image_check: two forbidden windows overlap'


# Constants that look like addresses but are not, or the runtime's own copies of
# the ABI memory map: (object regex, low, high-exclusive, reason). Match is on
# the input object the word came from, so the same value elsewhere still fails.
# Scope 'read' (the hardware kind's words): the literal may stand and a load
# through it passes; a store or a call argument carrying it still fails.
ALLOW = [
    (r'^menuHome\.o$', 0x02001000, 0x02001001, 'literal',
     "Only the comparison against HGA_CLOSED_BASE. Loads, stores and call arguments through this literal still fail."),
    (r'^(navFolderPopGate|navFolderPopWhole|coldPages)\.o$', 0x0200C000, 0x02030000, 'any',
     "The menu's whole folder, a page in the memory a Close leaves Home (homeClosed.h, Page). Its own code and variables; the "
     "page loader, which touches it only after the Close; and the gate, which calls it only once it is read. Nobody else."),
    (r'^coldPages\.o$', 0x02780000, 0x02780024, 'read',
     'pieceOpen looks at the head and table of the copy of Home\'s pieces (homeGuestAbi.h HGA_PIECES_BASE): read only, checked by magic, build and sums'),
    (r'^coldPages\.o$', 0x02800010, 0x02800014, 'read',
     'pieceOpen compares with imageCrc32 in the running image\'s own header (HGA_GUEST_BASE): read only'),
    (r'.', 0x04004000, 0x04004100, 'read',
     'a DSi configuration word that is only read (what the console offers: dsiFeatures(), isDSiMode(), the clock and '
     'card words); a read changes nothing, and every store into the block fails'),
    # The one file of Home for the second processor (homeGuestAbi.h header.pen7): it leaves the pen's word where the ARM7's service
    # writes the keys. The ARM9 only reads that line. This word and this file only.
    (r'^hgPen7\.o$', 0x02AE8118, 0x02AE811C, 'any',
     "the pen's word in the keys' line (HGA_PEN7), written by the ARM7's routine; this one file and word only"),
    # The second one (hgVoice7.h): the launch voice on the sound hardware from the click on, after a Close. These are the ARM7's words.
    (r'^hgVoice7\.o$', 0x04000304, 0x04000306, 'any',
     "the ARM7's sound power: the mixer that was held for the closed game (hgVoice7.c); this one file only"),
    (r'^hgVoice7\.o$', 0x04000400, 0x0400050A, 'any',
     "the ARM7's sixteen channels, the mixer and the captures after a Close (hgVoice7.c); this one file only"),
    (r'^hgVoice7\.o$', 0x04004700, 0x04004702, 'any',
     "the ARM7's word for how much of each mixer is heard (hgVoice7.c); this one file only"),
    (r'^scrollMeasure\.o$', 0x04000064, 0x04000068, 'code',
     "Home's one capture at entry, which measures the game's scroll of main layers 1 and 2 (homeGuestAbi.h "
     'section 6c); this one file only'),
    # A start that Home makes itself after a Close (homeGuest/homeStartGo.h): the supervisor calls it when the game is closed for good and
    # the ARM7 has let go of it. Nothing of the game is left to be spared, and Home never comes back from there. This one file only.
    # The layer a clip goes on, as in the menu (homeGuest/homeClipLayer.h): only once the game is closed for good. Nothing of it is ever put back
    # then, so its hidden words need not be spared. May, Build and Show ask homeMenuStayed() first; Off takes back only what Build set, behind that question.
    # A game that waits meanwhile gets these words from its own return, whatever stands in them (loader, hop9.c notesBack()). This one file only.
    (r'^homeClipLayer\.o$', 0x04001020, 0x04001048, 'any',
     "the second engine's layer 2 and its window edges after a Close, when no game is held (homeClipLayer.h); this one file only"),
    # The game's colour out of the slot at the end of a start, as in the menu (homeGuest/homeCircle.h): only once the game is closed for good
    # (homeCircleReady asks homeMenuStayed(), all else asks for what it made). It takes back what it set before Home ends. This one file only.
    (r'^homeCircle\.o$', 0x04000040, 0x04000056, 'any',
     "the main engine's windows and mixer after a Close, when no game is held (homeCircle.h); this one file only"),
    (r'^homeCircle\.o$', 0x04001040, 0x04001056, 'any',
     "the second engine's windows and mixer after a Close, when no game is held (homeCircle.h); this one file only"),
    (r'^homeCircle\.o$', 0x040000B0, 0x040000E0, 'any',
     'the two block-transfer channels that write them at each line\'s end, after a Close (homeCircle.h: of 1 to 3, those that rest); this one file only'),
    # Quick swap: Home's last two pictures stand until the other game's own take their place (quickSwapStand). Every game that comes, and the first one when
    # none does, gets these words from the loader (hop9.c notesBack(): all of 0x10 to 0x55). This one file only.
    (r'^quickSwapPage\.o$', 0x04001030, 0x04001040, 'any',
     "the second engine's layer 3 for the picture that stands while another game comes (quickSwapStand); this one file only"),
    (r'^homeStartGo\.o$', 0x02000000, 0x02004000, 'any',
     "the hand-over after a Close: the settings, the scene's block and this start's file go where the first program looks for them (homeStartGo.h); this one file only"),
    (r'^homeStartGo\.o$', 0x02FFD400, 0x02FFD401, 'any',
     "the hand-over after a Close: the console's settings are read where the loader kept them (homeStartGo.h); this one file only"),
    (r'^homeStartGo\.o$', 0x02F98000, 0x02F98001, 'any',
     "the hand-over after a Close: the launch voice rings from the memory the boot helper leaves alone, its start (launchVoice.h); this one file only"),
    (r'^homeStartGo\.o$', 0x02FF4000, 0x02FF4001, 'any',
     "the hand-over after a Close: the launch voice rings from the memory the boot helper leaves alone, its end (launchVoice.h); this one file only"),
    (r'^homeStartGo\.o$', 0x02FFFDFC, 0x03000000, 'any',
     'the hand-over after a Close: the words both processors start by, as in runNds() (homeStartGo.h); this one file only'),
    (r'^homeStartGo\.o$', 0x040000B8, 0x040000E0, 'any',
     'the hand-over after a Close: the block-transfer channels are switched off (homeStartGo.h); this one file only'),
    (r'^homeStartGo\.o$', 0x04000100, 0x04000110, 'any',
     'the hand-over after a Close: the timers are switched off (homeStartGo.h); this one file only'),
    (r'^homeStartGo\.o$', 0x04000204, 0x04000205, 'any',
     'the hand-over after a Close: the slots go to the ARM7, as in runNds() (homeStartGo.h); this one file only'),
    (r'^(draw2d|quickSwapPage|homeWayBack)\.o$', 0x04000204, 0x04000205, 'any',
     'who comes first at the main memory, for one row or one block that is copied: the interrupts are off meanwhile and the word is put back as it was before they are on '
     'again, so neither the game nor its loader ever finds it changed (graphics/memoryFirst.h, MemoryFirst); these two files only'),
    (r'^homeStartGo\.o$', 0x04004004, 0x0400400C, 'any',
     "the hand-over after a Close: this processor's DSi words as the console's start leaves them (homeStartGo.h); this one file only"),
    (r'^swiSoftReset\.o$', 0x02FFFE24, 0x02FFFE25, 'code', 'the last step of that same hand-over (sceneSoftReset); nothing else in Home calls it'),
    (r'^swiSoftReset\.o$', 0x0B00000A, 0x0B00000B, 'code', 'the value for the DTCM register in sceneSoftReset, as the menu leaves it'),
    (r'^swiSoftReset\.o$', 0x02478000, 0x02478001, 'code', "the place of the scene's sound (VOICE_AT), written by sceneSoftReset only"),
    (r'^gameWait\.o$', 0x02478000, 0x02478001, 'code', "the same place, told to the scene's player as a number; nothing is written there"),
    (r'^my_sd\.o$', 0x04000180, 0x04000181, 'code',
     "the card service's kick of the second processor through the link word (homeGuestAbi.h, the card service); "
     'this one file only, and none of the link\'s queue words'),
    (r'^tick\.o$', 0x04000100, 0x04000101, 'read',
     "the timer block's base in libcalico's tick: its accesses are at +8 to +14, timers 2 and 3 (HGA_GUEST_F_TIMERS23), "
     'each followed in check 4; a store at the base itself (timer 0) fails'),
    (r'^hg(Startup|Heap|Display|Service)\.o$', 0x023FFFFF, 0x02FFC001, 'any',
     'the guest runtime checks the boot block against the ABI memory map (HGA_* constants)'),
    (r'^hgStartup\.o$', 0x040000BA, 0x040000BB, 'code',
     'hgExit waits for a DMA the guest started, reading only the channels boot->dmaFree lends (never channel 0)'),
    (r'^hg(Startup|Service)\.o$', 0x0BFFFFFF, 0x0D000001, 'any',
     'the guest runtime checks whether keysAddress lies in the uncached alias (2.1) or the cached one (2.2)'),
    (r'^hgStartup\.o$', 0x080037C0, 0x080037C1, 'any',
     "the menu's own DSi-header MBK word (HG_MENU_TWL_HEADER_MBK), a value, not an address"),
    (r'^hgHello\.o$', 0x02AFFFFF, 0x02B00001, 'any',
     'guest hello tells lent_lo from lent_hi blocks by HGA_LENT_HI_BASE'),
    (r'^default_font\.bin\.o$', 0, 1 << 32, 'data',
     "libnds' console font: glyph bitmaps"),
    # The menu's own non-address constants that fall into a forbidden window.
    # Each entry is one value in named objects, checked against the source.
    (r'^(gameCase|ThemeTextures|gamePreview|navObjectScene|navFolderPop|navFolderPopWhole|homeEnding|hgVideo|navBurst|quickSwapPage)\.o$', 0x03E07C1F, 0x03E07C20, 'code',
     'RGB555 lane mask for separated-channel blending (gameCaseBackdrop.h, gameCaseRaster.h, homeCard.h), not an address'),
    (r'^quickSwapPage\.o$', 0x02004010, 0x02004011, 'code',
     'half a step for each of the three separated colour lanes at once (quickSwapPaint.h, row), not an address'),
    (r'^quickSwapPage\.o$', 0x0249CA80, 0x0249CA81, 'code',
     '150 * 31 * 8,256 dots: from where on a wallpaper counts as light (quickSwapCard.h, groundMake), not an address'),
    (r'^tileLook\.o$', 0x03E003E0, 0x03E003E1, 'code',
     'the green lanes of two RGB555 dots at once (0x03E0 twice) in boxLine, tileLook.cpp, not an address'),
    # The same source once more, with the maker of a look (graphics/themeLookHome.cpp), which only computes: it writes to the room it is handed.
    (r'^themeLookHome\.o$', 0x03E003E0, 0x03E003E1, 'code',
     'the green lanes of two RGB555 dots at once (0x03E0 twice) in boxLine, tileLook.cpp, not an address'),
    (r'^themeLookHome\.o$', 0x020C49BA, 0x020C49BB, 'code',
     'the low word of the number .022 (3F96872B 020C49BA) in clear(), tileLook.cpp, not an address'),
    (r'^themeLookHome\.o$', 0x03FFFC00, 0x03FFFC01, 'code',
     "the mask behind (blue << 6): a colour's blue goes to bit 10 of an RGB555 dot, tileLook.cpp, not an address"),
    (r'^gameCase\.o$', 0x0320701F, 0x03207020, 'code',
     'the selection halo ink rgb(31,25,28) in separated RGB555 lanes, (c | c << 16) & 0x03E07C1F folded by the '
     'compiler (GameCaseInteriorRaster::halo), not an address'),
    (r'^ThemeTextures\.o$', 0x02004010, 0x02004011, 'code',
     'lane rounding unit 0x00200401 x 16 in GameCaseBackdrop::pixel, not an address'),
    (r'^gameCase\.o$', 0x02004010, 0x02004011, 'code',
     'the same rounding unit, 16 in each lane (16 | 16 << 10 | 16 << 21), added before the shift by 5 in '
     'StageEdges::turnInto (stageEdges.h), not an address'),
    (r'^(navFolderPop|navFolderPopWhole)\.o$', 0x02004010, 0x02004011, 'code',
     'the same rounding unit in FolderPop::toneCard (folderPopPaint.h), added before the shift by 5, not an address'),
    (r'^gameCase\.o$', 0x02008010, 0x02008011, 'code',
     'the same rounding unit in the other set of lanes (16 | 16 << 11 | 16 << 21), added before the shift by 5 in '
     'CaseBody::darker (caseOpen.h), not an address'),
    (r'^(gameCase|navFolderPopWhole)\.o$', 0x03E0F81F, 0x03E0F820, 'code',
     "that set's mask (bits 0-4, 11-15, 21-25), in CaseBody::darker (caseOpen.h), not an address"),
    (r'^navObjectScene\.o$', 0x0BA1745D, 0x0BA1745E, 'code',
     '3 parts of white in each lane (93 | 93 << 10 | 93 << 21), folded by the compiler from light(plate.frame, 28, 3), '
     "the lit side of an app's plaque (navObjectMotion.h, stage), not an address"),
    (r'^(iconTitle|perGameSettings)\.o$', 0x080037C0, 0x080037C1, 'code',
     "a DSi header's ARM7 MBK6 value the menu compares against, not an address"),
    (r'^(fileBrowse|main|navCatalogue|navLibrary|navUndo|themePackIo)\.o$', 0x0AAAAAAB, 0x0AAAAAAC, 'code',
     'the compiler reciprocal for dividing by 24 (themePackIo: std::vector<ThemePack::Entry>, 48-byte elements), '
     'not an address'),
    (r'^(ThemeTextures|navFolderPreview)\.o$', 0x038E38E3, 0x038E38E4, 'code',
     "std::vector's max_size bound for its element size (compiler), not an address"),
    (r'^iconTitle\.o$', 0x01FFFFFF, 0x02000000, 'code',
     "the bound a game header's ARM9 load address is compared with (navApplyRomFacts), not an access"),
    (r'^iconTitle\.o$', 0x037EFFFF, 0x037F0000, 'code',
     "the bound a game header's ARM7 load address is compared with (navApplyRomFacts), not an access"),
    (r'^iconTitle\.o$', 0x02000800, 0x02000801, 'code',
     'a file offset for BIG-code titles (getGameInfo), not an address'),
    (r'^graphics\.o$', 0x025294A5, 0x025294A6, 'code',
     'the compiler reciprocal for dividing by 110 (frameRateHandler), not an address'),
    (r'^module_params\.o$', 0x02FFFFFF, 0x03000000, 'code',
     'the bound a module-parameter pointer is compared with, not an access'),
    (r'^ndsheaderbanner\.o$', 0x037F7FFF, 0x037F8000, 'code',
     "the bound a game's ARM7 load address is compared with (getSDKVersion), not an access"),
    (r'^ff\.o$', 0x03FF0000, 0x03FF0001, 'code',
     "FatFs' character conversion mask (libfat tchar2uni), not an address"),
    (r'^navFileOpsMenu\.o$', 0x08007843, 0x08007844, 'code',
     "a character-class bit mask the compiler made for NavFileOps::sharedTitleWords' punctuation tests, not an address"),
    (r'^navFileOpsMenu\.o$', 0x03FF6001, 0x03FF6002, 'code',
     "a character-class bit mask the compiler made for NavFileOps::sharedTitleWords' punctuation tests, not an address"),
]

# std:: containers compare sizes with max_size() = PTRDIFF_MAX / sizeof(T); the
# compiler puts that bound in a literal pool or passes it to a length check.
# Such a word is exactly 0x7FFFFFFF // n for an element size n (no real address
# of the DS map is one of these values), so it passes in code, with its reason.
MAX_SIZE_BOUNDS = {0x7FFFFFFF // n: n for n in range(2, 65537)}


def max_size_reason(v):
    n = MAX_SIZE_BOUNDS.get(v)
    if n is None:
        return None
    return ('PTRDIFF_MAX / %d: a std:: container max_size bound for a %d-byte element (compiler), '
            'not an address' % (n, n))

# Generic C/C++ runtime archives: they cannot know the DS memory map, so their
# address-like words are tables and magic numbers (printf state tables, ctype,
# clz tables). DS-aware code (the menu, libnds, Calico, libfat, maxmod) gets no
# such blanket pass.
GENERIC_ARCHIVES = {'libg.a', 'libc.a', 'libm.a', 'libgcc.a', 'libstdc++.a', 'libsupc++.a', 'libsysbase.a'}

# libcalico_ds9.a members Calico guest mode replaces or forbids.
CALICO_FORBIDDEN = {
    'startup.crt0.o': 'normal start-up: MPU, DMA/timer clear, IE/IF reset, PXI, display reset',
    'bootstub_arm9.o': 'bootstub and ITCM exception vectors',
    'mpu_setup.crt0.o': 'programs the MPU',
    'sys_startup.o': 'clears display registers and unmaps VRAM',
    'excpt_handler.32.o': 'exception handlers (the guest installs none)',
    'irq_handler.32.o': 'the ITCM-vector IRQ handler (guest mode enters through the BIOS)',
    'utils.crt0.o': 'crt0 helpers',
    'pxi.o': 'PXI to the menu ARM7 (not running during Home)',
    'pm.o': 'power management over PXI; exit() does a PXI reset',
    'pm_arm9.o': 'power management over PXI',
    'keypad.o': 'reads the ARM7 transfer region at 0x02FFFF60',
    'touch.o': 'reads the ARM7 transfer region at 0x02FFFF60',
    'blk.o': 'block devices over PXI; pulls in the DLDI area',
    'dldi_stub.o': 'the DLDI area',
    'sound.o': 'sound over PXI',
    'mic.o': 'microphone over PXI',
    'newlib_syscalls.o': 'reads the time from 0x02FFFF60 (the vendored copy replaces it)',
    'arm-shims-mpu.32.o': 'MPU region programming',
    'smutex.32.o': 'cross-CPU mutex over IPC sync',
    'wlmgr.o': 'wireless', 'wlan.o': 'wireless', 'netbuf.o': 'wireless',
    'arm7_debug.o': 'ARM7 debug output over shared memory',
    'ntrcard.o': 'the Slot-1 card bus', 'nitrorom.o': 'NitroROM over the card bus',
    'gbacart.o': 'the GBA slot', 'ovl.o': 'overlays over the card bus',
    'tlnc.twl.o': 'DSi launcher parameters', 'bios.twl.o': 'DSi-only BIOS calls (a DS-mode session has the NTR BIOS)',
}

LIBNDS_ALLOWED_HELLO = {'keys.o', 'default_font.bin.o'}

SHT_PROGBITS, SHT_SYMTAB, SHT_NOBITS, SHT_REL = 1, 2, 8, 9
SHF_ALLOC = 0x2
R_ARM_ABS32, R_ARM_REL32, R_ARM_TARGET1, R_ARM_PREL31 = 2, 3, 38, 42
WORD_RELOCS = {R_ARM_ABS32, R_ARM_REL32, R_ARM_TARGET1, R_ARM_PREL31}


class Elf:
    def __init__(self, path, hide=()):
        d = self.data = Path(path).read_bytes()
        if d[:4] != b'\x7fELF' or d[4] != 1 or d[5] != 1:
            raise SystemExit('guest_image_check: %s is not a 32-bit little-endian ELF' % path)
        (self.entry, phoff, shoff) = struct.unpack_from('<III', d, 0x18)
        phentsize, phnum, shentsize, shnum, shstrndx = struct.unpack_from('<HHHHH', d, 0x2A)
        self.sections = []
        for i in range(shnum):
            f = struct.unpack_from('<IIIIIIIIII', d, shoff + i * shentsize)
            self.sections.append(dict(idx=i, name_off=f[0], type=f[1], flags=f[2], addr=f[3], offset=f[4],
                                      size=f[5], link=f[6], info=f[7], entsize=f[9]))
        strtab = self.sections[shstrndx]
        for s in self.sections:
            s['name'] = self._str(strtab, s['name_off'])
        gone = {s['idx'] for s in self.sections if s['name'] in hide}
        self.phdrs = []
        for i in range(phnum):
            f = struct.unpack_from('<IIIIIIII', d, phoff + i * phentsize)
            self.phdrs.append(dict(type=f[0], offset=f[1], vaddr=f[2], paddr=f[3], filesz=f[4], memsz=f[5]))
        self.symbols = []
        for s in self.sections:
            if s['type'] == SHT_SYMTAB:
                st = self.sections[s['link']]
                for off in range(s['offset'], s['offset'] + s['size'], 16):
                    name_off, value, size, info, other, shndx = struct.unpack_from('<IIIBBH', d, off)
                    if shndx not in gone:
                        self.symbols.append((self._str(st, name_off), value, size, info & 0xF, shndx))
        for i in gone:                                     # relocations() and every check leave these out
            self.sections[i].update(type=0, size=0, flags=0)
        self.gone = gone

    def _str(self, sec, off):
        d = self.data
        start = sec['offset'] + off
        end = d.index(b'\0', start)
        return d[start:end].decode('latin-1')

    def relocations(self):
        """(target section, r_offset address, type, symbol index)."""
        for s in self.sections:
            if s['type'] != SHT_REL or s['info'] >= len(self.sections) or s['info'] in self.gone:
                continue
            tgt = self.sections[s['info']]
            for off in range(s['offset'], s['offset'] + s['size'], 8):
                r_offset, r_info = struct.unpack_from('<II', self.data, off)
                yield tgt, r_offset, r_info & 0xFF, r_info >> 8

    def lma_of(self, sec):
        for p in self.phdrs:
            if p['type'] == 1 and p['vaddr'] <= sec['addr'] < p['vaddr'] + max(p['memsz'], 1):
                return p['paddr'] + (sec['addr'] - p['vaddr'])
        return sec['addr']


class LinkMap:
    """Input sections from a GNU ld map: (address, size, object) sorted, and the
    archive members the link pulled in."""
    SEC = re.compile(r'^ (\.\S+|COMMON)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$')

    def __init__(self, path, hide=()):
        text = Path(path).read_text(errors='replace')
        self.members = []
        head, _, rest = text.partition('Archive member included to satisfy reference by file (symbol)')
        body, _, _ = rest.partition('\n\n\n')
        for line in rest.splitlines():
            if line.startswith('Memory Configuration') or line.startswith('Discarded input sections'):
                break
            m = re.match(r'^(\S+\.a)\((.+?)\)\s*$', line.strip())
            if m and not line.startswith(' '):
                self.members.append((Path(m.group(1)).name, m.group(2)))
        self.inputs = []
        self.names = {}
        mm = text.split('Linker script and memory map', 1)
        lines = mm[1].splitlines() if len(mm) == 2 else []
        pending, hidden = None, False
        for line in lines:
            if line[:1] == '.':                            # an output section begins
                hidden = line.split()[0] in hide
            if hidden:
                continue
            if pending is not None and re.match(r'^\s+0x[0-9a-f]+\s+0x[0-9a-f]+\s+\S', line):
                line = ' ' + pending + line
                pending = None
            elif re.match(r'^ \.\S+$', line) or re.match(r'^ COMMON$', line):
                pending = line.strip()
                continue
            else:
                pending = None
            m = self.SEC.match(line)
            if not m:
                continue
            addr, size, obj = int(m.group(2), 16), int(m.group(3), 16), m.group(4).strip()
            if size == 0 or obj.startswith('*fill*'):
                continue
            self.inputs.append((addr, addr + size, obj))
            self.names[(addr, obj)] = m.group(1) or ''
        self.inputs.sort()
        self.starts = [x[0] for x in self.inputs]

    def section_at(self, addr):
        """The input section name (.text.foo, .rodata.bar, ...) holding addr, or ''."""
        i = bisect.bisect_right(self.starts, addr) - 1
        while i >= 0 and i >= bisect.bisect_right(self.starts, addr) - 4:
            a, b, obj = self.inputs[i]
            if a <= addr < b:
                return self.names.get((a, obj), '')
            i -= 1
        return ''

    def object_at(self, addr):
        i = bisect.bisect_right(self.starts, addr) - 1
        while i >= 0 and i >= bisect.bisect_right(self.starts, addr) - 4:
            a, b, obj = self.inputs[i]
            if a <= addr < b:
                return obj
            i -= 1
        return None


def short_obj(obj):
    if not obj:
        return '?'
    m = re.search(r'([^/()]+\.a)\(([^)]+)\)', obj)
    if m:
        return '%s(%s)' % (m.group(1), m.group(2))
    return Path(obj).name


def member_name(obj):
    m = re.search(r'\(([^)]+)\)$', obj or '')
    return m.group(1) if m else Path(obj or '').name


def window(v, linked):
    for lo, hi, name, *flag in FORBIDDEN:
        if lo <= v < hi:
            if flag and linked:
                return None
            return name
    return None


ASSETS = set()   # basenames of objects built from image/binary assets (--assets DIR ...)

# Check 4 exceptions: (object regex, function regex, low, high-exclusive, reason[, kinds]).
# kinds, when given, are the only kinds of access the entry lets through (prefixes of 'load', 'store',
# 'call argument'); without it every kind passes, as before.
# (Entries of ALLOW with scope 'code' or 'any' apply here as well.)
ALLOW_TRACKED = [
    (r'^gameCase\.o$', r'^_ZN14GameCaseRaster8triangle', 0x02000000, 0x02000001,
     'fixed-point one (1 << 25) passed to a division in GameCaseRaster::triangle, not an address'),
    (r'^gameCase\.o$', r'^_ZN10StageBands10startPanel', 0x02000000, 0x02000001,
     'the same fixed-point one, the 64-bit numerator (r2:r3) of GameCaseRaster::divide in StageBands::startPanel '
     '(stageBands.h, sharpness of a picture), not an address', ('call argument',)),
    (r'^fileBrowse\.o$', r'^_Z(10selectMenu|L14selectMenuList)11SwitchState', 0x04004010, 0x04004011,
     'selectMenu (its loop, selectMenuList) reads this DSi configuration word; the address is still in r3 at its next call, to a function '
     'that takes no arguments. A store through it fails as everywhere', ('load', 'call argument')),
    (r'^clipFade\.o$', r'^_Z11clipFadeTopv$', 0x03E07C1F, 0x03E07C20,
     'the lane mask of two RGB555 dots for PreviewMotion::meltWords (clipFade.cpp, layerGo); it is in r3 already when the step of the blend is '
     'divided, not an address. A load or a store through it fails as everywhere', ('call argument',)),
]


def allowed_tracked(v, obj, func, kind=None):
    obj = obj or ''
    lib = re.search(r'([^/()]+\.a)\(', obj)
    if lib and lib.group(1) in GENERIC_ARCHIVES:
        return 'generic C/C++ runtime (%s): arithmetic, not a DS address' % lib.group(1)
    name = member_name(obj)
    for entry in ALLOW_TRACKED:
        orx, frx, lo, hi, reason = entry[:5]
        if len(entry) > 5 and not (kind or '').startswith(entry[5]):
            continue
        if re.search(orx, name) and re.search(frx, func or '') and lo <= v < hi:
            return reason
    for rx, lo, hi, scope, reason in ALLOW:
        if scope in ('any', 'code') and re.search(rx, name) and lo <= v < hi:
            return reason
        if scope == 'read' and (kind or '').startswith('load') and re.search(rx, name) and lo <= v < hi:
            return reason      # a word that is only read: a store or a call argument with it still fails
    return max_size_reason(v)


def allowed(v, obj, where):
    """The reason a word may carry v, or None. where: 'code' or 'data'."""
    obj = obj or ''
    lib = re.search(r'([^/()]+\.a)\(', obj)
    if lib and lib.group(1) in GENERIC_ARCHIVES:
        return 'generic C/C++ runtime (%s): a table or constant, not a DS address' % lib.group(1)
    if obj == 'linker stubs' and IMAGE_LO <= v < IMAGE_HI:
        return 'an interworking veneer holding its target inside the image'
    name = member_name(obj)
    if where == 'data' and Path(name).stem in ASSETS:
        return 'image or binary asset data'
    for rx, lo, hi, scope, reason in ALLOW:
        if scope in ('read', 'literal'):
            scope = 'code'     # the literal of a word that is only read may stand; check 4 fails every store through it
        if re.search(rx, name) and lo <= v < hi and scope in ('any', where):
            return reason
    if where == 'code':
        return max_size_reason(v)
    return None


# ---------------------------------------------------------------------------
# Check 4: constants followed through registers (objdump text in, accesses out)
# ---------------------------------------------------------------------------
CONDS = ('eq', 'ne', 'cs', 'hs', 'cc', 'lo', 'mi', 'pl', 'vs', 'vc', 'hi', 'ls', 'ge', 'lt', 'gt', 'le', 'al')
BASES = sorted(['mov', 'mvn', 'add', 'adc', 'sub', 'sbc', 'rsb', 'rsc', 'and', 'orr', 'eor', 'bic', 'lsl', 'lsr',
                'asr', 'ror', 'neg', 'mul', 'mla', 'ldr', 'ldrb', 'ldrh', 'ldrsb', 'ldrsh', 'ldrd', 'str', 'strb',
                'strh', 'strd', 'ldm', 'ldmia', 'ldmib', 'ldmda', 'ldmdb', 'ldmfd', 'stm', 'stmia', 'stmib',
                'stmda', 'stmdb', 'stmfd', 'push', 'pop', 'b', 'bl', 'blx', 'bx', 'cmp', 'cmn', 'tst', 'teq',
                'mrs', 'msr', 'mcr', 'mrc', 'clz', 'nop', 'svc', 'swi', 'bkpt', 'umull', 'smull', 'umlal',
                'smlal', 'adr', 'cpy', 'swp', 'swpb', 'qadd', 'qsub', 'smulbb', 'smlabb'], key=len, reverse=True)
REGS = {'sb': 9, 'sl': 10, 'fp': 11, 'ip': 12, 'sp': 13, 'lr': 14, 'pc': 15}
LINE = re.compile(r'^\s*([0-9a-f]+):\t(\S+)(?:\t([^@]*?))?\s*(?:@\s*(.*))?$')
FUNC = re.compile(r'^([0-9a-f]+) <(.+)>:$')
MASK = 0xFFFFFFFF


def split_mnemonic(m):
    """(base op, condition or None, sets flags) for an objdump mnemonic."""
    m = m.lower()
    width = re.search(r'\.[nw]$', m)
    if width:
        m = m[:-2]
    for base in BASES:
        if not m.startswith(base):
            continue
        rest = m[len(base):]
        mm = re.fullmatch(r'(s)?(%s)?(s)?' % '|'.join(CONDS), rest)
        if mm:
            cond = mm.group(2)
            return base, (None if cond in (None, 'al') else cond), bool(mm.group(1) or mm.group(3))
    return m, None, False


def split_ops(ops):
    out, depth, cur = [], 0, ''
    for ch in ops or '':
        if ch in '[{':
            depth += 1
        elif ch in ']}':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += ch
    if cur.strip():
        out.append(cur.strip())
    return out


def reg(tok):
    tok = tok.strip().rstrip('!')
    if tok in REGS:
        return REGS[tok]
    m = re.fullmatch(r'r(\d+)', tok)
    return int(m.group(1)) if m else None


def imm(tok):
    m = re.fullmatch(r'#(-?(?:0x[0-9a-f]+|\d+))', tok.strip().lower())
    return (int(m.group(1), 0) & MASK) if m else None


def shift(v, op, n):
    if op == 'lsl':
        return (v << n) & MASK
    if op == 'lsr':
        return (v >> n) & MASK
    if op == 'asr':
        return ((v - (1 << 32) if v & 0x80000000 else v) >> n) & MASK
    if op == 'ror':
        n &= 31
        return ((v >> n) | (v << (32 - n))) & MASK
    return None


def instruction_text(raw):
    """Keep track's text format; retain encoded widths for a complete-path proof."""
    lines, sizes = [], {}
    for line in raw.splitlines():
        m = re.match(r'^\s*([0-9a-f]+):\t([0-9a-f ]+)\t(.*)$', line)
        if m:
            words = m.group(2).split()
            if words and all(len(w) in (4, 8) for w in words):
                width = sum(len(w) // 2 for w in words)
                if width in (2, 4):
                    sizes[int(m.group(1), 16)] = width
            line = ' %s:\t%s' % (m.group(1), m.group(3))
        lines.append(line)
    return '\n'.join(lines), sizes



class MetadataUnknown(Exception):
    """Incomplete/unsupported compiler evidence keeps all original warnings."""


def dwarf_nodes(lines):
    """Stream readelf DIEs. Keep only ancestors and direct-child offsets."""
    header = re.compile(r'^\s*<(\d+)><([0-9a-f]+)>: Abbrev Number: (\d+)(?: \((DW_TAG_\w+)\))?\s*$')
    attr = re.compile(r'^\s*<[0-9a-f]+>\s+(DW_AT_\w+)\s*:\s*(.*?)\s*$')
    stack, current = [], None
    for line in lines:
        if 'Warning:' in line or 'Error:' in line:
            raise MetadataUnknown('readelf diagnostic')
        m = header.match(line)
        if m:
            if current is not None:
                yield current
            depth, offset, abbrev = int(m[1]), int(m[2], 16), int(m[3])
            while stack and stack[-1]['depth'] >= depth:
                stack.pop()
            if stack and depth != stack[-1]['depth']+1:
                raise MetadataUnknown('incomplete DIE nesting')
            current = dict(offset=offset, depth=depth, tag=m[4] if abbrev else None,
                           attrs={}, children=[], parents=tuple(stack))
            if abbrev:
                if not m[4]:
                    raise MetadataUnknown('missing DIE tag')
                if stack:
                    stack[-1]['children'].append(offset)
                stack.append(current)
        elif current is not None:
            m = attr.match(line)
            if m:
                if m[1] in current['attrs']:
                    raise MetadataUnknown('duplicate DIE attribute')
                current['attrs'][m[1]] = m[2]
            elif 'DW_AT_' in line:
                raise MetadataUnknown('unparsed DIE attribute')
    if current is not None:
        yield current


def dwarf_tree(nodes, offset):
    """A bounded complete subtree, with an observed sibling/end marker."""
    result, depth = {}, None
    for node in nodes:
        if depth is None:
            if node['offset'] != offset or not node['tag']:
                raise MetadataUnknown('DIE offset not found exactly')
            depth = node['depth']
        elif node['depth'] <= depth or node['tag'] is None and node['depth'] == depth + 1:
            return result
        if node['tag']:
            if node['offset'] in result or len(result) >= 4096:
                raise MetadataUnknown('ambiguous/oversized DIE subtree')
            result[node['offset']] = node
    raise MetadataUnknown('truncated DIE subtree')


def dwarf_number(value):
    m = re.fullmatch(r'\((?:addr|data[1248]|implicit_const|flag_present|flag)\) (0x[0-9a-f]+|\d+)(?:\s+\([^\n]*\))?', value or '')
    if not m:
        raise MetadataUnknown('unsupported numeric attribute')
    return int(m[1], 0)


def dwarf_ref(value):
    m = re.fullmatch(r'\(ref[1248]\) <0x([0-9a-f]+)>(?:, [^\n]*)?', value or '')
    if not m:
        raise MetadataUnknown('unsupported DIE reference')
    return int(m[1], 16)


def dwarf_register(value):
    m = re.fullmatch(r'\(exprloc\) 1 byte block: (5[0-3])\s+\(DW_OP_reg([0-3]) \(r([0-3])\)\)', value or '')
    if not m or int(m[1], 16) - 0x50 != int(m[2]) or m[2] != m[3]:
        raise MetadataUnknown('not one physical argument register')
    return int(m[2])


def location_rows(lines, offset):
    """Read a complete supported absolute-address location list, streaming."""
    active, pending, rows = False, False, []
    for line in lines:
        stripped = line.strip()
        if not active:
            if re.match(r'^%08x\s' % offset, stripped):
                active = True
            else:
                continue
        if '<End of list>' in line:
            if pending or not rows:
                raise MetadataUnknown('incomplete location list')
            return rows
        if re.fullmatch(r'[0-9a-f]+ [0-9a-f]+ \(base address\)', stripped):
            continue
        if re.fullmatch(r'[0-9a-f]+ v[0-9a-f]+ v[0-9a-f]+ views at [0-9a-f]+ for:', stripped):
            if pending:
                raise MetadataUnknown('missing location range')
            if any(int(v,16) for v in re.findall(r'\bv([0-9a-f]+)',stripped)):
                raise MetadataUnknown('nonzero location views not supported')
            pending = True
            continue
        m = re.fullmatch(r'([0-9a-f]{8}) ([0-9a-f]{8}) (\(.*\))', stripped)
        if m and pending:
            lo, hi = int(m[1], 16), int(m[2], 16)
            if hi < lo:
                raise MetadataUnknown('reversed location range')
            rows.append((lo, hi, m[3])); pending = False
            continue
        if stripped:
            raise MetadataUnknown('unsupported location-list row')
    raise MetadataUnknown('missing/truncated location list')


class ReadelfMetadata:
    """No raw dump or cross-ELF cache; only requested compact DIE subtrees."""
    def __init__(self, path):
        self.path, self.cache = str(path), {}
        self.exe = shutil.which('arm-none-eabi-readelf')
        if not self.exe and os.environ.get('DEVKITARM'):
            self.exe = str(Path(os.environ['DEVKITARM'])/'bin/arm-none-eabi-readelf')

    def lines(self, mode, offset=None):
        if not self.exe:
            raise MetadataUnknown('readelf unavailable')
        cmd = [self.exe, '--debug-dump='+mode, '--debug-dump=no-follow-links', '--wide']
        if offset is not None:
            cmd.append('--dwarf-start=0x%x' % offset)
        proc = subprocess.Popen(cmd+[self.path], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        try:
            yield from proc.stdout
            if proc.wait() != 0:
                raise MetadataUnknown('readelf failed')
        finally:
            proc.stdout.close()
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill(); proc.wait()

    def find_calls(self, return_pc):
        found = []
        lines=self.lines('info')
        try:
            for node in dwarf_nodes(lines):
                if node['tag'] == 'DW_TAG_call_site':
                    value = node['attrs'].get('DW_AT_call_return_pc')
                    if value is not None and dwarf_number(value) == return_pc:
                        callers = [p for p in node['parents'] if p['tag'] == 'DW_TAG_subprogram']
                        units = [p for p in node['parents'] if p['tag'] == 'DW_TAG_compile_unit']
                        if len(callers) != 1 or len(units) != 1:
                            raise MetadataUnknown('ambiguous caller/CU')
                        found.append((node['offset'], callers[0], units[0]))
        finally:
            lines.close()
        return found

    def die(self, offset):
        if offset not in self.cache:
            lines = self.lines('info', offset)
            try:
                parsed=dwarf_tree(dwarf_nodes(lines), offset)
                for key,node in parsed.items():
                    if key in self.cache and any(self.cache[key][field]!=node[field] for field in ('tag','depth','attrs','children')):
                        raise MetadataUnknown('conflicting duplicate DIE evidence')
                self.cache.update(parsed)
            finally:
                lines.close()
        if offset not in self.cache:
            raise MetadataUnknown('missing referenced DIE')
        return self.cache[offset]

    def locations(self, offset):
        lines = self.lines('loc')
        try:
            return location_rows(lines, offset)
        finally:
            lines.close()


class CompilerArguments:
    """Exact-build, defined C/C++ ABI evidence; Unknown checks all r0-r3.

    This is not a memory/return-integrity proof. In particular, it does not
    certify forged metadata, ABI-violating assembly or undefined execution.
    """
    def __init__(self, elf, path, disasm, widths, metadata=None):
        self.elf, self.path, self.widths = elf, Path(path), widths
        self.metadata = metadata or ReadelfMetadata(path)
        self.sha256 = hashlib.sha256(elf.data).hexdigest()
        self.calls, self.cache, self.unknown = {}, {}, {}
        for line in disasm.splitlines():
            m = LINE.match(line)
            if m:
                addr = int(m[1], 16)
                self.calls[addr] = None if addr in self.calls else (m[2], (m[3] or '').strip())

    def same_elf(self):
        h = hashlib.sha256()
        with self.path.open('rb') as stream:
            for block in iter(lambda:stream.read(1024*1024), b''):
                h.update(block)
        if h.hexdigest() != self.sha256:
            raise MetadataUnknown('ELF changed during certification')

    def attrs(self, node, allowed):
        if set(node['attrs']) - set('DW_AT_'+s for s in allowed.split()):
            raise MetadataUnknown('unsupported attributes on '+str(node['tag']))
        return node['attrs']

    def chain(self, offset, tag):
        chain, seen = [], set()
        while True:
            if offset in seen or len(chain) >= 16:
                raise MetadataUnknown('cyclic/long origin chain')
            seen.add(offset); node = self.metadata.die(offset)
            if node['tag'] != tag:
                raise MetadataUnknown('wrong origin tag')
            chain.append(node)
            refs = [node['attrs'][a] for a in ('DW_AT_specification','DW_AT_abstract_origin') if a in node['attrs']]
            if not refs:
                return chain
            if len(refs) != 1:
                raise MetadataUnknown('conflicting origins')
            offset = dwarf_ref(refs[0])

    def canonical_type(self, offset, seen=frozenset()):
        if offset in seen or len(seen) >= 24:
            raise MetadataUnknown('cyclic/long type chain')
        node = self.metadata.die(offset); a = node['attrs']; tag = node['tag']
        if tag in ('DW_TAG_typedef','DW_TAG_const_type','DW_TAG_volatile_type','DW_TAG_restrict_type'):
            return self.canonical_type(dwarf_ref(a.get('DW_AT_type')), seen | {offset})
        if tag == 'DW_TAG_pointer_type' and dwarf_number(a.get('DW_AT_byte_size')) == 4:
            if set(a) - {'DW_AT_byte_size','DW_AT_type'}:
                raise MetadataUnknown('nondefault pointer representation')
            pointee = dwarf_ref(a['DW_AT_type']) if 'DW_AT_type' in a else None
            if pointee is not None:
                self.metadata.die(pointee)  # Require a real referenced type.
            return ('pointer',4,pointee)
        if tag == 'DW_TAG_base_type':
            size, encoding = dwarf_number(a.get('DW_AT_byte_size')), dwarf_number(a.get('DW_AT_encoding'))
            if size in (1,2,4) and encoding in (2,5,6,7,8) and not set(a)-{'DW_AT_byte_size','DW_AT_encoding','DW_AT_name'}:
                return ('integer',size,encoding)
        raise MetadataUnknown('unsupported argument/result type')

    def function_range(self, node):
        a=node['attrs']; lo=dwarf_number(a.get('DW_AT_low_pc')); high=a.get('DW_AT_high_pc','')
        hi=dwarf_number(high); hi=hi if high.startswith('(addr)') else lo+hi
        if hi <= lo or 'DW_AT_ranges' in a:
            raise MetadataUnknown('unsupported function range')
        matches=[s for s in self.elf.symbols if s[3]==2 and (s[1]&~1)==lo]
        if len(matches)!=1 or matches[0][2]!=hi-lo or not matches[0][1]&1:
            raise MetadataUnknown('ambiguous/non-Thumb ELF function range')
        return lo,hi

    def entry_register(self, parameter, entry):
        value=parameter['attrs'].get('DW_AT_location','')
        if value.startswith('(exprloc)'):
            return dwarf_register(value)
        m=re.fullmatch(r'\(sec_offset\) 0x([0-9a-f]+) \(location list\)',value)
        if not m:
            raise MetadataUnknown('missing entry location')
        ranges=self.metadata.locations(int(m[1],16))
        if any(r[0]==r[1]==entry for r in ranges):raise MetadataUnknown('zero-length entry location')
        active=[r for r in ranges if r[0]<=entry<r[1]]
        if len(active)!=1:
            raise MetadataUnknown('ambiguous entry location')
        m=re.fullmatch(r'\(DW_OP_reg([0-3]) \(r([0-3])\)\)',active[0][2])
        if not m or m[1]!=m[2]:
            raise MetadataUnknown('unsupported physical entry location')
        return int(m[1])

    def certify(self, call):
        try:
            self.same_elf()
            if call not in self.cache:
                try:
                    self.cache[call]=self._certify(call)
                except MetadataUnknown:
                    self.cache[call]=self._audited_integer_sink(call)
            self.same_elf()
            return self.cache[call]
        except (MetadataUnknown,OSError,ValueError,KeyError,IndexError,struct.error) as exc:
            self.unknown[call]=str(exc)
            return None

    def _audited_integer_sink(self, call):
        """One reviewed ARM integer sink, not an address/value exemption.

        Divisor::operator()(int64_t) uses r2:r3 only as the numerator. Its
        reviewed machine body loads through `this` (r0, then ip), keeps its
        stack saves, and calls only the EABI signed integer division helper.
        Pin that whole body; an instruction change needs another review.
        Only the BL relocation to the independently resolved EABI symbol is
        normalized. Pointer r0 and even alignment-hole r1 remain checked.
        This handles the retained Thumb BLX calls without broadening the
        DWARF subset to arbitrary 64-bit parameters or ARM functions.
        """
        def fail(): raise MetadataUnknown('not the reviewed ARM integer sink')
        if struct.unpack_from('<H',self.elf.data,18)[0]!=40 or struct.unpack_from('<I',self.elf.data,36)[0]&0xFF000400 != 0x05000000:
            fail()
        insn=self.calls.get(call)
        if insn is None or insn[0]!='blx' or self.widths.get(call)!=4: fail()
        symbols=[s for s in self.elf.symbols if s[0]=='_ZNK14GameCaseRaster7DivisorclEx' and s[3]==2]
        if len(symbols)!=1: fail()
        name,target,size,_,_=symbols[0]
        if target&3 or size!=264: fail()
        text=re.fullmatch(r'([0-9a-f]+) <[^>]+>',insn[1])
        if not text or int(text[1],16)!=target: fail()
        def code(address,length):
            secs=[s for s in self.elf.sections if s['type']==SHT_PROGBITS and s['flags']&4 and
                  s['addr']<=address and address+length<=s['addr']+s['size']]
            if len(secs)!=1: fail()
            s=secs[0]; offset=s['offset']+address-s['addr']
            return self.elf.data[offset:offset+length]
        h1,h2=struct.unpack('<HH',code(call,4))
        if h1&0xF800!=0xF000 or h2&0xF801!=0xE800: fail()
        delta=((h1&0x7FF)<<12)|((h2&0x7FE)<<1)
        if delta&0x400000: delta-=0x800000
        if (((call+4)&~3)+delta)&MASK != target: fail()
        body=bytearray(code(target,size))
        instruction=struct.unpack_from('<I',body,0xF8)[0]
        if instruction>>24!=0xEB: fail()
        displacement=instruction&0xFFFFFF
        if displacement&0x800000: displacement-=0x1000000
        helper=target+0xF8+8+4*displacement
        helpers=[s for s in self.elf.symbols if s[0]=='__aeabi_ldivmod' and s[3]==2]
        if len(helpers)!=1 or helpers[0][1]!=helper: fail()
        struct.pack_into('<I',body,0xF8,0xEB000000)
        digest=hashlib.sha256(body).hexdigest()
        if digest!='f8486d95506be74b011bb48f9d4b26abce855c24d012ca1e1f05d0772deff097': fail()
        return dict(mask=[0,1],call=call,target=target,scalar_registers=[2,3],
                    audited_integer_sink=name,body_sha256=digest,helper=helper,elf_sha256=self.sha256)

    def _certify(self, call):
        # ARM ELF32 LE EABI5, normal soft-float PCS; no implicit ABI guessing.
        if struct.unpack_from('<H',self.elf.data,18)[0]!=40 or struct.unpack_from('<I',self.elf.data,36)[0]&0xFF000400 != 0x05000000:
            raise MetadataUnknown('unsupported ELF ABI')
        insn=self.calls.get(call)
        if insn is None or insn[0]!='bl' or self.widths.get(call)!=4:
            raise MetadataUnknown('not an unconditional four-byte Thumb BL')
        target_text=re.fullmatch(r'([0-9a-f]+) <[^>]+>',insn[1])
        if not target_text:
            raise MetadataUnknown('unresolved disassembly call target')
        sections=[s for s in self.elf.sections if s['type']==SHT_PROGBITS and s['flags']&4 and s['addr']<=call and call+4<=s['addr']+s['size']]
        if len(sections)!=1:
            raise MetadataUnknown('ambiguous call bytes')
        sec=sections[0]; at=sec['offset']+call-sec['addr']; h1,h2=struct.unpack_from('<HH',self.elf.data,at)
        if h1&0xF800!=0xF000 or h2&0xF800!=0xF800:
            raise MetadataUnknown('instruction bytes are not Thumb BL')
        delta=((h1&0x7FF)<<12)|((h2&0x7FF)<<1)
        if delta&0x400000:delta-=0x800000
        target=(call+4+delta)&MASK
        if target!=int(target_text[1],16):
            raise MetadataUnknown('decoded/disassembled target disagreement')
        bindings=self.metadata.find_calls(call+4)
        if len(bindings)!=1:
            raise MetadataUnknown('missing/ambiguous call-site DIE')
        site_offset,caller,unit=bindings[0]
        lo,hi=self.function_range(caller)
        if not lo<=call<call+4<=hi:
            raise MetadataUnknown('call outside caller range')
        language=dwarf_number(unit['attrs'].get('DW_AT_language'))
        if language not in (1,2,4,12,25,26,29,33):
            raise MetadataUnknown('not supported C/C++ compilation unit')
        site=self.metadata.die(site_offset)
        if site['tag']!='DW_TAG_call_site':raise MetadataUnknown('not a call-site DIE')
        a=self.attrs(site,'call_return_pc call_origin sibling')
        if dwarf_number(a.get('DW_AT_call_return_pc'))!=call+4:
            raise MetadataUnknown('wrong call return PC')
        chain=self.chain(dwarf_ref(a.get('DW_AT_call_origin')),'DW_TAG_subprogram')
        entry,end=self.function_range(chain[0])
        if entry!=target:raise MetadataUnknown('origin/target disagreement')
        signatures=[]; returns=[]; objects=[]
        for function in chain:
            a=self.attrs(function,'abstract_origin specification low_pc high_pc frame_base call_all_calls sibling external name linkage_name type decl_file decl_line decl_column object_pointer inline accessibility declaration prototyped calling_convention')
            if 'DW_AT_calling_convention' in a and dwarf_number(a['DW_AT_calling_convention'])!=1:
                raise MetadataUnknown('custom calling convention')
            if 'DW_AT_type' in a:returns.append(self.canonical_type(dwarf_ref(a['DW_AT_type'])))
            children=[self.metadata.die(o) for o in function['children']]
            if any(n['tag']=='DW_TAG_unspecified_parameters' for n in children):
                raise MetadataUnknown('variadic signature')
            signatures.append([n for n in children if n['tag']=='DW_TAG_formal_parameter'])
            objects.append(dwarf_ref(a['DW_AT_object_pointer']) if 'DW_AT_object_pointer' in a else None)
        declaration=chain[-1]['attrs']
        if not all(k in declaration for k in ('DW_AT_decl_file','DW_AT_decl_line','DW_AT_name')):
            raise MetadataUnknown('opaque declaration')
        if language in (1,2,12,29) and dwarf_number(declaration.get('DW_AT_prototyped'))!=1:
            raise MetadataUnknown('unprototyped C')
        if returns and any(t!=returns[0] for t in returns):raise MetadataUnknown('inconsistent return type')
        if returns and 'DW_AT_type' not in declaration:raise MetadataUnknown('missing declared result type')
        if objects[-1] is not None and not returns:
            raise MetadataUnknown('void member/constructor/destructor not supported')
        count=len(signatures[-1])
        if not 1<=count<=4 or any(len(s)!=count for s in signatures):
            raise MetadataUnknown('incomplete/changed formal list')
        formal_evidence=[]
        for index in range(count):
            types=[]; roles=[]
            for level,signature in enumerate(signatures):
                parameter=signature[index]; origins=self.chain(parameter['offset'],'DW_TAG_formal_parameter')
                if level+1<len(signatures) and len(origins)>1 and signatures[level+1][index]['offset'] not in [n['offset'] for n in origins]:
                    raise MetadataUnknown('formal origin/order disagreement')
                defined_types=[]; artificial=[]
                for n in origins:
                    attrs=self.attrs(n,'abstract_origin specification type artificial name location GNU_locviews decl_file decl_line decl_column')
                    if 'DW_AT_type' in attrs:defined_types.append(self.canonical_type(dwarf_ref(attrs['DW_AT_type'])))
                    if 'DW_AT_artificial' in attrs:artificial.append(dwarf_number(attrs['DW_AT_artificial']))
                if not defined_types or any(t!=defined_types[0] for t in defined_types):raise MetadataUnknown('ambiguous formal type')
                if artificial and any(v!=1 for v in artificial):raise MetadataUnknown('conflicting artificial parameter')
                types.append(defined_types[0]);roles.append(bool(artificial))
                if objects[level] is not None and objects[level]!=signature[0]['offset']:
                    raise MetadataUnknown('unmatched object parameter')
            if any(t!=types[0] for t in types) or any(v!=roles[0] for v in roles):
                raise MetadataUnknown('declaration/concrete formal mismatch')
            if roles[0] and (index!=0 or types[0][0]!='pointer' or objects[-1]!=signatures[-1][0]['offset']):
                raise MetadataUnknown('hidden/artificial parameter')
            if index==0 and objects[-1] is not None and not roles[0]:raise MetadataUnknown('missing artificial this')
            register=self.entry_register(signatures[0][index],entry)
            if register!=index:raise MetadataUnknown('noncanonical entry-register mapping')
            formal_evidence.append(dict(register=register,type=types[0],artificial=roles[0],dies=[s[index]['offset'] for s in signatures]))
        parameters=[self.metadata.die(o) for o in site['children']]
        if len(parameters)!=count or any(n['tag']!='DW_TAG_call_site_parameter' for n in parameters):
            raise MetadataUnknown('incomplete call-site parameter mapping')
        for index,parameter in enumerate(parameters):
            a=self.attrs(parameter,'location call_value')
            if dwarf_register(a.get('DW_AT_location'))!=index:raise MetadataUnknown('call-site register mismatch')
            # The initial supported producer subset describes register values
            # with DW_OP_bregN + signed offset; retain other expressions as Unknown.
            m=re.fullmatch(r'\(exprloc\) (\d+) byte block: ([0-9a-f ]+)\s+\(DW_OP_breg(\d+) \(r(\d+)\): (-?\d+)\)',a.get('DW_AT_call_value',''))
            if not m:raise MetadataUnknown('unsupported call-value expression')
            encoded=bytes(int(word,16) for word in m[2].split()); value=0; shift_bits=0
            if len(encoded)!=int(m[1]) or not 2<=len(encoded)<=6 or int(m[3])!=int(m[4]) or not 0<=int(m[3])<=15 or encoded[0]!=0x70+int(m[3]):
                raise MetadataUnknown('inconsistent call-value bytes')
            for byte in encoded[1:]:
                value|=(byte&0x7f)<<shift_bits;shift_bits+=7
            if encoded[-1]&0x80 or any(not b&0x80 for b in encoded[1:-1]):raise MetadataUnknown('truncated call value')
            if encoded[-1]&0x40:value-=1<<shift_bits
            if value!=int(m[5]):raise MetadataUnknown('call-value decode disagreement')
        return dict(mask=list(range(count)),call=call,target=target,return_pc=call+4,
                    caller_die=caller['offset'],caller_range=[lo,hi],callee_range=[entry,end],
                    call_site_die=site_offset,origin_dies=[n['offset'] for n in chain],
                    formals=formal_evidence,elf_sha256=self.sha256)


def certified_call_hits(hits, classifier, notes):
    kept=[]
    for hit in hits:
        m=re.fullmatch(r'call argument r([0-3]) through a register',hit['kind'])
        certificate=classifier.certify(int(hit['address'],16)) if m and 'allowed' not in hit else None
        if certificate is not None and int(m[1]) not in certificate['mask']:
            role='scalar' if int(m[1]) in certificate.get('scalar_registers',[]) else 'scratch'
            notes.append('ABI %s r%s at %s: %s' % (role,m[1],hit['address'],json.dumps(certificate,sort_keys=True)))
        else:
            kept.append(hit)
    return kept


def track(disasm, literal_word, is_linked, report):
    """Follow constants through registers. literal_word(addr) -> the word the
    image holds there (or None); is_linked(addr) -> True when that word carries a
    relocation. report(kind, insn_addr, func, value, linked) for every access
    base or call argument whose value is known."""
    st = {}           # reg -> (value, linked)
    func = None

    def val(r):
        return st.get(r)

    def setr(r, v, linked=False):
        if r is None:
            return
        if v is None:
            st.pop(r, None)
        else:
            st[r] = (v & MASK, linked)

    for line in disasm.splitlines():
        fm = FUNC.match(line)
        if fm:
            st.clear()
            func = fm.group(2)
            continue
        m = LINE.match(line)
        if not m:
            continue
        addr, mnem, ops, comment = int(m.group(1), 16), m.group(2), m.group(3) or '', m.group(4) or ''
        if mnem.startswith('.'):
            continue
        base, cond, _ = split_mnemonic(mnem)
        o = split_ops(ops)
        dest = reg(o[0]) if o else None

        # memory accesses: [rn], [rn, #imm], [rn, rm{, lsl #n}], [rn], #imm
        if base.startswith(('ldr', 'str')):
            mem = next((x for x in o if x.startswith('[')), None)
            if mem is not None:
                inner = split_ops(mem.strip('[]!').strip())
                rn = reg(inner[0]) if inner else None
                if rn == 15 and base == 'ldr' and comment:
                    lm = re.match(r'\(([0-9a-f]+)', comment)
                    if lm and cond is None:
                        la = int(lm.group(1), 16)
                        w = literal_word(la)
                        setr(dest, w, is_linked(la))
                        continue
                if rn is not None and rn not in (13, 15) and val(rn) is not None:
                    bv, blinked = val(rn)
                    off = 0
                    post = ops.split(']', 1)[1] if ']' in ops else ''
                    if len(inner) > 1 and not post.strip().startswith(','):
                        i2 = imm(inner[1])
                        if i2 is not None:
                            off = i2
                        else:
                            r2 = reg(inner[1])
                            v2 = val(r2) if r2 is not None else None
                            if v2 is None:
                                off = None
                            else:
                                off = v2[0]
                                blinked = blinked or v2[1]   # [rn, rm]: either may be the linked address
                                if len(inner) > 2:
                                    sm = re.fullmatch(r'(lsl|lsr|asr|ror) #(\d+)', inner[2].strip())
                                    off = shift(off, sm.group(1), int(sm.group(2))) if sm else None
                    if off is not None:
                        report('store' if base.startswith('str') else 'load', addr, func, (bv + off) & MASK, blinked)
            if base.startswith('ldr'):
                setr(dest, None)
                if base == 'ldrd' and dest is not None:
                    setr(dest + 1, None)
                if dest == 15:
                    st.clear()
            if '!' in ops or re.search(r'\],', ops):
                wb = reg(ops.split('[', 1)[1].split(']')[0].split(',')[0]) if '[' in ops else None
                setr(wb, None)
            continue

        if base in ('ldm', 'ldmia', 'ldmib', 'ldmda', 'ldmdb', 'ldmfd', 'stm', 'stmia', 'stmib', 'stmda', 'stmdb', 'stmfd'):
            rn = reg(o[0]) if o else None
            if rn is not None and rn != 13 and val(rn) is not None:
                bv, blinked = val(rn)
                report('store' if base.startswith('stm') else 'load', addr, func, bv, blinked)
            if o and o[0].endswith('!'):
                setr(rn, None)
            if base.startswith('ldm'):
                regs = re.findall(r'(r\d+|sb|sl|fp|ip|lr|pc)', ''.join(o[1:]))
                for r in regs:
                    setr(reg(r), None)
                if 'pc' in regs:
                    st.clear()
            continue
        if base in ('push',):
            continue
        if base == 'pop':
            regs = re.findall(r'(r\d+|sb|sl|fp|ip|lr|pc)', ops)
            for r in regs:
                setr(reg(r), None)
            if 'pc' in regs:
                st.clear()
            continue
        if base in ('bl', 'blx') and not (o and reg(o[0]) is not None and base == 'blx' and False):
            for r in range(4):
                if val(r) is not None:
                    v, linked = val(r)
                    report('call argument r%d' % r, addr, func, v, linked)
            for r in (0, 1, 2, 3, 12, 14):
                setr(r, None)
            if base == 'blx' and o and reg(o[0]) is not None and cond is None:
                pass
            continue
        if base in ('b', 'bx'):
            if cond is None:
                st.clear()
            continue
        if base in ('cmp', 'cmn', 'tst', 'teq', 'msr', 'mcr', 'nop', 'svc', 'swi', 'bkpt', 'push'):
            continue
        if dest is None:
            continue
        if cond is not None:
            setr(dest, None)   # conditional: the value depends on the path
            if dest == 15:
                pass
            continue

        # data processing with a known result
        args = o[1:]
        result = None
        linked = False
        if base in ('mov', 'cpy', 'mvn') and len(args) >= 1:
            i1 = imm(args[0])
            if i1 is not None:
                result = i1
            else:
                r1 = reg(args[0])
                if r1 is not None and val(r1) is not None:
                    result, linked = val(r1)
                    if len(args) > 1:
                        sm = re.fullmatch(r'(lsl|lsr|asr|ror) #(\d+)', args[1].strip())
                        result = shift(result, sm.group(1), int(sm.group(2))) if sm else None
            if result is not None and base == 'mvn':
                result = ~result & MASK
        elif base in ('lsl', 'lsr', 'asr', 'ror'):
            src, amt = (args[0], args[1]) if len(args) == 2 else (o[0], args[0]) if len(args) == 1 else (None, None)
            r1 = reg(src) if src else None
            n = imm(amt) if amt else None
            if r1 is not None and val(r1) is not None and n is not None:
                result = shift(val(r1)[0], base, n)
                linked = val(r1)[1]
        elif base in ('add', 'sub', 'rsb', 'and', 'orr', 'eor', 'bic', 'adc', 'sbc', 'rsc'):
            if len(args) == 1:
                a, b = o[0], args[0]           # Thumb two-operand form: rd = rd op x
            elif len(args) >= 2:
                a, b = args[0], args[1]
            else:
                a = b = None
            ra = reg(a) if a else None
            va = val(ra) if ra is not None else None
            if ra == 15:
                va = None                      # pc-relative (adr): linked, not tracked
            ib = imm(b) if b else None
            blinked = False
            if ib is None and b is not None:
                rb = reg(b)
                vb = val(rb) if rb is not None else None
                if vb is not None:
                    ib, blinked = vb
                    if len(args) >= 3:
                        sm = re.fullmatch(r'(lsl|lsr|asr|ror) #(\d+)', args[2].strip())
                        ib = shift(ib, sm.group(1), int(sm.group(2))) if sm else None
            if va is not None and ib is not None and base not in ('adc', 'sbc', 'rsc'):
                x = va[0]
                linked = va[1] or blinked   # a linked address plus an offset stays linked
                result = {'add': x + ib, 'sub': x - ib, 'rsb': ib - x, 'and': x & ib, 'orr': x | ib,
                          'eor': x ^ ib, 'bic': x & ~ib}[base] & MASK
        elif base == 'neg' and args:
            r1 = reg(args[0])
            if r1 is not None and val(r1) is not None:
                result = (-val(r1)[0]) & MASK
        setr(dest, result, linked)
        if dest == 15:
            st.clear()


# Code: the resident text, the cold-page gates (resident, own output section) and
# the cold pages (INFO: not loaded with the image, loaded into the guest's span at
# run time; romsel_dsimenutheme/arm9/cold_pages_guest.ld). All three are checked.
CODE_SECTIONS = ('.text', '.cold.gate', '.cold.pages', '.closed.pages')
# Pages of which one at a time lies at the same address have a section each, .cold.<page>. The image is looked at once
# for each of them, as if the others were not there (views()); PAGES: what is a cold page in the view that is looked at.
PAGES = ('.cold.pages', '.closed.pages')


def views(elf_path):
    names = sorted(n for n in section_names(elf_path) if n.startswith('.cold.') and n not in CODE_SECTIONS)
    return [(n, tuple(m for m in names if m != n)) for n in names] or [(None, ())]


def check_view(job):
    global CODE_SECTIONS, PAGES
    elf_path, map_path, kind, assets, (page, hide) = job
    ASSETS.update(assets)
    use_kind(kind)
    if page:
        # from the lists as they stand in the file: a worker process looks at more than one page, and must not see the last one's code too
        CODE_SECTIONS = tuple(n for n in CODE_SECTIONS if n not in (page, *hide)) + (page,)
        PAGES = tuple(n for n in PAGES if n not in (page, *hide)) + (page,)
    fails, notes, hits, members = check(elf_path, map_path, kind, hide)
    return [('with %s: ' % page if page else '') + f for f in fails], notes, hits, members


def check_all(elf_path, map_path, kind):
    from concurrent.futures import ProcessPoolExecutor
    jobs = [(elf_path, map_path, kind, tuple(ASSETS), v) for v in views(elf_path)]
    if len(jobs) == 1:
        return check_view(jobs[0])
    with ProcessPoolExecutor(min(4, len(jobs))) as pool:
        done = list(pool.map(check_view, jobs))
    fails, notes, seen = [], [], set()
    for (page, _), (f, n, _, _) in zip(views(elf_path), done):
        notes += [x for x in n if x not in seen]
        seen.update(n)
        fails += f
    hits = list({json.dumps(h, sort_keys=True): h for _, _, hs, _ in done for h in hs}.values())
    return fails, notes, hits, done[0][3]


def section_names(elf_path):
    return {s['name'] for s in Elf(elf_path).sections}


def case_tables(elf, maps):
    """[lo, hi) of every switch table the compiler put right after a call to one
    of libgcc's __gnu_thumb1_case_* helpers: branch offsets (bytes, halfwords or
    words) that the helper adds to the return address, which the mapping symbols
    mark as data ($d) up to the next mapping symbol. Not addresses."""
    helpers = {v & ~1 for (n, v, sz, t, sh) in elf.symbols if n.startswith('__gnu_thumb1_case_')}
    if not helpers:
        return []
    secs = [s for s in elf.sections if s['name'] in CODE_SECTIONS and s['type'] == SHT_PROGBITS]

    def half(a):
        for s in secs:
            if s['addr'] <= a < s['addr'] + s['size'] - 1:
                return struct.unpack_from('<H', elf.data, s['offset'] + a - s['addr'])[0]
        return None

    out = []
    for i, (d, kind) in enumerate(maps):
        if kind != '$d':
            continue
        for back in (4, 6):                       # the BL, or the BL and the word-alignment pad
            h1, h2 = half(d - back), half(d - back + 2)
            if h1 is None or h2 is None or (h1 & 0xF800) != 0xF000 or (h2 & 0xF800) != 0xF800:
                continue
            off = ((h1 & 0x7FF) << 12) | ((h2 & 0x7FF) << 1)
            if off & 0x400000:
                off -= 0x800000
            if (d - back + 4 + off) in helpers:
                end = next((m for m, _ in maps[i + 1:] if m > d), d)
                out.append((d, end))
                break
    return out


def objdump_text(elf_path, instruction_sizes=None):
    exe = shutil.which('arm-none-eabi-objdump')
    if not exe and os.environ.get('DEVKITARM'):
        cand = Path(os.environ['DEVKITARM']) / 'bin' / 'arm-none-eabi-objdump'
        exe = str(cand) if cand.exists() else None
    if not exe:
        raise SystemExit('guest_image_check: FAIL arm-none-eabi-objdump not found (PATH or $DEVKITARM/bin); '
                         'check 4 cannot run')
    sections = [a for n in CODE_SECTIONS for a in ('-j', n) if n in section_names(elf_path)]
    raw_option = ['--no-show-raw-insn'] if instruction_sizes is None else []
    r = subprocess.run([exe, '-D' if '.cold.pages' in sections else '-d', *raw_option, *sections, elf_path],
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit('guest_image_check: FAIL objdump: %s' % (r.stderr or r.stdout).strip()[:400])
    if instruction_sizes is not None:
        text, sizes = instruction_text(r.stdout)
        instruction_sizes.update(sizes)
        return text
    return r.stdout


def check(elf_path, map_path, kind, hide=()):
    elf, lmap = Elf(elf_path, hide), LinkMap(map_path, hide)
    fails, notes = [], []

    # 1. placement
    for s in elf.sections:
        if not (s['flags'] & SHF_ALLOC) or s['size'] == 0:
            continue
        vma, name = s['addr'], s['name']
        if s['type'] == SHT_NOBITS:
            if not (LENT_HI_LO <= vma and vma + s['size'] <= LENT_HI_HI):
                fails.append('placement: zero-fill %s at 0x%08X is not in lent_hi' % (name, vma))
            continue
        lma = elf.lma_of(s)
        if not (IMAGE_LO <= lma and lma + s['size'] <= IMAGE_HI):
            fails.append('placement: %s loads at 0x%08X, outside the image window' % (name, lma))
        if name == '.hg_data':
            if not (LENT_HI_LO <= vma and vma + s['size'] <= LENT_HI_HI):
                fails.append('placement: .hg_data runs at 0x%08X, not in lent_hi' % vma)
        elif vma != lma:
            fails.append('placement: %s runs at 0x%08X but loads at 0x%08X (only .hg_data may)' % (name, vma, lma))
    header = [s for s in elf.sections if s['name'] == '.hg_header']
    if not header or header[0]['addr'] != IMAGE_LO or header[0]['size'] != 64:
        fails.append('placement: the 64-byte .hg_header is not first at 0x%08X' % IMAGE_LO)
    entry_syms = [v for (n, v, sz, t, sh) in elf.symbols if n == '__hg_entry']
    if not entry_syms or elf.entry != entry_syms[0]:
        fails.append('placement: the ELF entry is not __hg_entry')

    # 2. members
    for lib, member in lmap.members:
        if lib == 'libcalico_ds9.a' and member in CALICO_FORBIDDEN:
            fails.append('members: libcalico_ds9.a(%s) is linked: %s' % (member, CALICO_FORBIDDEN[member]))
        if kind == 'hello' and lib in ('libnds9.a', 'libnds9d.a') and member not in LIBNDS_ALLOWED_HELLO:
            fails.append('members: guest hello links %s(%s)' % (lib, member))
    if not any(lib == 'libcalico_ds9.a' for lib, _ in lmap.members):
        notes.append('members: no libcalico_ds9.a member listed (is this the guest map?)')

    # 3. fixed addresses
    relocated = {}
    for tgt, off, rtype, sym in elf.relocations():
        if not (tgt['flags'] & SHF_ALLOC) and tgt['name'] not in PAGES:
            continue
        relocated[off] = rtype
    maps = sorted((v, n[:2]) for (n, v, sz, t, sh) in elf.symbols
                  if n in ('$a', '$t', '$d') or n.startswith(('$a.', '$t.', '$d.')))
    map_addrs = [m[0] for m in maps]

    def state(addr):
        i = bisect.bisect_right(map_addrs, addr) - 1
        return maps[i][1] if i >= 0 else None

    funcs = sorted((v & ~1, v + sz, n) for (n, v, sz, t, sh) in elf.symbols if t in (1, 2) and sz > 0)
    fstarts = [f[0] for f in funcs]

    def symbol_at(addr):
        i = bisect.bisect_right(fstarts, addr) - 1
        if i >= 0 and funcs[i][0] <= addr < funcs[i][1]:
            return funcs[i][2]
        return None

    def rtype_is_data(addr):
        """True for a word of a cold page that lies in an input .rodata section
        and carries no relocation: data (like .rodata of the resident image, whose
        unrelocated words are not scanned either), not a code literal."""
        return relocated.get(addr) is None and lmap.section_at(addr).startswith('.rodata')

    tables = case_tables(elf, maps)
    table_starts = [t[0] for t in tables]

    def in_case_table(addr):
        i = bisect.bisect_right(table_starts, addr) - 1
        return i >= 0 and tables[i][0] <= addr < tables[i][1]

    hits = []
    for s in elf.sections:
        if s['type'] != SHT_PROGBITS or s['size'] < 4:
            continue
        if not (s['flags'] & SHF_ALLOC) and s['name'] not in PAGES:
            continue
        code = s['name'] in CODE_SECTIONS
        raw = elf.data[s['offset']:s['offset'] + s['size']]
        base = s['addr']
        for off in range(0, len(raw) - 3, 4):
            addr = base + off
            if addr & 3:
                continue
            if code and in_case_table(addr) and relocated.get(addr) is None:
                continue       # a switch table after a __gnu_thumb1_case_* call: branch offsets
            if code and s['name'] in PAGES and rtype_is_data(addr):
                continue       # a cold page's own read-only data (tables, text): checked as data below
            v = struct.unpack_from('<I', raw, off)[0]
            rtype = relocated.get(addr)
            if rtype is not None and rtype not in WORD_RELOCS:
                continue       # an instruction with a branch/call relocation
            if code and rtype is None and state(addr) != '$d':
                continue       # an instruction, not a literal
            if not code and rtype is None:
                continue       # data with no relocation: pixels, text, tables (the source check covers constants)
            if rtype is not None and rtype in (R_ARM_REL32, R_ARM_PREL31):
                continue       # a relative offset, not an address
            w = window(v, rtype is not None)
            if w is None:
                continue
            obj = lmap.object_at(addr)
            reason = allowed(v, obj, 'code' if code else 'data') if rtype is None or 0x0200C000 <= v < 0x02030000 else None
            hit = dict(address='0x%08X' % addr, value='0x%08X' % v, window=w, object=short_obj(obj),
                       symbol=symbol_at(addr), section=s['name'],
                       kind='relocated pointer' if rtype is not None else ('code literal' if code else 'data word'))
            if reason:
                hit['allowed'] = reason
            hits.append(hit)
    for h in hits:
        if 'allowed' not in h:
            fails.append('fixed: %s 0x%s in %s (%s%s) at %s: %s' % (
                h['kind'], h['value'][2:], h['object'], h['section'],
                ', ' + h['symbol'] if h['symbol'] else '', h['address'], h['window']))

    # 4. constants followed through registers
    text_sec = next((s for s in elf.sections if s['name'] == '.text'), None)

    def literal_word(a):
        for s in elf.sections:
            if s['type'] == SHT_PROGBITS and (s['flags'] & SHF_ALLOC or s['name'] in PAGES) \
                    and s['addr'] <= a < s['addr'] + s['size'] - 3:
                return struct.unpack_from('<I', elf.data, s['offset'] + a - s['addr'])[0]
        return None

    tracked = []

    def report(kind_, insn, func, value, linked):
        w = window(value, linked)
        if w is None:
            return
        obj = lmap.object_at(insn)
        reason = allowed_tracked(value, obj, func, kind_)
        h = dict(address='0x%08X' % insn, value='0x%08X' % value, window=w, object=short_obj(obj),
                 symbol=func, section='.text', kind='%s through a register' % kind_)
        if reason:
            h['allowed'] = reason
        tracked.append(h)

    if text_sec is not None:
        instruction_sizes = {}
        disasm = objdump_text(elf_path, instruction_sizes)
        track(disasm, literal_word, lambda a: a in relocated, report)
        classifier=CompilerArguments(elf,elf_path,disasm,instruction_sizes)
        tracked=certified_call_hits(tracked,classifier,notes)
        notes.extend('ABI conservative at 0x%08x: %s' % item for item in sorted(classifier.unknown.items()))
    for h in tracked:
        if 'allowed' not in h:
            fails.append('tracked: %s 0x%s in %s (%s) at %s: %s' % (
                h['kind'], h['value'][2:], h['object'], h['symbol'], h['address'], h['window']))
    hits.extend(tracked)

    # 5. stacks
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import guest_stacks
    fails += ['stacks: ' + f for f in guest_stacks.check_stacks(elf_path, out=lambda line: notes.append(line), hide=hide)]
    return fails, notes, hits, lmap.members


def main(argv):
    args = [a for a in argv[1:]]
    kind, report = None, None
    if '--kind' in args:
        i = args.index('--kind'); kind = args[i + 1]; del args[i:i + 2]
    if '--report' in args:
        i = args.index('--report'); report = args[i + 1]; del args[i:i + 2]
    while '--assets' in args:
        i = args.index('--assets'); d = Path(args[i + 1]); del args[i:i + 2]
        if not d.is_dir():
            print('guest_image_check: FAIL --assets %s is not a folder' % d, file=sys.stderr)
            return 2
        ASSETS.update(p.stem for p in d.iterdir() if p.is_file())
        ASSETS.update(p.name for p in d.iterdir() if p.is_file())   # bin2o objects keep the extension: x.bin -> x.bin.o
    if len(args) != 2 or kind not in ('menu', 'menu-hw', 'hello'):
        print(__doc__, file=sys.stderr)
        return 2
    use_kind(kind)
    fails, notes, hits, members = check_all(args[0], args[1], kind)
    allowed_hits = [h for h in hits if 'allowed' in h]
    if report:
        Path(report).write_text(json.dumps(dict(elf=args[0], kind=kind, failures=fails, notes=notes, hits=hits,
                                                members=['%s(%s)' % m for m in members]), indent=1) + '\n')
    for n in notes:
        print('guest_image_check: note ' + n)
    if fails:
        for f in fails:
            print('guest_image_check: FAIL ' + f)
        print('guest_image_check: %d failure(s) in %s' % (len(fails), args[0]))
        return 1
    print('guest_image_check: PASS %s (%s): placement, %d archive members, no fixed address '
          '(%d allowed constants), stacks' % (args[0], kind, len(members), len(allowed_hits)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
