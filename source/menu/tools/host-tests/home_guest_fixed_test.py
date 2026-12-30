#!/usr/bin/env python3
"""Fixed addresses in the Home guest build (universal/include/common/homeGuestFixed.h).

A Home guest is this menu running while a DS game is paused. The game's RAM,
the top 16 KiB, shared and ARM7 WRAM and the GBA slot are the game's, so no
guest-built line may use a fixed address there except through the HG_* forms
(universal/home_guest/README.md). guest_image_check.py checks the linked image;
this test checks the sources, the forms themselves and the image check's own
parts. Three parts, each with negative controls that must fail:

 1. Source scan. Every guest-built source (the arm9 Makefile's SOURCES folders,
    each one classified guest or not; an unclassified folder fails; the headers
    and .inl files beside the sources too) and every header folder a guest build
    includes (the Makefile's INCLUDES; an unscanned one fails), comments and
    strings stripped, with #if/#ifdef/#ifndef/#elif/#else followed three ways
    (true, false, unknown: both branches are scanned). A constant in a forbidden
    window passes only
    - inside HG_RELOC(...) when it is a word with a copy;
    - in HG_GUEST_VALUE's first argument (never its second) or HG_NOT_IN_GUEST(...);
    - after HG_GUEST_UNREACHABLE(), HG_GUEST_SKIP() or HG_GUEST_SKIP_RETURN(v)
      when that is the first statement of an enclosing block;
    - in the braced body of `if (HG_GUEST_VALUE(e, false))` (or 0): the whole
      condition is the one form, so a guest never runs that body;
    - in a region a guest does not compile, or a module it filters out
      (the filter-out lists must equal EXCLUDED_OBJECTS);
    - or through SOURCE_ALLOW (file, value, reason[, names[, files that may use them]]); an entry that
      matches nothing fails, and so does a guest-built use of its names.
 2. Relocation semantics. homeGuestFixed.h compiled on the host as a guest
    (-DHOME_GUEST -DHG_HOST_TEST): every word a source relocates, PersonalData
    and the three single words read __hg_fixed; the edges of the two copied
    ranges reach hgRelocateFixedSlow; HG_GUEST_VALUE and HG_NOT_IN_GUEST never
    evaluate the normal expression; and the normal build's forms expand to the
    original tokens.
 3. Image-check units. guest_image_check.py's track(), window() and allowed()
    on synthetic input: a Thumb-built 0x02100000 store is reported, a clean
    sequence is not.

Needs python3 and a host C compiler only (no devkitARM).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import bisect
import collections
import copy
import json
import struct
import os
import re
import shutil
import subprocess
import sys
import tempfile
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ARM9 = 'romsel_dsimenutheme/arm9'
MAKEFILE = ARM9 + '/Makefile'
FIXED_H = 'universal/include/common/homeGuestFixed.h'
IMAGE_CHECK = 'tools/home-guest/guest_image_check.py'

# ---------------------------------------------------------------------------
# Part 1: the source scan
# ---------------------------------------------------------------------------

# Every folder the arm9 Makefile's SOURCES lines name, repo-relative. (source/common
# is named by the Makefile but does not exist: nothing to scan.)
GUEST_DIRS = {
    ARM9 + '/source', ARM9 + '/source/common', ARM9 + '/source/graphics', ARM9 + '/source/tool',
    'universal/source', 'universal/arm9/source', 'universal/source/common', 'universal/source/processorMessages',
    'universal/source/nds_loader', 'universal/source/tonccpy', 'universal/source/lodepng',
    'universal/sdmmc/arm9/source', ARM9 + '/source/homeGuest', ARM9 + '/source/homeGuest/hello',
    'universal/lidSleep/arm9',   # compiled, but empty there: Home over a held game asks the loader (menuHomeLidSleep)
    'universal/home_guest/runtime', 'universal/home_guest/calico/source/nds',
    'universal/home_guest/calico/source/system', 'universal/home_guest/calico/guest',
    'universal/source/tilepage', ARM9 + '/source/pages',      # the pages of wide tiles: in Home too (WIDE_TILES=1)
}
NOT_GUEST_DIRS = {
    'universal/source/flashcard': 'flashcard I/O (HOME_GUEST_NO_FLASHCARD filters it out)',
    ARM9 + '/start-picture/porch': 'the scene of the start (START_PICTURE; its SOURCES line stands in the Makefile\'s ifneq ($(HOME_GUEST),1))',
    ARM9 + '/source/porchlight': 'the updates (PORCH_UPDATES; its SOURCES line stands in the Makefile\'s ifneq ($(HOME_GUEST),1))',
    ARM9 + '/source/stage0': 'the Stage 0c frame probe (STAGE0_FRAMEPROBE builds only)',
}
# Header folders a guest build includes (the Makefile's INCLUDES), scanned with
# their subfolders (guest sources include them). `source` is a
# guest source folder, scanned with its headers. sdmmc/arm9/include is named by
# INCLUDES but does not exist; sdmmc/arm7/include is named too, and my_sd.c
# includes my_sdmmc_async.h from it.
HEADER_DIRS = [
    ARM9 + '/include', 'universal/include', 'universal/arm9/include', 'universal/sdmmc/arm9/include',
    'universal/sdmmc/arm7/include', 'universal/home_guest/include',
]
# The objects the guest build filters out of OFILES (its two filter-out lists).
EXCLUDED_OBJECTS = {
    'my_dldi.o', 'dldi_internal.o', 'nds_loader_arm9.o', 'nds_bootstrap_loader.o',
    'my_gurumeditation.o', 'my_rumble.o', 'reset_compat.o', 'DSpicoLauncher.o',
    'navNoMemory.o',     # the menu's out-of-memory stop: its whole text is #ifndef HOME_GUEST
}
# Objects only ONE of the two guest builds leaves out (the arm9 Makefile's ifeq ($(HOME_GUEST_HW),1) pair):
# the hardware guest has no painter, the painted guest no hardware visit. The other build links each of
# them, so they are scanned like any guest source.
VARIANT_OBJECTS = {
    'hgGl2d.o', 'hgCompose.o', 'hgVideo.o', 'guestVideoStubs.o',     # not in a hardware guest
    'hgCopy.o', 'hgHwVisit.o',                                       # not in a painted guest
}
UNIT_EXT = ('.c', '.cpp', '.s', '.S')
HEADER_EXT = ('.h', '.hpp', '.inl', '.inc')

FORBIDDEN = [
    (0x02000000, 0x03000000, 'main RAM (the paused game, the top 16 KiB)'),
    (0x03000000, 0x04000000, 'shared and ARM7 WRAM'),
    (0x08000000, 0x0B000000, 'the GBA slot'),
    (0x0C000000, 0x0D000000, 'the main RAM uncached mirror'),
]


def forbidden(v):
    for lo, hi, name in FORBIDDEN:
        if lo <= v < hi:
            return name
    return None


def has_copy(v):
    """The words hgRelocateFixed() folds to a field of __hg_fixed."""
    return (0x02000400 <= v < 0x02000500 or 0x02FFFC80 <= v < 0x02FFFCF0
            or v in (0x02003000, 0x02FFE1A0, 0x02FFFDF0))


# Macros whose value a guest build fixes (the Makefile's -D flags), and those it
# never defines. Every other name is unknown: both branches are scanned.
DEFINED = {'HOME_GUEST': 1, 'HOME_GUEST_NO_FLASHCARD': 1,
           'HOME_GUEST_ASSETS_ON_STORAGE': 1, 'CALICO_GUEST_MODE': 1, 'ARM9': 1}
UNDEFINED = {'ARM7', 'STAGE0_FRAMEPROBE', 'HG_HOST_TEST', 'HG_HEAP_HOST_TEST', 'HG_HELLO_STRAY'}
UNDEFINED_PREFIXES = ('HG_HELLO_CONTROL_',)

# Constants in a forbidden window that are not fixed addresses a guest uses:
# (repo-relative file, value, reason[, names]). A value is one int, a (low, high)
# inclusive range or a list of ints. Every entry must still match something, so
# the list cannot go stale. names: identifiers the allowed constant hides behind
# (a macro, an enum, an inline function); no other guest-built file may use them,
# so the address cannot reach guest code through the name either; a fifth item lists the files that may.
S = ARM9 + '/source/'
CRC32_HITS = [0x09B64C2B, 0x086D3D2D, 0x03B6E20C, 0x0A00AE27, 0x026D930A, 0x0CB61B38]
SOURCE_ALLOW = [
    ('universal/source/tilepage/tileLook.cpp', [0x03E003E0, 0x02E002E0], 'the green parts of two colours of 15 bits, and what is added to find the light ones: no addresses'),
    (S + 'navBurstDraw.h', 0x03E07C1F, 'two colours of 15 bits mixed in one word: the mask of their parts, no address'),
    (S + 'navPrintRow.h', 0x03E07C1F, 'two colours of 15 bits mixed in one word: the mask of their parts, no address'),
    ('romsel_dsimenutheme/arm9/include/waitscene.h', [0x02001000],
     'WAIT_BLOCK, what is left for the program that starts: in Home only homeStartGo.cpp writes it, once the paused '
     'game is given up (see there)', ['WAIT_BLOCK'], [S + 'homeGuest/homeStartGo.cpp']),
    # A start that Home makes itself after a Close: the supervisor calls homeStartGo() once the ARM7 has let go of the game, and Home never
    # comes back from there. guest_image_check.py holds the finished program to the same: this one object file only.
    (S + 'homeGuest/homeStartGo.cpp', [0x02000000, 0x02000400, 0x02FFFDFC, 0x02FFFE04, 0x02FFFE24, 0x02FFFFFC],
     'the hand-over after a Close: the start of the memory and the words both processors start by, as in runNds(); '
     'nothing of a paused game is left to be spared'),
    (S + 'launchVoice.h', [0x02F98000, 0x02FF4000],
     'RoomFrom and RoomTo, the memory the boot helper leaves alone for the launch voice: in Home only homeStartGo.cpp uses it, at that '
     'same hand-over; sound.cpp uses it in the menu alone (launchStays, launchAlone: not in a guest build)',
     ['RoomFrom', 'RoomTo'], [S + 'homeGuest/homeStartGo.cpp', S + 'sound.cpp']),
    (ARM9 + '/include/home_switch.h', [0x02002000, 0x02FFFE34],
     "HOME_START_AT and HOME_SWITCH_GO_AT, the settings and the ARM7's start word of that same hand-over",
     ['HOME_START_AT', 'HOME_SWITCH_GO_AT'], [S + 'homeGuest/homeStartGo.cpp']),
    ('universal/home_guest/include/homeGuestAbi.h', 0x02001000,
     "HGA_CLOSED_BASE, where the closed game's first memory begins once HGA_BOOT_OPENED is set; homeMenuClosedRoom() alone asks "
     "for it, to compare it with the piece the loader itself has lent", ['HGA_CLOSED_BASE'], [S + 'homeGuest/menuHome.cpp']),
    (ARM9 + '/include/home_next.h', 0x02000000,
     "homeNextAsked(), the word a restart leaves there: #ifdef HOME_NEXT_TAKES, which only the loader defines; no guest-built file does"),
    # The relocation itself and the ABI's memory map.
    (FIXED_H, (0x02000400, 0x02000500),
     'hgRelocateFixed() maps the DSi user settings (0x02000400-0x020004FF, end bound 0x02000500) to its copy; '
     'part 2 compiles it and checks every word and both edges'),
    (FIXED_H, (0x02FFFC80, 0x02FFFCF0),
     'hgRelocateFixed() maps PersonalData (0x02FFFC80-0x02FFFCEF, end bound 0x02FFFCF0) to its copy; part 2 checks it'),
    (FIXED_H, [0x02003000, 0x02FFE1A0, 0x02FFFDF0],
     'hgRelocateFixed() maps the three single words with a copy; part 2 checks each'),
    ('universal/home_guest/include/homeGuestAbi.h', (0x02400000, 0x02FFC000),
     "the ABI's memory map (HGA_* constants, the supervisor's published header): the arena, lent_lo, lent_hi, "
     'the reserve; the runtime checks the boot block against them, it never uses them as fixed addresses'),
    ('universal/home_guest/runtime/hgAbiAsm.h', [0x02800000, 0x02B00000],
     "hgEntry.s's copies of HGA_GUEST_BASE and HGA_LENT_HI_BASE (the assembler cannot include homeGuestAbi.h); "
     'hgStartup.c asserts they equal the ABI'),
    ('universal/home_guest/runtime/hgStartup.c', 0x0C000000,
     "the lower bound of the uncached alias the boot block's keysAddress must lie in (a check, not an access)"),
    # Constants that are values, not addresses.
    # Headers whose fixed addresses only code a guest never builds uses.
    ('universal/include/common/sdMailbox.h', 0x02FFFA00,
     "SDMB_ARM7_BASE, the menu's own ARM7 SD mailbox; only ARM7 sources use it (a guest's sharedAddr is "
     'HG_GUEST_VALUE(0x02FFFA00, 0) and my_sdio_Startup skips: ABI 2.0 has no SD service)',
     ['SDMB_ARM7_BASE', 'SDMB_ARM7_WORD']),
    ('universal/include/common/my_rumble.h', [0x08000000, 0x080000C4, 0x080000C6],
     "the GBA-slot rumble pak's registers; only my_rumble.c uses them, and a guest never links my_rumble.o "
     '(filtered out; guestOff.cpp stands in)', ['RUMBLE_PAK', 'WARIOWARE_PAK', 'WARIOWARE_ENABLE']),
    ('universal/include/exptools.h', 0x08000000,
     "CExpansion's FlashBase, the GBA-slot flash; only exptools.cpp uses it, in universal/source/flashcard, "
     'which a guest never builds (HOME_GUEST_NO_FLASHCARD)', ['FlashBase']),
    ('universal/include/common/arm7Checkpoint.h', (0x02FF9000, 0x02FF9458),
     "the ARM7 checkpoint and probe rings; an ARM7-only header (arm7/source/main.c, sdmmc/arm7/source/my_sdmmc.c) "
     'that no guest-built source includes',
     ['ARM7_CHECKPOINT_RING_ADDR', 'ARM7_CHECKPOINT_RING', 'arm7CheckpointInit', 'arm7Checkpoint']),
    (ARM9 + '/include/home_switch.h', 0x02000100,
     "HOME_SWITCH_HANDOFF, where Home's loader leaves a confirmed Switch for the menu's next cold start (a byte copy "
     "of nds-bootstrap's header); guest code meets it only as HomeSwitch::RecordOffset (0x100, an offset), and the "
     'one read of the reboot area, homeSwitchCapture(), is #ifndef HOME_GUEST'),
    (S + 'homeSwitchRules.h', 0x02000000,
     "HomeSwitch::RebootAreaBase, the reboot area's base; its only use is homeSwitchCapture()'s take(), which is "
     '#ifndef HOME_GUEST (a guest is entered by the supervisor, never cold-started by the loader)',
     ['RebootAreaBase']),
    ('universal/arm9/source/swiSoftReset.s', [0x02FFFE24, 0x02478000],
     "the soft reset's jump through the ARM9 entry word, and VOICE_AT, where it lays the start's sound; its callers are the menu's own .nds loaders, which a "
     'guest filters out, and the last step of the hand-over after a Close (homeStartGo.cpp)'),
    (ARM9 + '/include/start_picture.h', [0x02000004, 0x02000200],
     "the mark boot.nds leaves for the menu's start; only startPicture.cpp reads it, in START_PICTURE builds, and the "
     "Makefile never sets that for a guest", ['START_PICTURE_MARK', 'startPictureMarked']),
    (ARM9 + '/include/voice.h', 0x02478000,
     "VOICE_AT, where the menu lays the sound of a game's start as it leaves; in Home gameWait.cpp only tells the scene's player the number, "
     'and swiSoftReset.s writes there in the hand-over after a Close', ['VOICE_AT'], [S + 'gameWait.cpp']),
    ('universal/include/common/crashRecord.h', 0x02FAF000,
     "CRASH_RECORD_RAM_ADDR, the menu's crash-record slot in DSi-mode main RAM. A guest never arms the record "
     '(crashRecordArm(), navCrashRecord.cpp: "the guest\'s memory is the paused game\'s: keep nothing"), so every '
     'use of the slot is dead there and the guest link keeps no word of it (image check 3 fails the build if it '
     'is ever kept: the address lies in lent_hi, hardcoded)'),
    # Values, bounds and arithmetic that only look like addresses.
    (S + 'saveSizes.h', 0x02008010, 'a kind of save and a bit for each country (tools/pack-save-sizes.py), not an address'),
    ('universal/include/common/crashRecord.h', [0x02000000, 0x03000000],
     "crashRecordStackReadable(): the bounds of main RAM a crashed stack pointer is compared with before the menu's "
     'crash handler reads the stack; comparisons, not accesses, and the handler is never installed in a guest'),
    ('universal/include/common/homeCard.h', 0x03E07C1F, 'BGR555 lane mask for separated-channel blending (HC_SPREAD_MASK), not an address'),
    (S + 'gameCaseBackdrop.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'gameCaseRaster.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'previewMotion.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'graphics/ThemeTextures.cpp', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'gameCaseInteriorRaster.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'navEnding.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'navPoof.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'navPull.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'navObjectMotion.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'stageCompose.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'caseBody.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'caseInside.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'caseInside.h', 0x02004010, 'half a step in each channel of the separated blend (rounding), not an address'),
    (S + 'caseOpen.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'caseOpen.h', [0x03E0F81F, 0x02004010, 0x02008010],
     "the other three colours' mask, and half a step in each channel of the blend (rounding), not addresses"),
    (S + 'casePlain.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'caseStage.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'graphics/launchCard.cpp', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'graphics/launchCard.cpp', [0x03E0F81F, 0x02004010, 0x02008010],
     "the other three colours' mask, and half a step in each channel of the blend (rounding), not addresses"),
    (S + 'stageBands.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'stageEdges.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'stageEdges.h', 0x02004010, 'half a step in each channel of the separated blend (rounding), not an address'),
    (S + 'stageShadow.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'stageTurnLight.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'stageUnder.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'gameCaseRaster.h', [0x02004010, 0x03E00000], 'half a step in each channel (rounding) and the mask of the upper green, not addresses'),
    (S + 'stageCompose.h', 0x03E00000, 'the mask of the upper green of two dots, not an address'),
    (S + 'folderPopDraw.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'folderPopDraw.h', [0x0A020800, 0x09010B03], "four steps each of the shade's 4x4 dither, a byte a step, not addresses"),
    (S + 'folderPopPaint.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'folderPopPaint.h', 0x02004010, 'half a step in each channel of the separated blend (rounding), not an address'),
    (S + 'folderTossCopy.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'quickSwapCard.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'quickSwapCards.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    (S + 'quickSwapCover.h', 0x03E07C1F, 'RGB555 lane mask for separated-channel blending, not an address'),
    # Games that wait (quick swap). Home asks the supervisor for all of it (hgSdHop) and reaches none of this memory itself.
    ('universal/include/common/home_hop.h',
     [0x02000000, 0x02400000, 0x02410000, 0x02411000, 0x02412000, 0x02476000, 0x02477000, 0x02478000, 0x02480000, 0x027C0000, 0x02A13000,
      0x02AE0000, 0x02AE8648, 0x02FFC000, 0x03700000, 0x037C0000, 0x037EFFD0],
     "the loader's own map of where a hop keeps what (the file is the loader's, the same in both trees); Home takes only the requests, the "
     'rows and the sizes from it',
     ['HOP_BOX_AT', 'HOP_AHEAD_AT', 'HOP_AHEAD_END', 'HOP_AHEAD_FROM', 'HOP_SPARE_AT', 'HOP_REC_AT', 'HOP_A7_AT', 'HOP_A7_FROM', 'HOP_TCM_AT',
      'HOP_WRAM_AT', 'HOP_WRAM_FROM', 'HOP_SOUND_KEEP', 'HOP_SOUND_KEEP_END', 'HOP_GX_AT', 'HOP_CODE_AT', 'HOP_CODE_WORD', 'HOP_OVER_RECORD',
      'HOP_PARTS', 'HOP_STORE_AT']),
    ('universal/include/common/hoprule.h', 0x030004BB, 'the multiplier of the seal over a waiting game (stamp()), not an address'),
    (S + 'graphics/lowerPicture.h', [0x02000000, 0x02A13000, 0x02AB7400, 0x02AB7C00, 0x02AB8000, 0x02AE0000, 0x02AFE000],
     "where a waiting game had things in memory: LowerMemory::read() turns each into a place in that game's file on the card, none is ever "
     'followed; and only homeWaits.cpp includes it, all of which is #ifndef HOME_GUEST', ['LowerMemory', 'LowerPicture']),
    (S + 'gameCaseInteriorRaster.h', 0x021AD33C,
     "GC_REGION's note of where the depth buffer sat in a measured frame (the host cost model); every build of "
     'the menu defines GC_REGION as ((void)0), so the value never reaches code'),
    (S + 'cardRun.cpp', 0x03D09000, '64,000,000 (decimal): the microseconds-per-tick scale in cardRunTicksToUs'),
    (S + 'crc.c', CRC32_HITS, 'CRC-32 table entries, not addresses'),
    ('universal/source/lodepng/lodepng.cpp', CRC32_HITS, "lodepng's CRC-32 table entries (decimal), not addresses"),
    (S + 'iconTitle.cpp', [0x02000000, 0x03000000],
     "the bounds a game header's ARM9 load and start addresses are checked against (navApplyRomFacts), not accesses"),
    (S + 'iconTitle.cpp', 0x037F0000, "the bound a game header's ARM7 addresses are compared with, not an access"),
    (S + 'iconTitle.cpp', 0x02E80000, "a game header's ARM7i load address the donor-ROM rule compares with, not an access"),
    (S + 'iconTitle.cpp', 0x080037C0, "a DSi header's ARM7 MBK6 value the donor-ROM rule compares with, not an address"),
    (S + 'perGameSettings.cpp', 0x080037C0, "the same value, compared for the donor-ROM row"),
    (S + 'perGameSettings.cpp', [0x02000000, 0x03000000], "the numbers of Nintendo's SDK 2.0 and 3.0, compared with the game's own; not addresses"),
    (S + 'iconTitle.cpp', 0x02000800, "a file offset for the BIG titles' early code (getGameInfo), not an address"),
    (S + 'navCatalogue.cpp', 0x02000000,
     "the ARM9 load and start address a valid catalogued game's facts are rebuilt with (a value, not an access)"),
    (S + 'module_params.cpp', 0x03000000, 'the bound a module-parameter word read from the file is compared with'),
    (S + 'ndsheaderbanner.cpp', 0x037F8000, "the bound a game's ARM7 load address is compared with (getSDKVersion)"),
]


def allow_matches(val, v):
    """A SOURCE_ALLOW value: one int, a (low, high) inclusive range, or a list of ints."""
    if isinstance(val, tuple):
        return val[0] <= v <= val[1]
    if isinstance(val, list):
        return v in val
    return v == val


def allow_text(val):
    if isinstance(val, tuple):
        return '0x%08X-0x%08X' % val
    if isinstance(val, list):
        return ' '.join('0x%08X' % x for x in val)
    return '0x%08X' % val


DIGIT_SEPARATOR = re.compile(r"\b[0-9][0-9A-Za-z_']*$")   # 0x0200'0000: the ' is not a character literal


def strip_code(text, asm):
    """Comments, strings and character literals blanked (newlines kept, so
    offsets and line numbers stay). Assembly also drops `@` comments."""
    out = list(text)
    i, n = 0, len(text)

    def blank(a, b):
        for k in range(a, b):
            if out[k] != '\n':
                out[k] = ' '
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            j = n if j < 0 else j
            # a line comment continues over a backslash-newline
            while j < n and j > 0 and text[j - 1] == '\\':
                k = text.find('\n', j + 1)
                j = n if k < 0 else k
            blank(i, j)
            i = j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            blank(i, j)
            i = j
        elif asm and c == '@':
            j = text.find('\n', i)
            j = n if j < 0 else j
            blank(i, j)
            i = j
        elif c == '"' or (c == "'" and not DIGIT_SEPARATOR.search(text, max(0, i - 24), i)):
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            j = min(n, j + 1)
            blank(i, j)
            i = j
        else:
            i += 1
    return ''.join(out)


# --- #if expressions, three-valued: an int, or None for unknown -------------
TOK = re.compile(r'\s*(?:(?P<num>0[xX][0-9a-fA-F]+|\d+)[uUlL]*|(?P<id>[A-Za-z_]\w*)|'
                 r'(?P<op>&&|\|\||==|!=|<=|>=|<<|>>|[-+*/%<>!~&|^?:(),]))')


class Unknown(Exception):
    pass


def eval_if(expr):
    """The value of a #if expression under DEFINED/UNDEFINED, or None when it
    depends on anything else."""
    toks = []
    pos = 0
    expr = expr.strip()
    while pos < len(expr):
        m = TOK.match(expr, pos)
        if not m or m.end() == pos:
            if expr[pos:].strip() == '':
                break
            return None
        pos = m.end()
        if m.group('num'):
            toks.append(('n', int(m.group('num'), 0)))
        elif m.group('id'):
            toks.append(('i', m.group('id')))
        else:
            toks.append(('o', m.group('op')))
    toks.append(('e', None))
    p = [0]

    def peek():
        return toks[p[0]]

    def take():
        t = toks[p[0]]
        p[0] += 1
        return t

    def ident_value(name):
        if name in DEFINED:
            return DEFINED[name]
        if name in UNDEFINED or name.startswith(UNDEFINED_PREFIXES):
            return 0
        return None

    def primary():
        k, v = take()
        if k == 'n':
            return v
        if k == 'o' and v == '(':
            r = cond()
            if take() != ('o', ')'):
                raise Unknown()
            return r
        if k == 'o' and v in ('!', '~', '-', '+'):
            r = primary()
            if r is None:
                return None
            return {'!': int(not r), '~': ~r, '-': -r, '+': r}[v]
        if k == 'i' and v == 'defined':
            paren = peek() == ('o', '(')
            if paren:
                take()
            k2, name = take()
            if k2 != 'i':
                raise Unknown()
            if paren and take() != ('o', ')'):
                raise Unknown()
            if name in DEFINED:
                return 1
            if name in UNDEFINED or name.startswith(UNDEFINED_PREFIXES):
                return 0
            return None
        if k == 'i':
            if peek() == ('o', '('):
                raise Unknown()          # a function-like macro (__has_include, ...)
            return ident_value(v)
        raise Unknown()

    BIN = [('||',), ('&&',), ('|',), ('^',), ('&',), ('==', '!='), ('<', '>', '<=', '>='), ('<<', '>>'),
           ('+', '-'), ('*', '/', '%')]

    def binary(level):
        if level == len(BIN):
            return primary()
        a = binary(level + 1)
        while peek()[0] == 'o' and peek()[1] in BIN[level]:
            op = take()[1]
            b = binary(level + 1)
            if op == '&&':
                a = 0 if (a == 0 or b == 0) else (None if a is None or b is None else 1)
            elif op == '||':
                a = 1 if ((a not in (None, 0)) or (b not in (None, 0))) else (None if a is None or b is None else 0)
            elif a is None or b is None:
                a = None
            elif op in ('/', '%') and b == 0:
                raise Unknown()
            else:
                a = {'|': a | b, '^': a ^ b, '&': a & b, '==': int(a == b), '!=': int(a != b), '<': int(a < b),
                     '>': int(a > b), '<=': int(a <= b), '>=': int(a >= b), '<<': a << b, '>>': a >> b,
                     '+': a + b, '-': a - b, '*': a * b, '/': int(a / b), '%': a % b}[op]
        return a

    def cond():
        c = binary(0)
        if peek() == ('o', '?'):
            take()
            a = cond()
            if take() != ('o', ':'):
                raise Unknown()
            b = cond()
            if c is None:
                return a if a == b else None
            return a if c else b
        return c

    try:
        r = cond()
        if peek()[0] != 'e':
            return None
        return r
    except (Unknown, IndexError):
        return None


DIRECTIVE = re.compile(r'^[ \t]*#[ \t]*(\w+)(.*)$')


def active_text(clean):
    """Blank what a guest build does not compile (a region whose condition is
    false for a guest) and every directive line but #define. Returns the text
    and a list of problems (unbalanced #if)."""
    lines = clean.split('\n')
    out = []
    stack = []        # (region value True/False/None, taken: 'no'|'maybe'|'yes', parent live)
    live = True       # False once any enclosing region is definitely off
    problems = []
    i = 0
    while i < len(lines):
        line = lines[i]
        # join continuation lines for directives
        m = DIRECTIVE.match(line)
        if not m:
            out.append(line if live else re.sub(r'[^\n]', ' ', line))
            i += 1
            continue
        full, count = line, 1
        while full.endswith('\\') and i + count < len(lines):
            full = full[:-1] + ' ' + lines[i + count]
            count += 1
        m = DIRECTIVE.match(full)
        name, rest = m.group(1), m.group(2)
        keep_define = name == 'define' and live
        if name in ('if', 'ifdef', 'ifndef'):
            if name == 'if':
                v = eval_if(rest)
            else:
                ident = rest.strip().split()[0] if rest.strip() else ''
                if ident in DEFINED:
                    d = 1
                elif ident in UNDEFINED or ident.startswith(UNDEFINED_PREFIXES):
                    d = 0
                else:
                    d = None
                v = d if name == 'ifdef' else (None if d is None else int(not d))
            val = None if v is None else bool(v)
            taken = 'yes' if val is True else ('maybe' if val is None else 'no')
            stack.append([val, taken, live])
            live = live and val is not False
        elif name in ('elif', 'else'):
            if not stack:
                problems.append('line %d: #%s without #if' % (i + 1, name))
            else:
                top = stack[-1]
                v = eval_if(rest) if name == 'elif' else 1
                v = None if v is None else bool(v)
                if top[1] == 'yes':
                    val = False
                elif top[1] == 'maybe':
                    val = False if v is False else None
                else:
                    val = v
                if top[1] != 'yes':
                    if v is True:
                        top[1] = 'yes' if top[1] == 'no' else 'yes'
                    elif v is None:
                        top[1] = 'maybe'
                top[0] = val
                live = top[2] and val is not False
        elif name == 'endif':
            if not stack:
                problems.append('line %d: #endif without #if' % (i + 1))
            else:
                live = stack.pop()[2]
        for k in range(count):
            src = lines[i + k]
            out.append(src if keep_define else re.sub(r'[^\n]', ' ', src))
        i += count
    if stack:
        problems.append('%d #if block(s) never closed' % len(stack))
    return '\n'.join(out), problems


PPNUM = re.compile(r"(?<![\w.$])\.?[0-9](?:[eEpP][+-]|[0-9A-Za-z_.'])*")
HEX, BIN, OCT, DEC = (re.compile(r'0[xX][0-9a-fA-F]+'), re.compile(r'0[bB][01]+'), re.compile(r'0[0-7]*'),
                      re.compile(r'[1-9][0-9]*'))
SUFFIX = re.compile(r'[uUlL]+$')


def constants(text):
    """(offset, value) for every integer constant in the text that can reach
    0x02000000 (shorter spellings cannot: 0x2000000 and 33554432 are the
    shortest)."""
    for m in PPNUM.finditer(text):
        s = m.group(0)
        if len(s) < 8 or '.' in s:
            continue
        core = SUFFIX.sub('', s.replace("'", ''))
        if HEX.fullmatch(core):
            v = int(core, 16)
        elif BIN.fullmatch(core):
            v = int(core[2:], 2)
        elif OCT.fullmatch(core):
            v = int(core, 8)
        elif DEC.fullmatch(core):
            v = int(core)
        else:
            continue                # a float (1e9) or not a number at all
        yield m.start(), v


def balanced(text, open_at):
    """The index just past the ')' matching text[open_at] == '(' (or len)."""
    depth = 0
    for k in range(open_at, len(text)):
        c = text[k]
        if c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return k + 1
    return len(text)


def top_level_commas(text, a, b):
    depth, out = 0, []
    for k in range(a, b):
        c = text[k]
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
        elif c == ',' and depth == 0:
            out.append(k)
    return out


FORM = re.compile(r'\b(HG_RELOC|HG_GUEST_VALUE|HG_NOT_IN_GUEST)\s*\(')
SKIP_FORM = re.compile(r'\s*(HG_GUEST_UNREACHABLE\s*\(\s*\)|HG_GUEST_SKIP\s*\(\s*\)|HG_GUEST_SKIP_RETURN\s*\()')


def form_spans(text):
    """(start, end, kind) of the argument text each HG_* form covers."""
    spans = []
    for m in FORM.finditer(text):
        a = m.end() - 1
        b = balanced(text, a)
        kind = m.group(1)
        if kind == 'HG_GUEST_VALUE':
            commas = top_level_commas(text, a + 1, b - 1)
            first_end = commas[0] if commas else b - 1
            spans.append((a + 1, first_end, 'HG_GUEST_VALUE first argument'))
            spans.append((first_end, b, 'HG_GUEST_VALUE second argument'))
        else:
            spans.append((a + 1, b - 1, kind))
    return spans


def brace_pairs(text):
    """{open offset: close offset} for the text's braces, and whether they balance."""
    pairs, stack, ok = {}, [], True
    for m in re.finditer(r'[{}]', text):
        k, c = m.start(), m.group(0)
        if c == '{':
            stack.append(k)
        elif c == '}':
            if not stack:
                ok = False
                continue
            pairs[stack.pop()] = k
    return pairs, ok and not stack


def skip_blocks(text, pairs):
    """(after the form, block end) for every brace block whose first statement is
    HG_GUEST_UNREACHABLE(), HG_GUEST_SKIP() or HG_GUEST_SKIP_RETURN(v)."""
    blocks = []
    for a, b in pairs.items():
        m = SKIP_FORM.match(text, a + 1)
        if not m:
            continue
        end = m.end()
        if m.group(1).startswith('HG_GUEST_SKIP_RETURN'):
            end = balanced(text, m.end() - 1)
        semi = re.match(r'\s*;', text[end:])
        if not semi:
            continue
        blocks.append((end + semi.end(), b))
    return blocks


GUEST_FALSE = {'false', '0', '0u', '0U', 'NULL', 'nullptr'}


def dead_if_blocks(text, pairs):
    """(block start, block end) for every `if (HG_GUEST_VALUE(e, false)) { ... }`:
    the whole condition is one HG_GUEST_VALUE whose guest answer is false or 0,
    so a guest never runs the braced body (its else, if any, is not included)."""
    blocks = []
    for m in re.finditer(r'\bif\s*\(', text):
        a = m.end() - 1
        b = balanced(text, a)
        g = re.match(r'\s*HG_GUEST_VALUE\s*\(', text[a + 1:b - 1])
        if not g:
            continue
        ga = a + 1 + g.end() - 1
        gb = balanced(text, ga)
        if text[gb:b - 1].strip():
            continue                   # more than the one form in the condition
        commas = top_level_commas(text, ga + 1, gb - 1)
        if len(commas) != 1 or text[commas[0] + 1:gb - 1].strip() not in GUEST_FALSE:
            continue
        body = re.match(r'\s*\{', text[b:])
        if not body:
            continue
        open_at = b + body.end() - 1
        if open_at in pairs:
            blocks.append((open_at, pairs[open_at]))
    return blocks


_SCAN_CACHE = {}
_NAMES_CACHE = {}


def identifiers(text):
    """The SOURCE_ALLOW names this (active) text uses."""
    names = sorted({n for _, _, _, *ns in SOURCE_ALLOW for n in (ns[0] if ns else [])}, key=len, reverse=True)
    key = (tuple(names), text)
    if key not in _NAMES_CACHE:
        rx = re.compile(r'\b(%s)\b' % '|'.join(map(re.escape, names))) if names else None
        _NAMES_CACHE[key] = set(rx.findall(text)) if rx else set()
    return _NAMES_CACHE[key]


def scan_file(path, raw):
    """One file on its own: (active text, failures, [(where, value, verdict)],
    HG_RELOC words). verdict names the form that covers the constant, or is
    'SOURCE_ALLOW?' when only SOURCE_ALLOW can. Cached by content, so a control
    that changes one file rescans only that file."""
    key = (path, raw)
    if key in _SCAN_CACHE:
        return _SCAN_CACHE[key]
    asm = path.endswith(('.s', '.S'))
    clean = strip_code(raw, asm)
    text, probs = active_text(clean)
    fails = ['%s: %s' % (path, p) for p in probs]
    spans = form_spans(text)
    pairs, braces_ok = brace_pairs(text)
    blocks = skip_blocks(text, pairs)
    dead = dead_if_blocks(text, pairs)
    line_starts = [0] + [m.end() for m in re.finditer(r'\n', text)]
    hits, relocs = [], set()
    for off, v in constants(text):
        w = forbidden(v)
        covering = [sp for sp in spans if sp[0] <= off < sp[1]]
        if any(k == 'HG_RELOC' for _, _, k in covering):
            relocs.add(v)
        if w is None:
            continue
        where = '%s:%d 0x%08X (%s)' % (path, bisect.bisect_right(line_starts, off), v, w)
        # A form a guest does not compile at all covers everything inside it;
        # otherwise the innermost of HG_RELOC and HG_GUEST_VALUE's second
        # argument decides (HG_RELOC inside the guest's value is still a copy).
        outer = [k for _, _, k in covering if k in ('HG_NOT_IN_GUEST', 'HG_GUEST_VALUE first argument')]
        if outer:
            hits.append((where, v, outer[0]))
            continue
        if covering:
            inner = min(covering, key=lambda sp: sp[1] - sp[0])[2]
            if inner == 'HG_GUEST_VALUE second argument':
                fails.append('%s: in HG_GUEST_VALUE\'s second argument, the value a guest uses' % where)
            elif has_copy(v):
                hits.append((where, v, 'HG_RELOC'))
            else:
                fails.append('%s: HG_RELOC of a word with no copy (it would leave Home at run time)' % where)
            continue
        in_skip = any(a <= off < b for a, b in blocks)
        if in_skip or any(a <= off < b for a, b in dead):
            if not braces_ok:
                fails.append('%s: in a block a guest skips, but the braces in this file do not balance '
                             'under the guest conditions, so the block cannot be told' % where)
            else:
                hits.append((where, v, 'after a skip form' if in_skip else 'in if (HG_GUEST_VALUE(e, false))'))
            continue
        hits.append((where, v, 'SOURCE_ALLOW?'))
    # what the guest conditions removed, for the record
    for off, v in constants(clean):
        if forbidden(v) is not None and not text[off:off + 1].strip():
            hits.append(('', v, 'guest-inactive #if region or directive'))
    result = (text, fails, hits, relocs)
    _SCAN_CACHE[key] = result
    return result


def parse_makefile(text):
    """(SOURCES folder tokens, INCLUDES folder tokens, OFILES filter-out objects,
    problems), folders made repo-relative."""
    subst = {'$(UNIVERSAL)': '../../universal', '$(HG_DIR)': '../../universal/home_guest'}
    out = {'SOURCES': [], 'INCLUDES': []}
    problems = []
    objs = []
    logical, ln0, cur = [], 1, ''
    for ln, line in enumerate(text.split('\n'), 1):     # join backslash-continued lines
        if not cur:
            ln0 = ln
        if line.endswith('\\'):
            cur += line[:-1] + ' '
            continue
        logical.append((ln0, cur + line))
        cur = ''
    for ln, line in logical:
        line = line.split('#', 1)[0]
        m = re.match(r'^\s*(SOURCES|INCLUDES)\s*(?::=|\+=|=)(.*)$', line)
        if m:
            rhs = m.group(2).replace('$(%s)' % m.group(1), ' ')
            for k, v in subst.items():
                rhs = rhs.replace(k, v)
            rhs = re.sub(r'\$\(if \$\(\w+\),([^,()]*),([^,()]*)\)', r' \1 \2 ', rhs)     # $(if $(SWITCH),a,b): both are looked at
            rhs = re.sub(r'\$\(filter-out\s', ' ', rhs).replace(',', ' ')
            for tok in rhs.split():
                tok = tok.strip(')') if tok.endswith(')') and not tok.startswith('$(') else tok
                for k, v in subst.items():
                    tok = tok.replace(k, v)
                if not tok:
                    continue
                if '$(' in tok:
                    problems.append('Makefile line %d: %s names %s, which this test cannot resolve' % (ln, m.group(1), tok))
                    continue
                rel = os.path.normpath(os.path.join(ARM9, tok))
                out[m.group(1)].append((ln, rel))
        m = re.match(r'^\s*export\s+OFILES\s*:=\s*\$\(filter-out\s+([^,]*),\s*\$\(OFILES\)\)\s*$', line)
        if m:
            objs.extend(m.group(1).split())
    return out['SOURCES'], out['INCLUDES'], objs, problems


def scan_tree(files, makefile_text):
    """files: repo-relative path -> text (the whole tree, or a copy). Returns
    (failures, allowed hits, HG_RELOC words, file count)."""
    fails = []
    sources, includes, objs, problems = parse_makefile(makefile_text)
    fails += problems
    for ln, d in sources:
        if d not in GUEST_DIRS and d not in NOT_GUEST_DIRS:
            fails.append('Makefile line %d: SOURCES folder %s is neither a guest folder nor excluded; '
                         'classify it in home_guest_fixed_test.py' % (ln, d))
    for ln, d in includes:
        if d not in HEADER_DIRS and d not in GUEST_DIRS:
            fails.append('Makefile line %d: INCLUDES folder %s is not scanned; add it to HEADER_DIRS' % (ln, d))
    expected = EXCLUDED_OBJECTS | VARIANT_OBJECTS
    if set(objs) != expected:
        fails.append('the guest build filters out %s, the test expects %s (added: %s, dropped: %s)' % (
            ' '.join(sorted(objs)), ' '.join(sorted(expected)),
            ' '.join(sorted(set(objs) - expected)) or '-',
            ' '.join(sorted(expected - set(objs))) or '-'))
    excluded_stems = {o[:-2] for o in objs if o not in VARIANT_OBJECTS}

    scan = []
    for path in sorted(files):
        d = os.path.dirname(path)
        if d in GUEST_DIRS and path.endswith(UNIT_EXT + HEADER_EXT):
            if path.endswith(UNIT_EXT) and os.path.splitext(os.path.basename(path))[0] in excluded_stems:
                continue
            scan.append(path)
        elif any(path.startswith(h + '/') for h in HEADER_DIRS) and path.endswith(HEADER_EXT):
            scan.append(path)
    scan = sorted(set(scan))

    allow_used = [0] * len(SOURCE_ALLOW)
    allowed_hits, reloc_words, names_used = [], set(), {}
    counts = collections.Counter()
    for path in scan:
        text, file_fails, hits, relocs = scan_file(path, files[path])
        names_used[path] = identifiers(text)
        fails += file_fails
        reloc_words |= relocs
        for where, v, verdict in hits:
            if verdict != 'SOURCE_ALLOW?':
                counts[verdict] += 1
                continue
            reason = None
            for k, (f, val, why, *_) in enumerate(SOURCE_ALLOW):
                if f == path and allow_matches(val, v):
                    allow_used[k] += 1
                    reason = why
                    break
            if reason:
                allowed_hits.append((where, reason))
                counts['SOURCE_ALLOW'] += 1
                continue
            fails.append('%s: a fixed address outside the HG_* forms' % where)
    for f, val, why, *names in SOURCE_ALLOW:
        may = {f, *(names[1] if len(names) > 1 else [])}
        for name in (names[0] if names else []):
            for other, used in names_used.items():
                if other not in may and name in used:
                    fails.append('SOURCE_ALLOW (%s, %s) holds only while no other guest-built file uses %s, '
                                 'and %s does' % (f, allow_text(val), name, other))
    for k, n in enumerate(allow_used):
        if n == 0:
            f, val, why, *_ = SOURCE_ALLOW[k]
            fails.append('SOURCE_ALLOW entry (%s, %s) matches nothing; remove it' % (f, allow_text(val)))
    for path in files:
        d = os.path.dirname(path)
        if d in GUEST_DIRS and path.endswith(UNIT_EXT) and os.path.splitext(os.path.basename(path))[0] in excluded_stems:
            counts['filtered-out module'] += sum(1 for _, v in constants(scan_file(path, files[path])[0])
                                                 if forbidden(v) is not None)
    return fails, allowed_hits, reloc_words, len(scan), counts


def load_tree():
    files = {}
    roots = set(GUEST_DIRS) | set(HEADER_DIRS)
    for r in roots:
        d = ROOT / r
        if not d.is_dir():
            continue
        it = d.rglob('*') if r in HEADER_DIRS else d.iterdir()
        for p in it:
            if p.is_file() and p.name.endswith(UNIT_EXT + HEADER_EXT):
                files[str(p.relative_to(ROOT))] = p.read_text(encoding='utf-8', errors='replace')
    return files


def fail(msg):
    print('FAIL home_guest_fixed_test: ' + msg)
    sys.exit(1)


def self_check_conditions():
    """The three-valued #if reading, on expressions and chains the tree uses."""
    cases = [
        ('defined(HOME_GUEST) && HOME_GUEST_ASSETS_ON_STORAGE', 1), ('!defined(HOME_GUEST)', 0),
        ('(defined(HOME_GUEST) && HOME_GUEST_NO_FLASHCARD) || defined(STAGE0_FRAMEPROBE)', 1),
        ('defined(ARM7)', 0), ('HG_HELLO_CONTROL_stray', 0), ('CALICO_GUEST_MODE', 1), ('MENU_POWER_TAP_REPLY', None),
        ('GAME_CASE_COST && 0', 0), ('GAME_CASE_COST || 1', 1), ('__has_include(<x.h>)', None),
        ('defined(HOME_GUEST) ? 2 : 3', 2), ('FOO ? 1 : 1', 1), ('!FOO', None),
    ]
    for expr, want in cases:
        got = eval_if(expr)
        if got != want:
            fail('#if reading: %r gave %r, expected %r' % (expr, got, want))
    chains = [
        ('#if FOO\nA\n#elif 1\nB\n#else\nC\n#endif', 'AB'),
        ('#if 0\nA\n#elif FOO\nB\n#else\nC\n#endif', 'BC'),
        ('#ifdef HOME_GUEST\nA\n#else\nB\n#endif', 'A'),
        ('#ifndef HOME_GUEST\nA\n#elif FOO\nB\n#endif', 'B'),
        ('#if FOO\n#if 0\nA\n#else\nB\n#endif\n#else\nC\n#endif', 'BC'),
        ('#if 0 \\\n || 1\nA\n#endif', 'A'),
    ]
    for src, want in chains:
        text, probs = active_text(src)
        got = ''.join(ch for ch in 'ABC' if re.search(r'^%s$' % ch, text, re.M))
        if got != want or probs:
            fail('#if chain %r kept %r, expected %r %s' % (src, got, want, probs))


# Negative controls for part 1: (name, file, anchor, replacement, what the
# failure must name). None as the anchor appends the replacement to the file.
MK_SOURCES_GUEST = 'SOURCES\t\t+=\tsource/homeGuest\n'
PART1_CONTROLS = [
    ('a raw write', S + 'graphics/fontHandler.cpp',
     '\tint themeColor = useTwlCfg ? *(u8*)HG_RELOC(0x02000444) : PersonalData->theme;',
     '\t*(vu32*)0x02FFFE34 = 1;\n\tint themeColor = useTwlCfg ? *(u8*)HG_RELOC(0x02000444) : PersonalData->theme;',
     ['fontHandler.cpp', '0x02FFFE34', 'outside the HG_* forms']),
    ('an unwrapped HG_RELOC word', 'universal/source/common/systemdetails.cpp',
     '*(u32*)HG_RELOC(0x02FFFDF0)', '*(u32*)(0x02FFFDF0)', ['systemdetails.cpp', '0x02FFFDF0', 'outside the HG_* forms']),
    ('HG_RELOC of 0x02000300', 'universal/source/common/twlmenusettings.cpp',
     'u8 twlCfgCountry = *(u8*)HG_RELOC(0x02000405);', 'u8 twlCfgCountry = *(u8*)HG_RELOC(0x02000300);',
     ['twlmenusettings.cpp', '0x02000300', 'no copy']),
    ('HG_GUEST_UNREACHABLE moved after a write', S + 'main.cpp',
     'void dsCardLaunch() { HG_GUEST_UNREACHABLE();\n\tsnd().stopStream();\n'
     '\t*(u32 *)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag\n',
     'void dsCardLaunch() {\n\tsnd().stopStream();\n'
     '\t*(u32 *)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag\n\tHG_GUEST_UNREACHABLE();\n',
     ['main.cpp', '0x02000300', 'outside the HG_* forms']),
    ("a constant in HG_GUEST_VALUE's second argument", 'universal/sdmmc/arm9/source/my_sd.c',
     'HG_GUEST_VALUE(0x02FFFA00, 0)', 'HG_GUEST_VALUE(0, 0x02FFFA00)', ['my_sd.c', '0x02FFFA00', 'second argument']),
    ('an unclassified SOURCES folder', MAKEFILE, MK_SOURCES_GUEST, MK_SOURCES_GUEST + 'SOURCES\t\t+=\tsource/extra\n',
     ['source/extra', 'neither a guest folder nor excluded']),
    # beyond the spec's six: the other rules this test relies on
    ('a filtered-out module linked again', MAKEFILE, ' my_rumble.o reset_compat.o', ' reset_compat.o',
     ['dropped: my_rumble.o']),
    ('a guest-false if made guest-true', 'universal/source/common/systemdetails.cpp',
     'if (HG_GUEST_VALUE(isDSiMode(), false)) {', 'if (HG_GUEST_VALUE(isDSiMode(), true)) {',
     ['systemdetails.cpp', '0x03700000', 'outside the HG_* forms']),
    ('a write under an #if the scan cannot decide', S + 'main.cpp', None,
     '\n#if HG_CONTROL_UNDECIDED\n#else\nvoid hgControl(void) { *(vu32*)0x02FFFE34 = 1; }\n#endif\n',
     ['main.cpp', '0x02FFFE34', 'outside the HG_* forms']),
    ('a raw write in a header', 'universal/include/common/tonccpy.h', None,
     '\nstatic inline void hgControl(void) { *(vu32*)0x0C000400 = 1; }\n',
     ['tonccpy.h', '0x0C000400', 'outside the HG_* forms']),
    ('guest code using a name an allowance hides behind', S + 'graphics/graphics.cpp', None,
     '\nvoid hgControl(void) { RUMBLE_PAK = 2; }\n', ['my_rumble.h', 'RUMBLE_PAK', 'graphics.cpp']),
    ('the start word written outside the hand-over after a Close', S + 'homeGuest/homeStart.cpp', None,
     '\nvoid hgControl(void) { *(vu32 *)HOME_SWITCH_GO_AT = HOME_SWITCH_GO7; }\n', ['home_switch.h', 'HOME_SWITCH_GO_AT', 'homeStart.cpp']),
    ("the scene's block written outside that hand-over", S + 'homeGuest/homeStart.cpp', None,
     '\nvoid hgControl(void) { *(vu32 *)WAIT_BLOCK = 0; }\n', ['waitscene.h', 'WAIT_BLOCK', 'homeStart.cpp']),
    ("Home writing into the hop's memory itself", S + 'quickSwapPage.cpp', None,
     '\nvoid hgControl(void) { *(vu32 *)HOP_BOX_AT = 0; }\n', ['home_hop.h', 'HOP_BOX_AT', 'quickSwapPage.cpp']),
    ("Home painting out of a waiting game's memory", S + 'quickSwapPage.cpp', None,
     '\nvoid hgControl(void) { delete new LowerPicture; }\n', ['lowerPicture.h', 'LowerPicture', 'quickSwapPage.cpp']),
    ('a raw write in the page of the paused games', S + 'quickSwapPage.cpp', None,
     '\nvoid hgControl(void) { *(vu32 *)0x02477000 = 0; }\n', ['quickSwapPage.cpp', '0x02477000', 'outside the HG_* forms']),
    ('the hand-over after a Close writing one place more', S + 'homeGuest/homeStartGo.cpp', None,
     '\nvoid hgControl(void) { *(vu32 *)0x02100000 = 0; }\n', ['homeStartGo.cpp', '0x02100000', 'outside the HG_* forms']),
]
# Must NOT fail: a write the guest build never compiles.
PART1_POSITIVE = ('a write under #ifndef HOME_GUEST', S + 'main.cpp', None,
                  '\n#ifndef HOME_GUEST\nvoid hgControl(void) { *(vu32*)0x02FFFE34 = 1; }\n#endif\n')


def apply_control(files, mk, target, anchor, repl):
    files = dict(files)
    text = mk if target == MAKEFILE else files[target]
    if anchor is None:
        text = text + repl
    else:
        if text.count(anchor) != 1:
            fail('control anchor %r is not in %s exactly once; update the control' % (anchor[:60], target))
        text = text.replace(anchor, repl)
    if target == MAKEFILE:
        return files, text
    files[target] = text
    return files, mk


def part1():
    self_check_conditions()
    files = load_tree()
    mk = (ROOT / MAKEFILE).read_text()
    fails, allowed_hits, reloc_words, nscan, counts = scan_tree(files, mk)
    if fails:
        for f in fails:
            print('  ' + f)
        fail('source scan: %d guest-built line(s) use a fixed address outside the HG_* forms' % len(fails))
    covered = ', '.join('%s %d' % (k, counts[k]) for k in sorted(counts))
    print('part 1: %d guest-built files and headers scanned, 0 failures; fixed-address constants: %s'
          % (nscan, covered))
    caught = 0
    for name, target, anchor, repl, must in PART1_CONTROLS:
        f2, mk2 = apply_control(files, mk, target, anchor, repl)
        cfails = scan_tree(f2, mk2)[0]
        hit = [f for f in cfails if all(m in f for m in must)]
        if not hit:
            fail('part 1 negative control not caught: %s (failures: %s)' % (name, cfails[:3]))
        print('part 1 negative control caught: %s: %s' % (name, hit[0][:150]))
        caught += 1
    extra = list(SOURCE_ALLOW)
    SOURCE_ALLOW.append((S + 'main.cpp', 0x02FFFFF0, 'control: a stale entry'))
    try:
        cfails = scan_tree(files, mk)[0]
    finally:
        SOURCE_ALLOW[:] = extra
    hit = [f for f in cfails if 'matches nothing' in f and '0x02FFFFF0' in f]
    if not hit:
        fail('part 1 negative control not caught: a stale SOURCE_ALLOW entry')
    print('part 1 negative control caught: a stale SOURCE_ALLOW entry: %s' % hit[0][:150])
    caught += 1
    name, target, anchor, repl = PART1_POSITIVE
    f2, mk2 = apply_control(files, mk, target, anchor, repl)
    cfails = scan_tree(f2, mk2)[0]
    if cfails:
        fail('part 1 positive control flagged: %s: %s' % (name, cfails[:3]))
    print('part 1 positive control passes: %s' % name)
    return reloc_words, caught


# ---------------------------------------------------------------------------
# Part 2: relocation semantics, compiled on the host
# ---------------------------------------------------------------------------
TEST_C = Path(__file__).resolve().parent / 'home_guest_fixed_test.c'
HG_INCLUDE = ROOT / 'universal' / 'home_guest' / 'include'
# Just outside the two copied ranges (the spec's four), and two words with no copy.
EDGES = [0x020003FF, 0x02000500, 0x02FFFC7F, 0x02FFFCF0, 0x02000300, 0x02FFFE34]
# A stand-in for libnds' <nds/system.h>: its include guard and its PersonalData.
NDS_SYSTEM_STUB = """#ifndef NDS_SYSTEM_INCLUDE
#define NDS_SYSTEM_INCLUDE
typedef struct PERSONAL_DATA { unsigned char bytes[0x70]; } PERSONAL_DATA;
#define PersonalData ((PERSONAL_DATA*)0x2FFFC80)
#endif
"""
# The normal build: each form and the tokens it must expand to (the original
# code's; HG_RELOC and HG_GUEST_VALUE keep one pair of parentheses).
NORMAL_FORMS = [
    ('*(u32*)HG_RELOC(0x02FFFDF0) == 0;', '*(u32*)(0x02FFFDF0) == 0;'),
    ('x = HG_GUEST_VALUE(probe(), 0);', 'x = (probe());'),
    ('{ HG_GUEST_UNREACHABLE(); launch(); }', '{ ; launch(); }'),
    ('{ HG_GUEST_SKIP(); g(); }', '{ ; g(); }'),
    ('{ HG_GUEST_SKIP_RETURN(false); return i(); }', '{ ; return i(); }'),
    ('HG_NOT_IN_GUEST(*(u32*)(0x2FFFD0C) = 0x54494D52);', '*(u32*)(0x2FFFD0C) = 0x54494D52;'),
    ('HG_PERSONAL_DATA->theme;', 'PersonalData->theme;'),
]
CTOKEN = re.compile(r'0[xX][0-9a-fA-F]+|\w+|->|==|\S')
# Mutated copies of homeGuestFixed.h: each must fail part 2.
PART2_MUTANTS = [
    ('the settings copy one word too long', 'if (a >= 0x02000400u && a < 0x02000500u)',
     'if (a >= 0x02000400u && a <= 0x02000500u)'),
    ('the PersonalData copy starting one byte low', 'if (a >= 0x02FFFC80u && a < 0x02FFFCF0u)',
     'if (a >= 0x02FFFC7Fu && a < 0x02FFFCF0u)'),
    ('a single word dropped', '\tif (a == 0x02FFFDF0u)\n\t\treturn (uintptr_t)&__hg_fixed.twlScfgBackup;\n', ''),
    ('a word mapped to the wrong field', 'return (uintptr_t)&__hg_fixed.twlHeaderMbk;',
     'return (uintptr_t)&__hg_fixed.twlScfgBackup;'),
    ('a guest HG_GUEST_VALUE that evaluates e', '#define HG_GUEST_VALUE(e, v)     (v)',
     '#define HG_GUEST_VALUE(e, v)     ((void)(e), (v))'),
    ('a guest HG_NOT_IN_GUEST that runs its statement', '#define HG_NOT_IN_GUEST(stmt)    ((void)0)',
     '#define HG_NOT_IN_GUEST(stmt)    do { stmt; } while (0)'),
    ('a guest HG_GUEST_SKIP that does not return', '#define HG_GUEST_SKIP()          return\n',
     '#define HG_GUEST_SKIP()\n'),
    ("PersonalData left on libnds' address", '#undef PersonalData\n#define PersonalData HG_PERSONAL_DATA\n', ''),
    ('a normal HG_RELOC with a token more', '#define HG_RELOC(addr)           (addr)',
     '#define HG_RELOC(addr)           ((addr) + 0)'),
    ('a normal HG_GUEST_VALUE that takes the guest answer', '#define HG_GUEST_VALUE(e, v)     (e)',
     '#define HG_GUEST_VALUE(e, v)     (v)'),
]


def host_cc():
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang') or shutil.which('gcc')
    if not cc:
        fail('no host C compiler')
    return cc


def run_part2(tmp, header_text, words, tag):
    """Failures (strings) of part 2 against this homeGuestFixed.h text."""
    work = tmp / tag
    (work / 'include' / 'common').mkdir(parents=True)
    (work / 'include' / 'common' / 'homeGuestFixed.h').write_text(header_text)
    (work / 'stub' / 'nds').mkdir(parents=True)
    (work / 'stub' / 'nds' / 'system.h').write_text(NDS_SYSTEM_STUB)
    cc = host_cc()
    inc = ['-I%s' % (work / 'include'), '-I%s' % HG_INCLUDE]
    flags = ['-std=c11', '-O2', '-Wall', '-Werror']
    out = []
    builds = [
        ('forms', ['-DHOME_GUEST=1', '-DHG_HOST_TEST=1',
                   '-DHG_TEST_WORDS=%s' % ','.join('0x%08Xu' % w for w in sorted(words)),
                   '-DHG_TEST_EDGES=%s' % ','.join('0x%08Xu' % w for w in EDGES)]),
        ('PersonalData', ['-DHOME_GUEST=1', '-I%s' % (work / 'stub')]),
    ]
    for name, defs in builds:
        exe = work / name
        r = subprocess.run([cc] + flags + defs + inc + [str(TEST_C), '-o', str(exe)], capture_output=True, text=True)
        if r.returncode:
            out.append('%s: does not compile: %s' % (name, (r.stderr or r.stdout).strip()[-600:]))
            continue
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
        text = (r.stdout + r.stderr).strip()
        if r.returncode:
            out.append('%s: %s' % (name, text[-800:]))
        else:
            out.append(None)
            if tag == 'real':
                print('part 2: %s' % (text.splitlines()[-1] if text else name))
    # The normal build's expansion, by the preprocessor alone.
    snippet = work / 'normal.c'
    snippet.write_text('#include "common/homeGuestFixed.h"\n' + ''.join(
        'HG_CASE_%d %s\n' % (k, form) for k, (form, _) in enumerate(NORMAL_FORMS)))
    r = subprocess.run([cc, '-E', '-P'] + inc + [str(snippet)], capture_output=True, text=True)
    if r.returncode:
        out.append('normal expansion: the preprocessor failed: %s' % r.stderr.strip()[-400:])
    else:
        got = {}
        for line in r.stdout.splitlines():
            m = re.match(r'\s*HG_CASE_(\d+)\s*(.*)$', line)
            if m:
                got[int(m.group(1))] = CTOKEN.findall(m.group(2))
        for k, (form, want) in enumerate(NORMAL_FORMS):
            if got.get(k) != CTOKEN.findall(want):
                out.append('normal expansion: %s gives %s, not %s' % (form, ' '.join(got.get(k, ['(nothing)'])), want))
    return [o for o in out if o]


def part2(reloc_words):
    header = (ROOT / FIXED_H).read_text()
    with tempfile.TemporaryDirectory(prefix='hg-fixed.') as tmp:
        tmp = Path(tmp)
        fails = run_part2(tmp, header, reloc_words, 'real')
        if fails:
            for f in fails:
                print('  ' + f)
            fail('part 2: homeGuestFixed.h does not do what the forms promise')
        print('part 2 normal build: all %d forms expand to the original tokens' % len(NORMAL_FORMS))
        caught = 0
        for k, (name, old, new) in enumerate(PART2_MUTANTS):
            if header.count(old) != 1:
                fail('part 2 mutant "%s": its anchor is not in homeGuestFixed.h exactly once; update the control' % name)
            cfails = run_part2(tmp, header.replace(old, new), reloc_words, 'mutant%d' % k)
            if not cfails:
                fail('part 2 negative control not caught: %s' % name)
            first = cfails[0].replace('\n', ' | ')
            print('part 2 negative control caught: %s: %s' % (name, first[:160]))
            caught += 1
    return caught


# ---------------------------------------------------------------------------
# Part 3: guest_image_check.py's own parts, on synthetic input
# ---------------------------------------------------------------------------
# objdump -d --no-show-raw-insn text, as check 4 reads it.
THUMB_STORE = """
02800100 <hgUnitStore>:
 2800100:\tmovs\tr3, #132\t@ 0x84
 2800102:\tlsls\tr3, r3, #18
 2800104:\tstr\tr0, [r3]
"""
FIXED_CALL = """
02800200 <hgUnitCall>:
 2800200:\tmovs\tr0, #132\t@ 0x84
 2800202:\tlsls\tr0, r0, #18
 2800204:\tbl\t2800600 <memset>
"""
FIXED_LITERAL = """
02800300 <hgUnitLiteral>:
 2800300:\tldr\tr3, [pc, #4]\t@ (2800308 <hgUnitLiteral+0x8>)
 2800302:\tstr\tr0, [r3, #4]
"""
CLEAN = """
02800400 <hgUnitClean>:
 2800400:\tmovs\tr3, #132\t@ 0x84
 2800402:\tlsls\tr3, r3, #16
 2800404:\tstr\tr0, [r3]
 2800406:\tldr\tr2, [pc, #8]\t@ (2800410 <hgUnitClean+0x10>)
 2800408:\tstr\tr0, [r2, #0]
 280040a:\tmovs\tr1, #4
 280040c:\tlsls\tr1, r1, #24
 280040e:\tstrh\tr0, [r1, #4]
 2800410:\tmovs\tr2, #132\t@ 0x84
 2800412:\tb.n\t2800420 <hgUnitClean+0x20>
 2800414:\tlsls\tr2, r2, #18
 2800416:\tstr\tr0, [r2]
 2800418:\tmovs\tr1, #132\t@ 0x84
0280041a <hgUnitNext>:
 280041a:\tlsls\tr1, r1, #18
 280041c:\tstr\tr0, [r1]
"""
HW_STORES = """
02800500 <hgUnitHw>:
 2800500:\tmov\tr3, #67108864\t@ 0x4000000
 2800504:\tstrh\tr2, [r3, #76]\t@ 0x4c
 2800508:\tstrh\tr2, [r3, #20]
 280050c:\tmovs\tr1, #192\t@ 0xc0
 280050e:\tlsls\tr1, r1, #19
 2800510:\tstrh\tr0, [r1, #2]
 2800512:\tldr\tr2, [pc, #4]\t@ (2800518 <hgUnitHw+0x18>)
 2800514:\tstr\tr0, [r2, #0]
 2800516:\tldr\tr0, [r2, #8]
"""
LITERALS = {0x2800308: (0x02FFFE30, False), 0x2800410: (0x02850000, True), 0x2800518: (0x040000D4, False)}
GENERIC = '/opt/devkitpro/devkitARM/arm-none-eabi/lib/thumb/libc.a(lib_a-vfprintf.o)'
WINDOW_CASES = [
    (0x01FF7FFF, False, None), (0x01FF8000, False, 'ITCM (Calico mapping)'),
    (0x02000000, False, "the paused game's RAM"), (0x023FFFFF, False, "the paused game's RAM"),
    (0x02400000, False, "the supervisor's reserve"), (0x027C0000, False, 'the nds-bootstrap block'),
    (0x02850000, True, None), (0x02850000, False, 'the guest image (hardcoded, not linked)'),
    (0x02A00000, True, 'the arena: warm set, scratch, supervisor'), (0x02B00000, True, None),
    (0x02B00000, False, 'lent_hi (hardcoded, not linked)'), (0x02FFC000, True, 'the top 16 KiB'),
    (0x03800000, False, 'shared and ARM7 WRAM'), (0x04000000, False, None), (0x08000000, False, 'the GBA slot'),
    (0x04000060, False, "the 3D engine's DISP3DCNT"), (0x04000064, False, None), (0x04000304, False, None),
    (0x04000480, False, "the 3D engine's registers"), (0x04000540, False, "the 3D engine's registers"),
    (0x04000700, False, None),
    (0x0CFFFFFF, False, 'the main RAM uncached mirror'), (0x0D000000, False, None),
]
HW_WINDOW_CASES = [
    (0x05000000, False, None), (0x06000000, False, None), (0x06800000, False, None), (0x07000000, False, None),
    (0x02A12FFC, True, None), (0x02A12FFC, False, 'the guest image (hardcoded, not linked)'),
    (0x02A13000, True, "what is put aside of the game's picture"), (0x02000000, False, "the paused game's RAM"),
    (0x04000000, False, None), (0x04000008, False, None), (0x0400000E, False, None),
    (0x04000010, False, "the main engine's layer 0 scroll"), (0x04000013, False, "the main engine's layer 0 scroll"),
    (0x04000014, False, None), (0x0400001A, False, None), (0x0400001C, False, "the main engine's layer 3 scroll"),
    (0x04000020, False, "the main engine's rotation/scale"), (0x0400003F, False, "the main engine's rotation/scale"),
    (0x04000040, False, "the main engine's window edges"), (0x04000048, False, None), (0x0400004A, False, None),
    (0x0400004C, False, "the main engine's mosaic"), (0x04000050, False, None), (0x04000052, False, None),
    (0x04000054, False, "the main engine's fade level"), (0x04000055, False, "the main engine's fade level"), (0x04000056, False, None),
    (0x04001000, False, None), (0x04001008, False, None), (0x0400100E, False, None),
    (0x04001010, False, "the second engine's hidden words"), (0x0400101E, False, "the second engine's hidden words"),
    (0x04001030, False, "the second engine's hidden words"), (0x04001047, False, "the second engine's hidden words"),
    (0x04001048, False, None), (0x0400104A, False, None), (0x0400104C, False, "the second engine's mosaic word"),
    (0x04001050, False, None), (0x04001052, False, None), (0x04001054, False, "the second engine's fade level"),
    (0x04001056, False, None), (0x0400106C, False, None),
    (0x04000060, False, "the 3D engine's DISP3DCNT"), (0x04000064, False, 'the capture word'), (0x0400006C, False, None),
    (0x040000B0, False, 'ARM9 DMA channel 0'), (0x040000BC, False, 'ARM9 block-transfer channels 1 to 3'),
    (0x040000EC, False, 'ARM9 block-transfer channels 1 to 3'), (0x040000F0, False, None),
    (0x04000100, False, 'ARM9 timers 0 and 1'), (0x04000106, False, 'ARM9 timers 0 and 1'), (0x04000108, False, None),
    (0x0400010E, False, None), (0x04000130, False, None), (0x04000132, False, 'the key control word'),
    (0x04000180, False, 'the link between the two processors'), (0x040001A0, False, 'the card words'),
    (0x04000204, False, 'the memory control word'), (0x04000208, False, None), (0x04000210, False, None),
    (0x04000240, False, None), (0x04000246, False, None), (0x04000247, False, 'the work-memory control word'),
    (0x04000248, False, None), (0x04000249, False, None), (0x04000280, False, None), (0x04000304, False, None),
    (0x04000320, False, "the 3D engine's registers"), (0x04001004, False, None), (0x0400106E, False, None),
    (0x04004000, False, 'the DSi configuration block'), (0x04004FFC, False, 'the DSi configuration block'),
    (0x04005000, False, None), (0x04100000, False, 'the data words of the link and the card'), (0x04100010, False, 'the data words'),
]
ALLOW_CASES = [
    ((0x03E07C1F, '/b/build-guest/gameCase.o', 'code'), True, 'a listed mask in its own object'),
    ((0x03E07C1F, '/b/build-guest/main.o', 'code'), False, 'the same value in another object'),
    ((0x03E07C1F, '/b/build-guest/gameCase.o', 'data'), False, "a code-only entry in the object's data"),
    ((0x02FFFE34, GENERIC, 'data'), True, 'a word in a generic C runtime archive'),
    ((0x02FFFE34, '/opt/devkitpro/libnds/lib/libnds9.a(system.o)', 'code'), False, 'a word in libnds'),
    ((0x02850000, 'linker stubs', 'code'), True, 'a veneer into the image'),
    ((0x02000000, 'linker stubs', 'code'), False, "a veneer into the game's RAM"),
    ((0x02000000, '/b/build-guest/hgUnitIcon.o', 'data'), True, 'asset data (--assets)'),
    ((0x02000000, '/b/build-guest/hgUnitIcon.o', 'code'), False, "an asset object's code"),
    ((0x0AAAAAAA, '/b/build-guest/navFileOpsMenu.o', 'code'), True, 'PTRDIFF_MAX / 12, a std::vector max_size bound'),
    ((0x0AAAAAA9, '/b/build-guest/navFileOpsMenu.o', 'code'), False, 'a word one below that bound'),
    ((0x0AAAAAAA, '/b/build-guest/navFileOpsMenu.o', 'data'), False, 'the bound as a data word (relocations only)'),
]


def incoming_register_units(gic):
    """Actual rejected callee plus unsafe variants; no ARM build is needed."""
    raw = (ROOT/'tools/host-tests/fixtures/home-incoming-register-a286607ac.asm').read_text()
    text, sizes = gic.instruction_text(raw)
    target, call = 0x028951f8, 0x02895806
    out = []
    def reports(body):
        hits=[]
        gic.track(body, lambda a: None, lambda a: False,
                  lambda k,a,f,v,l: hits.append((k,a,v)))
        return hits
    if hasattr(gic,'incoming_unused_proof'):
        out.append('abandoned machine-code proof must be removed')
    if ('call argument r1',call,0x03000000) not in reports(text):
        out.append('metadata absent: exact scratch-shaped value must retain original report')

    overwrite = ' 2895234:\tsubs\tr1, r2, r3'
    branch = ' 2895220:\tbeq.n\t2895256 '
    variants = [
        ('actual read', overwrite, ' 2895234:\tmovs\tr0, r1'),
        ('dereference', overwrite, ' 2895234:\tldr\tr1, [r1]'),
        ('comparison', overwrite, ' 2895234:\tcmp\tr1, #0'),
        ('store value', overwrite, ' 2895234:\tstr\tr1, [r0]'),
        ('push', overwrite, ' 2895234:\tpush\t{r1}'),
        ('register range push', overwrite, ' 2895234:\tpush\t{r0-r3}'),
        ('read-modify-write', overwrite, ' 2895234:\tadds\tr1, #1'),
        ('three-operand read', overwrite, ' 2895234:\tadds\tr1, r1, r3'),
        ('conditional overwrite', overwrite, ' 2895234:\tmoveq\tr1, #0'),
        ('bypass overwrite', branch, ' 2895220:\tbeq.n\t289522e '),
        ('indirect branch', overwrite, ' 2895234:\tbx\tr3'),
        ('unresolved branch', overwrite, ' 2895234:\tb.n\t123456 <missing>'),
        ('tail call', overwrite, ' 2895234:\tb.n\t28957b4 <printControl>'),
        ('nested direct call', overwrite, ' 2895234:\tbl\t28957b4 <printControl>'),
        ('nested indirect call', overwrite, ' 2895234:\tblx\tr3'),
        ('unknown instruction', overwrite, ' 2895234:\tmystery\tr0, r2'),
        ('live cycle', overwrite, ' 2895234:\tb.n\t2895234 <loop>'),
        ('fallthrough hole', overwrite+'\n', ''),
    ]
    for name, old, new in variants:
        if text.count(old)!=1:
            out.append('incoming fixture mutation not unique: '+name);continue
        changed=text.replace(old,new)
        if ('call argument r1',call,0x03000000) not in reports(changed):
            out.append('incoming forbidden call report lost: '+name)
    # Historical disassembly-only return/overwrite positives now fall back.
    for body in [' 28951f8:\tbx\tlr\n', ' 28951f8:\tmovs\tr1, #0\n']:
        caller=text[:text.index('028951f8 <')]
        if ('call argument r1',call,0x03000000) not in reports(caller+'028951f8 <callee>:\n'+body):
            out.append('metadata absent: return/overwrite must not suppress a caller warning')
    return out


RETURN_CASES = [
    ('review LR tail transfer', ['mov\tlr, r0', 'bx\tlr'], False),
    ('review stack tail transfer', ['push\t{r0}', 'pop\t{pc}'], False),
    ('caller supplied saved-slot alias', ['push\t{lr}', 'str\tr0, [r2]', 'pop\t{pc}'], False),
    ('saved return overwritten', ['push\t{lr}', 'str\tr0, [sp]', 'pop\t{pc}'], False),
    ('conditional LR overwrite', ['moveq\tlr, r0', 'bx\tlr'], False),
    ('conditional saved-return overwrite', ['push\t{lr}', 'streq\tr0, [sp]', 'pop\t{pc}'], False),
    ('SP pivot', ['push\t{lr}', 'mov\tsp, r0', 'pop\t{pc}'], False),
    ('SP alias store', ['push\t{lr}', 'mov\tr2, sp', 'str\tr0, [r2]', 'pop\t{pc}'], False),
    ('SP writeback', ['push\t{lr}', 'str\tr0, [sp], #4', 'bx\tlr'], False),
    ('LR load writeback', ['ldr\tr0, [lr], #4', 'bx\tlr'], False),
    ('LR store writeback', ['str\tr0, [lr], #4', 'bx\tlr'], False),
    ('wrong saved slot', ['push\t{r0, lr}', 'pop\t{pc}'], False),
    ('saving replaced LR', ['mov\tlr, r0', 'push\t{lr}', 'pop\t{pc}'], False),
    ('forged restored LR', ['push\t{r0}', 'pop\t{lr}', 'bx\tlr'], False),
    ('discarded saved return', ['push\t{lr}', 'add\tsp, #4', 'push\t{r0}', 'pop\t{pc}'], False),
    ('unbalanced return frame', ['push\t{r0}', 'bx\tlr'], False),
    ('conditional return', ['bxeq\tlr'], False),
    ('unproven stack return', ['pop\t{pc}'], False),
    ('entry LR return', ['bx\tlr'], True),
    ('original saved return', ['push\t{lr}', 'mov\tlr, r0', 'pop\t{pc}'], True),
    ('original restored LR', ['push\t{lr}', 'mov\tlr, r0', 'pop\t{lr}', 'bx\tlr'], True),
    ('balanced saved return', ['push\t{r4, lr}', 'sub\tsp, #8', 'add\tsp, #8', 'pop\t{r4, pc}'], True),
]


def return_register_units(gic, cases=RETURN_CASES):
    out=[];target=0x028951f8;call=0x02890004
    caller='''02890000 <caller>:
 2890000:\tmovs\tr1, #192
 2890002:\tlsls\tr1, r1, #18
 2890004:\tbl\t28951f8 <callee>
'''
    for name, instructions, want in cases:
        body='028951f8 <callee>:\n'+''.join(' %x:\t%s\n'%(target+2*i,s) for i,s in enumerate(instructions))
        widths={target+2*i:2 for i in range(len(instructions))}
        hits=[]
        gic.track(caller+body,lambda a:None,lambda a:False,
                  lambda k,a,f,v,l:hits.append((k,a,v)))
        reported=('call argument r1',call,0x03000000) in hits
        if not reported:out.append('metadata absent: '+name+' call report='+str(reported))
    return out


def compiler_argument_units(gic):
    fixture=json.loads((ROOT/'tools/host-tests/fixtures/home-call-metadata-a286607ac.json').read_text())
    call=fixture['certificate']['call'];out=[]
    class FixtureMetadata(gic.ReadelfMetadata):
        def __init__(self,data):self.data=data;self.cache={}
        def lines(self,mode,offset=None):
            if mode=='loc':text=''.join(self.data['locations'].values())
            elif offset is None:text=self.data['binding_info']
            else:
                if str(offset) not in self.data['trees']:raise gic.MetadataUnknown('missing captured subtree')
                text=self.data['trees'][str(offset)]
            yield from text.splitlines(True)
    def replace_all(data,old,new):
        changed=0
        for key,text in data['trees'].items():
            changed+=text.count(old);data['trees'][key]=text.replace(old,new)
        data['binding_info']=data['binding_info'].replace(old,new)
        if not changed:raise AssertionError(('fixture anchor missing',old))
    def extra_formal(data,levels=('concrete','abstract','declaration'),call_parameter=True):
        inserts={
            'concrete':(' <2><6f6f38>',' <2><fa0010>: Abbrev Number: 2 (DW_TAG_formal_parameter)\n    <fa0011> DW_AT_abstract_origin: (ref4) <0xfa0020>\n    <fa0015> DW_AT_location: (exprloc) 1 byte block: 51 \t(DW_OP_reg1 (r1))\n'),
            'abstract':(' <2><6f09a1>',' <2><fa0020>: Abbrev Number: 2 (DW_TAG_formal_parameter)\n    <fa0021> DW_AT_type: (ref4) <0x6d7b8f>\n'),
            'declaration':(' <3><6e60a3>',' <3><fa0030>: Abbrev Number: 2 (DW_TAG_formal_parameter)\n    <fa0031> DW_AT_type: (ref4) <0x6d7b8f>\n'),
        }
        for level in levels:
            anchor,insert=inserts[level];replace_all(data,anchor,insert+anchor)
        if call_parameter:
            anchor=' <4><6edd35>'
            insert=' <4><fa0040>: Abbrev Number: 6 (DW_TAG_call_site_parameter)\n    <fa0041> DW_AT_location: (exprloc) 1 byte block: 51 \t(DW_OP_reg1 (r1))\n    <fa0043> DW_AT_call_value: (exprloc) 2 byte block: 7a 0 \t(DW_OP_breg10 (r10): 0)\n'
            replace_all(data,anchor,insert+anchor)
    def hit(register,kind=None,address=call):
        return dict(address='0x%08x'%address,value='0x03000000',kind=kind or 'call argument r%d through a register'%register)
    def tracked_call(register,body=''):
        text=('02890000 <caller>:\n %x:\tmovs\tr%d, #192\n %x:\tlsls\tr%d, r%d, #18\n %x:\tbl\t28951f8 <callee>\n'
              '%s')%(call-4,register,call-2,register,register,call,body)
        reports=[]
        def report(kind,address,function,value,linked):
            if gic.window(value,linked):reports.append(dict(address='0x%08x'%address,value='0x%08x'%value,kind=kind+' through a register'))
        gic.track(text,lambda a:None,lambda a:False,report)
        return reports
    def carrier(data,path):
        # A tiny synthetic ELF carrier for unit mutations; the exact frozen
        # real ELF is independently checked by the focused CLI invocation.
        raw=bytearray(68);raw[:6]=b'\x7fELF\x01\x01';struct.pack_into('<H',raw,18,40);struct.pack_into('<I',raw,36,data.get('elf_flags',0x05000200))
        raw[64:68]=bytes.fromhex(data['call_bytes']);path.write_bytes(raw)
        return types.SimpleNamespace(data=bytes(raw),symbols=data['symbols'],sections=[dict(type=1,flags=6,addr=call,size=4,offset=64)])
    with tempfile.TemporaryDirectory(prefix='abi-metadata-') as tmp:
        path=Path(tmp)/'fixture.elf'
        def make(data=None,width=4,op='bl',target=None):
            data=copy.deepcopy(fixture) if data is None else data
            elf=carrier(data,path);target=fixture['certificate']['target'] if target is None else target
            disasm=' %x:\t%s\t%x <callee>\n'%(call,op,target)
            return gic.CompilerArguments(elf,path,disasm,{call:width},FixtureMetadata(data))
        c=make();certificate=c.certify(call)
        if certificate is None or certificate['mask']!=[0] or certificate['origin_dies']!=fixture['certificate']['origin_dies']:
            out.append('metadata exact captured one-formal classification: '+str(c.unknown))
        memory=' %x:\tmovs\tr2, #192\n %x:\tlsls\tr2, r2, #18\n %x:\tldr\tr3, [r2]\n %x:\tstr\tr3, [r2]\n'%(call+4,call+6,call+8,call+10)
        original=tracked_call(0)+tracked_call(1,memory)
        notes=[];kept=gic.certified_call_hits(original,c,notes)
        expected=[hit(0),hit(1,'load through a register',call+8),hit(1,'store through a register',call+10)]
        if kept!=expected or len(notes)!=1:
            out.append('metadata actual r0 or known load/store lost, or scratch not audited')
        two=copy.deepcopy(fixture);extra_formal(two);c=make(two);cert=c.certify(call)
        if cert is None or cert['mask']!=[0,1]:out.append('metadata true two-argument signature: '+str(c.unknown))
        if gic.certified_call_hits(tracked_call(1),c,[])!=[hit(1)]:out.append('metadata genuine forbidden r1 argument lost')

        def unknown(name,data=None,**kwargs):
            c=make(data,**kwargs)
            if c.certify(call) is not None:out.append('metadata unsupported evidence accepted: '+name)
            if gic.certified_call_hits([hit(1)],c,[])!=[hit(1)]:out.append('metadata fallback warning lost: '+name)
        for name,kwargs in [('instruction width',dict(width=2)),('conditional instruction',dict(op='bleq')),('indirect instruction',dict(op='blx')),('decoded target',dict(target=fixture['certificate']['target']+2))]:
            unknown(name,**kwargs)
        mutations=[
            ('wrong BL bytes',lambda d:d.update(call_bytes='00000000')),
            ('nondefault ELF ABI',lambda d:d.update(elf_flags=0x05000400)),
            ('ambiguous ELF target',lambda d:d['symbols'].append(d['symbols'][0][:])),
            ('missing metadata',lambda d:d.update(binding_info='')),
            ('wrong return PC',lambda d:d.update(binding_info=d['binding_info'].replace('0x289580a','0x289580c'))),
            ('wrong caller range',lambda d:d.update(binding_info=d['binding_info'].replace('0x174','0x20'))),
            ('duplicate callsite',lambda d:d.update(binding_info=d['binding_info']+d['binding_info'])),
            ('missing subtree',lambda d:d['trees'].pop(str(0x6f6f18))),
            ('truncated callee',lambda d:d['trees'].update({str(0x6f6f18):d['trees'][str(0x6f6f18)].split(' <2><6f6f2b>')[0]})),
            ('extra concrete formal',lambda d:extra_formal(d,('concrete',),False)),
            ('missing concrete formal',lambda d:replace_all(d,'DW_TAG_formal_parameter)\n    <6f6f2c>','DW_TAG_variable)\n    <6f6f2c>')),
            ('changed concrete formal type',lambda d:replace_all(d,'    <6f6f30>','    <fa0060> DW_AT_type: (ref4) <0x6d7b8f>\n    <6f6f30>')),
            ('wrong concrete entry',lambda d:replace_all(d,'(addr) 0x28951f8','(addr) 0x28951fa')),
            ('wrong callee range',lambda d:replace_all(d,'(data4) 0x132','(data4) 0x134')),
            ('missing artificial declaration',lambda d:replace_all(d,'    <6e60a3>   DW_AT_artificial  : (flag_present) 1\n','')),
            ('formal origin cycle',lambda d:replace_all(d,'(ref4) <0x6f0998>','(ref4) <0x6f6f2b>')),
            ('signature origin cycle',lambda d:replace_all(d,'(ref4) <0x6f0986>','(ref4) <0x6f6f18>')),
            ('wrong callsite register',lambda d:replace_all(d,'(exprloc) 1 byte block: 50 \t(DW_OP_reg0 (r0))','(exprloc) 1 byte block: 51 \t(DW_OP_reg1 (r1))')),
            ('call-value bytes',lambda d:replace_all(d,'2 byte block: 7b 0','2 byte block: 7a 0')),
            ('wrong physical entry register',lambda d:d['locations'].update({str(0x24d112):d['locations'][str(0x24d112)].replace('DW_OP_reg0 (r0)','DW_OP_reg1 (r1)')})),
            ('missing entry location',lambda d:d.update(locations={})),
            ('truncated entry locations',lambda d:d['locations'].update({str(0x24d112):d['locations'][str(0x24d112)].split('<End of list>')[0]})),
            ('stack entry location',lambda d:d['locations'].update({str(0x24d112):d['locations'][str(0x24d112)].replace('DW_OP_reg0 (r0)','DW_OP_fbreg: -4')})),
            ('split entry location',lambda d:d['locations'].update({str(0x24d112):d['locations'][str(0x24d112)].replace('DW_OP_reg0 (r0)','DW_OP_reg0 (r0); DW_OP_piece: 2')})),
            ('entry views ambiguous',lambda d:d['locations'].update({str(0x24d112):d['locations'][str(0x24d112)].replace('v0000000 v0000000','v0000001 v0000000',1)})),
            ('wide result',lambda d:replace_all(d,'DW_AT_byte_size   : (data1) 1','DW_AT_byte_size   : (data1) 8')),
            ('floating result',lambda d:replace_all(d,'DW_AT_encoding    : (data1) 8\t(unsigned char)','DW_AT_encoding    : (data1) 4\t(float)')),
            ('aggregate result',lambda d:replace_all(d,'<6e6091>   DW_AT_type        : (ref4) <0x6d7b8f>, u8, uint8_t, __uint8_t, unsigned char','<6e6091>   DW_AT_type        : (ref4) <0x6e5c5c>')),
            ('void member constructor ambiguity',lambda d:replace_all(d,'    <6e6091>   DW_AT_type        : (ref4) <0x6d7b8f>, u8, uint8_t, __uint8_t, unsigned char\n','')),
            ('variadic declaration',lambda d:replace_all(d,' <3><6e60a3>',' <3><fa0050>: Abbrev Number: 1 (DW_TAG_unspecified_parameters)\n <3><6e60a3>')),
            ('static chain',lambda d:replace_all(d,'    <6f6f25>','    <fa0060> DW_AT_static_link: (exprloc) 1 byte block: 52 (DW_OP_reg2 (r2))\n    <6f6f25>')),
            ('custom calling convention',lambda d:replace_all(d,'    <6f6f25>','    <fa0060> DW_AT_calling_convention: (data1) 3\n    <6f6f25>')),
            ('artificial thunk',lambda d:replace_all(d,'    <6f6f25>','    <fa0060> DW_AT_artificial: (flag_present) 1\n    <6f6f25>')),
            ('opaque assembly CU',lambda d:d.update(binding_info=d['binding_info'].replace('(data1) 33\t(C++14)','(data2) 32769\t(assembler)'))),
            ('unprototyped C',lambda d:d.update(binding_info=d['binding_info'].replace('(data1) 33\t(C++14)','(data1) 2\t(C)'))),
        ]
        for name,change in mutations:
            data=copy.deepcopy(fixture);change(data);unknown(name,data)
        # An inconsistent repeated DIE must not replace already parsed facts.
        data=copy.deepcopy(fixture)
        data['trees'][str(0x6e5c5c)]=data['trees'][str(0x6e5c5c)].replace('DW_AT_artificial  : (flag_present) 1','DW_AT_artificial  : (flag_present) 0')
        unknown('conflicting repeated DIE',data)
        # Unsupported clone/hidden formals are complete but cannot be assumed
        # to retain the declaration ABI.
        data=copy.deepcopy(fixture);extra_formal(data)
        replace_all(data,'    <fa0021> DW_AT_type','    <fa0022> DW_AT_artificial: (flag_present) 1\n    <fa0021> DW_AT_type')
        unknown('hidden artificial argument',data)
        # Forged LR, forged stack return, and caller-supplied slot alias all
        # retain warnings with absent, unsupported or inconsistent metadata.
        for mode in ('absent','unsupported','inconsistent'):
            data=copy.deepcopy(fixture)
            if mode=='absent':data['binding_info']=''
            elif mode=='unsupported':replace_all(data,' <3><6e60a3>',' <3><fa0050>: Abbrev Number: 1 (DW_TAG_unspecified_parameters)\n <3><6e60a3>')
            else:replace_all(data,'(exprloc) 1 byte block: 50 \t(DW_OP_reg0 (r0))','(exprloc) 1 byte block: 51 \t(DW_OP_reg1 (r1))')
            c=make(data)
            for name,shape,_ in RETURN_CASES[:3]:
                body='028951f8 <callee>:\n'+''.join(' %x:\t%s\n'%(0x028951f8+2*i,s) for i,s in enumerate(shape))
                if gic.certified_call_hits(tracked_call(1,body),c,[])!=[hit(1)]:
                    out.append('metadata '+mode+' fallback lost '+name)
        # Cached certificates are scoped to the exact file; detect changes
        # before reuse and after the metadata provider has inspected it.
        c=make();c.certify(call);path.write_bytes(c.elf.data+b'changed')
        if c.certify(call) is not None:out.append('metadata stale cross-ELF certificate reused')
        c=make();find=c.metadata.find_calls
        def changing(pc):
            value=find(pc);path.write_bytes(c.elf.data+b'changed');return value
        c.metadata.find_calls=changing
        if c.certify(call) is not None:out.append('metadata ELF changed during inspection accepted')
    return out


def image_check_units(gic):
    """Failures of guest_image_check's track(), window() and allowed()."""
    out = []

    def run(text):
        reports = []
        gic.track(text, lambda a: LITERALS.get(a, (None, False))[0], lambda a: LITERALS.get(a, (0, False))[1],
                  lambda kind, insn, func, value, linked: reports.append((kind, insn, func, value, linked)))
        return reports

    def expect(text, kind, insn, value, what):
        r = run(text)
        if not any(k == kind and i == insn and v == value and gic.window(v, l) for k, i, f, v, l in r):
            out.append('track: %s not reported as %s 0x%08X (reports: %s)' % (
                what, kind, value, ['%s 0x%X' % (k, v) for k, i, f, v, l in r]))

    expect(THUMB_STORE, 'store', 0x2800104, 0x02100000, '`movs r3,#132; lsls r3,r3,#18; str r0,[r3]`')
    expect(FIXED_CALL, 'call argument r0', 0x2800204, 0x02100000, 'a fixed address built in r0 before a call')
    expect(FIXED_LITERAL, 'store', 0x2800302, 0x02FFFE34, 'a literal-pool fixed address used as a base')
    bad = [(k, v) for k, i, f, v, l in run(CLEAN) if gic.window(v, l)]
    if bad:
        out.append('track: the clean sequence reports %s' % ['%s 0x%08X' % b for b in bad])
    if not any(v == 0x04000004 for k, i, f, v, l in run(CLEAN)):
        out.append('track: the clean sequence lost the I/O store it should follow (0x04000004)')

    for v, linked, want in WINDOW_CASES:
        got = gic.window(v, linked)
        if (want is None) != (got is None) or (want and not got.startswith(want)):
            out.append('window(0x%08X, linked=%s) is %r, expected %r' % (v, linked, got, want))

    gic.ASSETS.add('hgUnitIcon')
    try:
        for args, want, what in ALLOW_CASES:
            got = gic.allowed(*args)
            if bool(got) != want:
                out.append('allowed(0x%08X, %s, %s) is %r for %s' % (args[0], args[1], args[2], got, what))
    finally:
        gic.ASSETS.discard('hgUnitIcon')
    # the hardware kind (--kind menu-hw): its windows, the stores it follows, the read-only allowance, and back
    gic.use_kind('menu-hw')
    try:
        for v, linked, want in HW_WINDOW_CASES:
            got = gic.window(v, linked)
            if (want is None) != (got is None) or (want and not got.startswith(want)):
                out.append('hardware kind: window(0x%08X, linked=%s) is %r, expected %r' % (v, linked, got, want))
        if gic.IMAGE_HI != 0x02A13000:
            out.append('hardware kind: the image window ends at 0x%08X, not at HGA_HW_ASIDE_BASE' % gic.IMAGE_HI)
        r = run(HW_STORES)
        flagged = sorted((k, v) for k, i, f, v, l in r if gic.window(v, l))
        want = [('load', 0x040000DC), ('store', 0x0400004C), ('store', 0x040000D4)]
        if flagged != want:
            out.append('hardware kind: the stores sequence flags %s, expected %s' % (
                ['%s 0x%08X' % x for x in flagged], ['%s 0x%08X' % x for x in want]))
        for v in (0x04000014, 0x06000002):
            if not any(x == v for k, i, f, x, l in r):
                out.append('hardware kind: the stores sequence lost the allowed store it should follow (0x%08X)' % v)
        obj = '/b/build-guesthw/fileBrowse.o'
        for args, want, what in (((0x04004008, obj, 'code'), True, 'the literal of a DSi word that is read'),
                                 ((0x04004008, obj, 'data'), False, 'the same value as a data word'),
                                 ((0x040000D4, obj, 'code'), False, 'a block-transfer word as a literal')):
            if bool(gic.allowed(*args)) != want:
                out.append('hardware kind: allowed(0x%08X, %s) is wrong for %s' % (args[0], args[2], what))
        for kind, want in (('load', True), ('store', False), ('call argument r0', False), (None, False)):
            if bool(gic.allowed_tracked(0x04004008, obj, 'f', kind)) != want:
                out.append('hardware kind: a %s through a read-only word %s' % (kind, 'fails' if want else 'passes'))
        sd, other = '/b/build-guesthw/my_sd.o', '/b/build-guesthw/main.o'
        for got, want, what in ((gic.allowed(0x04000180, sd, 'code'), True, "the card service's link word as a literal"),
                                (gic.allowed(0x04000180, other, 'code'), False, 'the link word as a literal in another file'),
                                (gic.allowed(0x04000184, sd, 'code'), False, "a queue word of the link in the card service's file"),
                                (gic.allowed_tracked(0x04000180, sd, 'my_sdio_mailboxKick', 'store'), True, "the card service's store to the link word"),
                                (gic.allowed(0x04000064, '/b/build-guesthw/scrollMeasure.o', 'code'), True, "the capture word as a literal in the measuring file"),
                                (gic.allowed(0x04000064, other, 'code'), False, 'the capture word as a literal in another file'),
                                (gic.allowed(0x04000060, '/b/build-guesthw/scrollMeasure.o', 'code'), False, "the 3D control word in the measuring file"),
                                (gic.allowed_tracked(0x04000064, '/b/build-guesthw/scrollMeasure.o', '_Z15d2MeasureScrollv', 'store'), True,
                                 "the measuring file's store to the capture word"),
                                (gic.allowed_tracked(0x04000064, other, 'f', 'store'), False, 'a store to the capture word from another file'),
                                (gic.allowed_tracked(0x04000180, other, 'f', 'store'), False, 'a store to the link word from another file'),
                                (gic.allowed_tracked(0x04004010, obj, '_Z10selectMenu11SwitchStateRSt6vector', 'call argument r3 through a register'), True,
                                 "selectMenu's read address left in a register at a call"),
                                (gic.allowed_tracked(0x04004010, obj, '_Z10selectMenu11SwitchStateRSt6vector', 'store through a register'), False,
                                 'a store through the same word in selectMenu'),
                                (gic.allowed_tracked(0x04004010, obj, '_Z9otherMenuv', 'call argument r3 through a register'), False,
                                 'the same address at a call in another function'),
                                (gic.allowed_tracked(0x02000000, '/b/build-guesthw/gameCase.o', '_ZN14GameCaseRaster8triangleEv', 'call argument r1'), True,
                                 'an older tracked allowance without kinds')):
            if bool(got) != want:
                out.append('hardware kind: %s %s' % (what, 'fails' if want else 'passes'))
        if not gic.allowed_tracked(0x04000100, '/opt/devkitpro/calico/lib/libcalico_ds9.a(tick.o)', 'tickGetCount', 'load') \
                or gic.allowed_tracked(0x04000100, '/opt/devkitpro/calico/lib/libcalico_ds9.a(tick.o)', 'tickInit', 'store'):
            out.append("hardware kind: libcalico tick's timer base is not read-only")
    finally:
        gic.use_kind('menu')
    if gic.IMAGE_HI != 0x02A00000 or gic.window(0x06000000, False) is None or gic.window(0x0400004C, False) is not None:
        out.append('hardware kind: the painted kind does not come back after it')
    out += incoming_register_units(gic)
    out += return_register_units(gic)
    out += compiler_argument_units(gic)
    return out


PART3_MUTANTS = [
    ('hardware kind: the capture word allowed in every file', "    (r'^scrollMeasure\\.o$', 0x04000064, 0x04000068, 'code',", "    (r'.', 0x04000064, 0x04000068, 'code',"),
    ('hardware kind: the capture allowance reaching the 3D control word', "0x04000064, 0x04000068, 'code',", "0x04000060, 0x04000068, 'code',"),
    ("hardware kind: the second engine's rotation words left out", '    (0x04001010, 0x04001048, "the second engine\'s hidden words',
     '    (0x04001010, 0x04001020, "the second engine\'s hidden words'),
    ("hardware kind: the second engine's fade level left out", '    (0x04001054, 0x04001056, "the second engine\'s fade level',
     '    (0x04001058, 0x0400105A, "the second engine\'s fade level'),
    ("hardware kind: the main engine's fade level left out", '    (0x04000054, 0x04000056, "the main engine\'s fade level',
     '    (0x04000056, 0x04000058, "the main engine\'s fade level'),
    ('hardware kind: the link word allowed in every file', "    (r'^my_sd\\.o$', 0x04000180, 0x04000181, 'code',", "    (r'.', 0x04000180, 0x04000181, 'code',"),
    ('hardware kind: the link allowance covering its queue words', "0x04000180, 0x04000181, 'code',", "0x04000180, 0x04000190, 'code',"),
    ('a tracked allowance ignoring its kinds', "        if len(entry) > 5 and not (kind or '').startswith(entry[5]):\n            continue\n", ''),
    ('hardware kind: video memory still forbidden', 'HW_REPLACED = (0x02800000, 0x02A00000, 0x05000000, 0x06000000, 0x07000000)',
     'HW_REPLACED = (0x02800000, 0x02A00000, 0x05000000, 0x07000000)'),
    ('hardware kind: the mosaic word left out', '    (0x0400004C, 0x04000050, "the main engine\'s mosaic word',
     '    (0x0400004E, 0x04000050, "the main engine\'s mosaic word'),
    ('hardware kind: block-transfer channel 3 left out', "    (0x040000BC, 0x040000F0, 'ARM9 block-transfer channels 1 to 3",
     "    (0x040000BC, 0x040000D4, 'ARM9 block-transfer channels 1 to 3"),
    ('hardware kind: the image window not moved', '        IMAGE_HI = HW_IMAGE_HI\n', '        pass\n'),
    ('hardware kind: the painted windows not put back', '        FORBIDDEN, IMAGE_HI = list(_BASE_FORBIDDEN), _BASE_IMAGE_HI\n', '        pass\n'),
    ('a read-only allowance passing stores', "if scope == 'read' and (kind or '').startswith('load') and", "if scope == 'read' and"),
    ('a read-only allowance covering data words', "            scope = 'code'     # the literal of a word", "            scope = 'any'     # the literal of a word"),
    ('certified actual arguments skipped', "int(m[1]) not in certificate['mask']", 'True'),
    ('extra concrete formal ignored', 'if not 1<=count<=4 or any(len(s)!=count for s in signatures):',
     'if not 1<=count<=4:'),
    # the BL call's width check; the same test in the certified BLX call (GameCaseRaster's divisor) has no unit that reaches it
    ('instruction width ignored', "insn[0]!='bl' or self.widths.get(call)!=4", "insn[0]!='bl'"),
    ('artificial role mismatch ignored', 'if any(t!=types[0] for t in types) or any(v!=roles[0] for v in roles):',
     'if any(t!=types[0] for t in types):'),
    ('ELF identity ignored', 'if h.hexdigest() != self.sha256:', 'if False:'),
    ('LSL not followed', "    if op == 'lsl':\n        return (v << n) & MASK", "    if op == 'lsl':\n        return None"),
    ('stores through a register not reported',
     "report('store' if base.startswith('str') else 'load', addr, func, (bv + off) & MASK, blinked)", 'pass'),
    ('no reset at a function start', '            st.clear()\n            func = fm.group(2)',
     '            func = fm.group(2)'),
    ('no reset at an unconditional branch', "            if cond is None:\n                st.clear()\n            continue",
     "            continue"),
    ('call arguments not reported', "report('call argument r%d' % r, addr, func, v, linked)", 'pass'),
    ("the game's RAM window starting late", "(0x02000000, 0x02400000, \"the paused game's RAM\"),",
     "(0x02000004, 0x02400000, \"the paused game's RAM\"),"),
    ('linked words in the image flagged', '            if flag and linked:\n                return None',
     '            if False:\n                return None'),
    ('ALLOW ignoring the object', "if re.search(rx, name) and lo <= v < hi and scope in ('any', where):",
     "if lo <= v < hi and scope in ('any', where):"),
    ('ALLOW ignoring the scope', "if re.search(rx, name) and lo <= v < hi and scope in ('any', where):",
     "if re.search(rx, name) and lo <= v < hi:"),
    ('libnds passed as a generic runtime', "GENERIC_ARCHIVES = {'libg.a',", "GENERIC_ARCHIVES = {'libnds9.a', 'libg.a',"),
    ('any word passed as a max_size bound', '    n = MAX_SIZE_BOUNDS.get(v)\n', '    n = 12\n'),
]


def load_image_check(text, tag):
    mod = types.ModuleType('guest_image_check_%s' % tag)
    mod.__file__ = str(ROOT / IMAGE_CHECK)
    exec(compile(text, str(ROOT / IMAGE_CHECK), 'exec'), mod.__dict__)
    return mod


def part3():
    src = (ROOT / IMAGE_CHECK).read_text()
    fails = image_check_units(load_image_check(src, 'real'))
    if fails:
        for f in fails:
            print('  ' + f)
        fail('part 3: guest_image_check.py units')
    print('part 3: track() reports the Thumb-built 0x02100000 store, a call argument and a literal base, and '
          'nothing in the clean sequence; window() holds on %d edges, allowed() on %d cases'
          % (len(WINDOW_CASES), len(ALLOW_CASES)))
    print('part 3: metadata-absent fallback holds for captured callee,18 variants and former return/overwrite positives')
    print('part 3: metadata-absent fallback holds for22 return shapes, including forged returns and caller-supplied-slot alias')
    caught = 0
    for k, (name, old, new) in enumerate(PART3_MUTANTS):
        if src.count(old) != 1:
            fail('part 3 mutant "%s": its anchor is not in guest_image_check.py exactly once; update the control' % name)
        cfails = image_check_units(load_image_check(src.replace(old, new), 'mutant%d' % k))
        if not cfails:
            fail('part 3 negative control not caught: %s' % name)
        print('part 3 negative control caught: %s: %s' % (name, cfails[0][:150]))
        caught += 1
    return caught


def main():
    reloc_words, c1 = part1()
    c2 = part2(reloc_words)
    c3 = part3()
    print('PASS home_guest_fixed_test: sources, relocation semantics and image-check units hold; negative controls '
          'caught: part 1 %d, part 2 %d, part 3 %d' % (c1, c2, c3))


if __name__ == '__main__':
    main()
