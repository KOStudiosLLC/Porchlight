#!/usr/bin/env python3
"""Home over a held game: does the Details page at its largest still leave the memory it must?

    home_details_budget_test.py [guesthw.elf, or the build's output folder]        (or HOME_BUILD=<the same>)

It reads a finished build of Home and needs no emulator. Without either it takes the one this tree was built to
(romsel_dsimenutheme/arm9/romsel_dsimenutheme-guesthw.elf). No build, or one of other sources than this tree's:
it says NOT RUN and ends with 77, which is neither passed nor failed.

What is added up, in bytes:
  the row     what Home has taken before the first Details, measured in the emulator (ROW)
  Details     reserve the opened case's store even when Home goes straight to the manual. The older sheet
              also needs a page picture. The wide tile page closes before the manual opens.
  the manual  the least tiles after borrowing unused tile page memory and the launch voice's place, the reader's own records, and what the reader could do without but Home should not: the two pictures
              of a turning page and the page on the lower screen
Not in it: the tiles beyond the least and the top picture out of the folder's room (the reader does without the first and is lent
the second), the options page (gives the page's picture back first, and runs alone) and the cheats (Home has no list of them).
The sizes come from the build; HG_HEAP_BUDGET_BYTES out of the image's header is the whole. FLOOR has to be left.

Every request for memory in the page's own files is listed below. One that is not, or is gone, is red: whoever adds it says here
what it takes and when. More taken by the row is only seen when ROW is measured again.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import collections
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme/arm9/source"
BUILT = ROOT / "romsel_dsimenutheme/arm9/romsel_dsimenutheme-guesthw.elf"
GDB = "/opt/devkitpro/devkitARM/bin/arm-none-eabi-gdb"
KB = 1024
NOT_RUN = 77

# Measured in the emulator on 7deadb389 (lane/n9-room; "memory Home", lanes/M2/out-t15): theme Hollow Knight, a clip playing, taken less
# what is free again at the end of the heap (2,967 less 98), after a look at a folder, whose first one makes 20 KB that stay (words[2],
# navTransition.cpp). The other themes take less: Persona 4 2,740, Relaxing Space 2,700, Yoshi 2,657, Doom 2,473, Persona 5 2,339.
# Before the clips' first sounds went (1fecf7ddd) it was 2,990, and n9 was red here: with the longest text a page was a cut, and the page
# on the lower screen never came. Since then both are there with 1,256 letters, seen in Hollow Knight, Persona 5, Relaxing Space, Doom.
# A long visit leaves more holes in the heap: a sum cannot see that, only a run.
ROW = 2869 * KB
# Beside it: what stayed unused of the heap's first piece (512 KB) because no request fitted there any more. Nobody can have it.
LOST = 24
# From "memory Home", 25 Dec 2026: 64 KB below which the reader gives the turning page back (ReaderRoom::Keep, gameCover.cpp), and
# LOST, rounded up. With other builds and themes LOST was 69 and 81: 145 is the number to want.
FLOOR = 90 * KB

PAGE = 256 * 192            # a page of text, one byte a dot
PICTURE = 256 * 192 * 2     # a screen, two bytes a dot
SIZES = {                   # name here: what the build is asked for
    "store": "sizeof('(anonymous namespace)::DetailsStore')",
    "inside": "sizeof('(anonymous namespace)::TrayArt')",
    "room": "HomeRoom::Bytes",
    "look": "sizeof('PageLook::Work')",
    "tiles": "sizeof(ManualTiles)",
    "tile": "ManualRoom::Piece",
    "least": "ManualTiles::LeastSlots",
    "reading": "ManualReading::Bytes",
    "cover_entry": "sizeof('(anonymous namespace)::CoverTile')",
}

# Every request for memory in the page's own files, as it is written there: (how often, what it is).
REQUESTS = {
    "gameCase.cpp": {
        "take(HomeRoom::Case)": (1, "the clips' room, which the row has"),
        "new Case()": (2, "the row: the two closed cases, made at the start"),
        "new (std::nothrow) DetailsStore": (2, "store"),       # one object: the second asks again after a run of the row has given its room back
        "new (std::nothrow) u32[FacePixels * 2]": (1, "only out of plenty (768 KB more must be free): never in Home"),
        "new (std::nothrow) u16[FacePixels * 2]": (1, "the case of before, not built"),
        "new (room) TrayArt": (1, "in the clips' room, which the row has"),
        "new (std::nothrow) TrayArt": (2, "beside the clips' room: a start from the row over a clip, not Details"),
        "new (std::nothrow) u16[CaseInside::Strip]": (1, "the row: 4 KB, once"),
        "new (std::nothrow) OldTray": (2, "124 KB for a lid that opens before the new inside is read; given back at that one's first picture (GIVEN)"),
        "new (std::nothrow) Ahead": (2, "one branch per build. Home drops read-ahead on entering Details"),
        "new (std::nothrow) CoverTile[40]": (1, "40 entries on the row, charged separately"),
        "new (std::nothrow) u64[Stack / 8]": (1, "the 8 KiB sway thread stack, charged separately"),
        "new (std::nothrow) u16[FacePixels]": (1, "flat cover production, menu only"),
        "malloc(b + 128 * 1024)": (1, "menu lid animation allocation probe, freed immediately"),
        "malloc(bytes)": (1, "menu lid animation, not compiled into Home"),
        "new (at) Room": (1, "placement in that same block"),
    },
    "gameOverview.cpp": {
        "new Said": (1, "the row: the page's words, kept"),
        "new (std::nothrow) u8[256 * 192]": (3, "the page's own picture; the second is the same after the options, the third is given back before"),
    },
    "gameCover.cpp": {
        "new (std::nothrow) u16[pixels]": (1, "the reader's own way to ask: tiles, turning page, top picture"),
        "take(size_t pixels, uint32_t keep, uint32_t hole = Keep)": (1, "that way itself: `keep` stays free in all, `hole` in one piece"),
        "take(ManualRoom::Piece / 2, keep)": (1, "the least tiles; more of them only while 64 KB stay untouched"),
        "take(256 * 192, ReaderRoom::Keep, ReaderRoom::Least)": (1, "the two pictures of a turning page"),
        "take(256 * 192, ReaderRoom::Least)": (1, "the top picture, only when the folder's room does not lend it"),
        "take(ManualReading::Bytes / 2, ReaderRoom::Keep, ReaderRoom::Least)": (1, "the page on the lower screen, asked for after the turn"),
        ".resize(by, scan.width, scan.height)": (1, "no memory: another size of the page on the lower screen"),
        "new(std::nothrow) ManualTiles": (1, "tiles"),
        "std::vector<GameCover::View> positions(std::max(2,pages))": (1, "small things: 20 bytes a page, 254 pages at most"),
        "std::vector<bool> positioned(std::max(2,pages),false)": (1, "small things"),
        "malloc(bytes)": (2, "cover scans from a file or an embedded picture, never beside the manual"),
        "new (std::nothrow) OwnBox::Reader": (1, "only while opening the embedded cover"),
        "take(HomeRoom::Reader)": (1, "optional clip loan, no credit taken"),
        "new (std::nothrow) Work": (1, "the look at the manual's cover: given back before the reader asks"),
        "new (std::nothrow) u16[256 * 192]": (4, "the menu's reader, and a scan's top picture in Home"),
    },
    "manualTiles.h": {
        "new(std::nothrow) uint16_t[Slots*TilePixels]": (1, "all the tiles at once: only where nobody lends any"),
        "new(std::nothrow) ManualPacked": (1, "10 KB for a packed page's tables, only where there is no page on the lower screen, which brings its own; without it the page is read in its two coarser sizes"),
    },
    "manualReading.h": {
        "new (memory) Memory()": (1, "in what the page on the lower screen was given"),
    },
    "homeRoom.h": {
        "memalign(32, Bytes)": (1, "the clips' room, which the row has"),
    },
}
# In the branch that draws the new inside, before it draws. Where the new inside cannot be had at all, the old tray stays and a page may be a cut.
GIVEN = r"if \(trayShown && trayArtReady\(\) && [^{]*\{ #if CASE_OLD_TRAY_APART if \(oldTray\) oldTrayGive\(\); #endif auto &a=\*trayArt;"
ASKS = re.compile(r"\bnew\b\s*(?:\([^()]*\)\s*)?[A-Za-z_][\w:]*\s*(?:\[[^\]]*\]|\(\))?|\b(?:malloc|memalign|calloc|realloc)\([^;{]*?\)|\bmake_(?:unique|shared)\s*<[^;]*?>"
                  r"|\bstd::vector\s*<[^;()]*>\s*[A-Za-z_]\w*\s*\([^;{]*?\)\s*(?=;)|\.(?:resize|reserve|assign)\s*\([^;{]*?\)\s*(?=;)|\btake\((?:HomeRoom::|[^;()]*(?:[kK]eep|Least)\b)[^;()]*\)")


def bare(text):
    """The text without its comments and the contents of its strings."""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', lambda m: '""' if m[0][0] == '"' else " ", text, flags=re.S)


def requests(src):
    """What the list above does not say, or says too often."""
    wrong = []
    for name, known in REQUESTS.items():
        found = collections.Counter(re.sub(r"\s+", " ", m).strip() for m in ASKS.findall(bare((src / name).read_text())))
        for ask in sorted(set(found) | set(known)):
            times = known.get(ask, (0, ""))[0]
            if found[ask] != times:
                wrong.append(f"{name}: `{ask}` stands there {found[ask]} times, the list says {times}: what does it take, and when?")
    return wrong


# What the heap never has of it: the next start's launch voice (homeGuestRuntime.h, HG_VOICE_KEEPS).
VOICE = int(re.search(r"#define HG_VOICE_KEEPS (0x[0-9A-Fa-f]+)u", (Path(__file__).resolve().parents[2] / "universal/home_guest/include/homeGuestRuntime.h").read_text())[1], 16)


def header(elf):
    """Home's whole working memory, out of the header the loader reads (homeGuestAbi.h: heapBudgetBytes, 0x20 into the image)."""
    with open(elf, "rb") as f:
        head = f.read(52)
        if head[:6] != b"\x7fELF\x01\x01":
            raise ValueError(f"{elf} is no 32-bit little-endian ELF")
        at, size, count = struct.unpack_from("<I", head, 32)[0], *struct.unpack_from("<HH", head, 46)
        f.seek(at)
        sections = [struct.unpack_from("<10I", f.read(size)) for _ in range(count)]
        first = next(s for s in sections if s[1] == 1 and s[2] & 2)       # the first loaded one with bytes in the file
        f.seek(first[4])
        if f.read(4) != MAGIC:
            raise ValueError(f"{elf} does not begin with Home's header")
        return first[4] + 0x20, struct.unpack("<I", (f.seek(first[4] + 0x20), f.read(4))[1])[0] - VOICE


def sizes(elf):
    args = [GDB, "-nx", "-batch"]
    for ask in SIZES.values():
        args += ["-ex", f"print {ask}"]
    r = subprocess.run(args + [str(elf)], capture_output=True, text=True)
    got = re.findall(r"^\$\d+ = (\d+)", r.stdout, re.M)
    if len(got) != len(SIZES):
        raise ValueError(f"the build does not know all of {', '.join(SIZES)}: {r.stderr.strip()[:300]}")
    return dict(zip(SIZES, map(int, got)))


# The page's words at their longest: 1,256 letters in 33 lines of 210 dots, the longest description of the 391 games of the test
# library (Super Princess Peach, read when ROW was measured, has 6). A line is a row of text (32 bytes and its letters, two bytes
# each) and 12 rows of 54 bytes in the strip that scrolls (navSheetText.cpp); 66 rows more are the view.
LINES, LETTERS = 33, 1256
TEXT = LINES * (32 + 12 * 54) + 66 * 54 + LETTERS * 2
SMALL = 8 * KB              # an open file and other blocks under 1 KB, measured: 1.4 KB; the reader's two lists of pages: 5 KB at 254 pages
MAGIC = b"HGI1"


def tiles_room(elf, src):
    """Only the wide Home build can reuse the tile page. Count whole pieces
    from the linked image, never a guessed offset or the optional clip loan.
    ROW already includes the folder that lends the saved top picture."""
    nm = Path(GDB).with_name("arm-none-eabi-nm")
    symbols = subprocess.check_output([nm, "-C", str(elf)], text=True)
    needed = (" T gameTiles(", " T ColdTilesLoan::ColdTilesLoan(", " T NavFolderPop::lend(")
    if " T gameOverview(" in symbols or any(symbol not in symbols for symbol in needed):
        return None
    bounds = re.findall(r"^([a-f0-9]+) [A-Za-z] (__coldpage_(?:tiles|files)_start)$", symbols, re.M)
    at = {name: int(value, 16) for value, name in bounds}
    if len(at) != 2 or at["__coldpage_files_start"] <= at["__coldpage_tiles_start"]:
        return None
    page = bare((src / "pages/pageGame.cpp").read_text())
    cover = bare((src / "gameCover.cpp").read_text())
    cold = bare((src / "coldPages.cpp").read_text())
    if ("bytes = __coldpage_files_start - __coldpage_tiles_start;" not in cold
            or "TileGo::leave(where, where == GamePage::Play)" not in page
            or "const ColdTilesLoan pagesLoan(pages > 0)" not in cover
            or "spare.borrow(pagesFree," not in cover
            or "const FolderLoan folder(pages > 0 && !saved)" not in cover):
        return None
    return at["__coldpage_files_start"] - at["__coldpage_tiles_start"]


def voice_room(src):
    """What the launch voice's place lends to the tiles while a manual is open: after the tile page, before the first one out of the heap."""
    cover = re.sub(r"\s+", " ", bare((src / "gameCover.cpp").read_text()))
    lent = ("const VoiceLoan voice(room && pages && !covers, spare.tiles < ManualTiles::LeastSlots); spare.borrow(voice.at, HG_VOICE_KEEPS);",
            "spare.grow(ManualTiles::LeastSlots, ReaderRoom::Least);")
    at = [cover.find(x) for x in lent]
    return VOICE if 0 <= at[0] < at[1] and "homeAheadGive();" in cover else 0


def beside(size, room, voice=0):
    """A wide tile page, the launch voice and the manual use the same memory at different times."""
    borrowed = min(size["least"], max(0, room or 0) // size["tile"] + voice // size["tile"])
    return {"the opened case reserve": size["store"], "the old sheet picture": PAGE if room is None else 0,
            "cover entries": 40 * size["cover_entry"], "sway stack": 8 * KB,
            "words": TEXT, "small things": SMALL, "tiles from heap": (size["least"] - borrowed) * size["tile"],
            "the reader's records": size["tiles"], "the two pictures of a turning page": 2 * PICTURE,
            "the page on the lower screen": size["reading"]}


def judge(elf, src=SRC, say=print):
    """The reasons why it is red; none: it passes."""
    red = requests(src)
    size, (_, whole) = sizes(elf), header(elf)
    case = bare((src / "gameCase.cpp").read_text())
    if "constexpr u32 Stack = 8192;" not in case or "roomGiven = true; aheadGoes();" not in case:
        red.append("check the sway stack and the lifetime of the read-ahead buffers")
    if size["inside"] > size["room"]:
        red.append(f"the inside of the case ({size['inside']:,} B) no longer lies in the clips' room ({size['room']:,} B)")
    if not re.search(GIVEN, re.sub(r"\s+", " ", bare((src / "gameCase.cpp").read_text()))):
        red.append("a case opened in a hurry keeps its old tray, 124 KB, beside the manual: it has to go when the new inside is drawn")
    room = tiles_room(elf, src)
    voice = voice_room(src)
    parts = beside(size, room, voice)
    say(f"  released tile page: {room or 0:,} bytes, {min(size['least'], (room or 0) // size['tile'])} whole tiles; the launch voice's place: {voice // size['tile']} more")
    left = whole - ROW - sum(parts.values())
    say(f"the manual open, on both screens, its pages turning: {left / KB:,.0f} KB left of {whole // KB:,} (at least {FLOOR // KB})")
    say(f"  the row {ROW // KB:,}" + "".join(f", {name} {n / KB:,.0f}" for name, n in parts.items()) + " KB")
    if left < FLOOR:
        red.append(f"only {left / KB:,.0f} KB are left, {FLOOR // KB} must be")
    return red


def planted(elf, work):
    """Six real faults, each in a copy; every one has to be red, and for its own reason."""
    small = work / "small.elf"
    shutil.copyfile(elf, small)
    at, whole = header(elf)
    with open(small, "r+b") as f:
        f.seek(at)
        f.write(struct.pack("<I", whole + VOICE - 208 * KB))
    yield "Home with the 208 KB less it had until 25 December", judge(small, say=lambda _: None), "KB are left"

    # The size stands in the copy's own description of the class. The same four bytes mean something else in other places, so
    # they are changed one place at a time, until the build answers with the new size and with all the others as they were.
    big, size, more = work / "big.elf", sizes(elf), 96 * KB
    what, data, old = f"a store of the opened case {more // KB} KB larger", Path(elf).read_bytes(), struct.pack("<I", sizes(elf)["store"])
    shutil.copyfile(elf, big)
    for hit in re.finditer(re.escape(old), data):
        with open(big, "r+b") as f:
            f.seek(hit.start())
            f.write(struct.pack("<I", size["store"] + more))
        try:
            found = sizes(big) == {**size, "store": size["store"] + more}
        except ValueError:
            found = False
        if found:
            yield what, judge(big, say=lambda _: None), "KB are left"
            break
        with open(big, "r+b") as f:
            f.seek(hit.start())
            f.write(old)
    else:
        yield what, ["its size was not found in the build"], "KB are left"

    src = work / "source"
    src.mkdir()
    for name in REQUESTS:
        shutil.copyfile(SRC / name, src / name)
    (src / "pages").mkdir()
    for name in ("pages/pageGame.cpp", "coldPages.cpp"):
        shutil.copyfile(SRC / name, src / name)
    case = (src / "gameCase.cpp").read_text()
    (src / "gameCase.cpp").write_text(case + "\nstatic u16 *const shade = new (std::nothrow) u16[256 * 192];\n")
    yield "one more screen asked for by the case", judge(elf, src, say=lambda _: None), "what does it take"
    (src / "gameCase.cpp").write_text(case.replace("if (oldTray) oldTrayGive();", ""))
    yield "the old tray kept", judge(elf, src, say=lambda _: None), "keeps its old tray"
    (src / "gameCase.cpp").write_text(case)
    cover = (src / "gameCover.cpp").read_text()
    (src / "gameCover.cpp").write_text(cover.replace("spare.borrow(pagesFree,", "spare.borrow(nullptr,"))
    yield "manual no longer borrows the tile page", judge(elf, src, say=lambda _: None), "KB are left"
    (src / "gameCover.cpp").write_text(cover.replace("spare.borrow(voice.at,", "spare.borrow(nullptr,"))
    yield "manual no longer borrows the launch voice's place", judge(elf, src, say=lambda _: None), "KB are left"


def not_run(why):
    print(f"NOT RUN: {why}")
    sys.exit(NOT_RUN)


def main():
    if len(sys.argv) > 2 or sys.argv[1:2] in (["-h"], ["--help"]):
        sys.exit(__doc__)
    given = sys.argv[1] if sys.argv[1:] else os.environ.get("HOME_BUILD", "")
    elf = Path(given or BUILT)
    if elf.is_dir():
        elf = elf / "guesthw.elf"
    if not elf.is_file():
        not_run(f"no finished build of Home at {elf}")
    if not Path(GDB).is_file():
        not_run(f"the sizes are read with {GDB}, which this machine does not have")
    # The sizes hang on more than the five files (HG_HEAP_BUDGET_BYTES stands in a Makefile): all that Home is built from has to be
    # what the build was made of.
    parts = ["romsel_dsimenutheme", "universal"]
    info = elf.parent / "BUILD-INFO"        # build-hw.sh: "commit <hash>", "tree clean"
    commit = re.search(r"^commit ([0-9a-f]{40})$", info.read_text(), re.M) if info.is_file() else None
    if commit:
        other = subprocess.run(["git", "-C", str(ROOT), "diff", "--name-only", commit[1], "--", *parts],
                               capture_output=True, text=True)
        if other.returncode or other.stdout.strip():
            not_run(f"the build is of {commit[1][:9]}, and this tree has other sources: "
                    + (" ".join(other.stdout.split()[:6]) or "that commit is not in it"))
        if "\ntree clean\n" not in info.read_text():
            not_run(f"the build is of {commit[1][:9]} and of changes that were not committed")
    else:
        files = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--", *parts], capture_output=True, text=True).stdout.split("\0")
        newer = [f for f in files if f and (ROOT / f).is_file() and (ROOT / f).stat().st_mtime > elf.stat().st_mtime]
        if newer or not any(files):
            not_run(f"the build is older than {' '.join(newer[:6]) or 'git can say'}: build this tree first")
    red = judge(elf)
    for why in red:
        print("FAIL:", why)
    if red:
        sys.exit(1)
    missed = 0
    with tempfile.TemporaryDirectory() as td:
        for what, why, wanted in planted(elf, Path(td)):
            caught = [w for w in why if wanted in w]
            print(f"  planted fault, {what}: " + (f"red as it must be ({caught[0][:110]})" if caught else f"NOT CAUGHT {why[:1]}"))
            missed += not caught
    if missed:
        sys.exit("FAIL: a planted fault was not caught")
    print(f"PASS: Details at its largest leaves Home the memory it must, from the row measured under one theme (Hollow Knight, {LOST} KB lost in "
          "the heap); all planted faults caught")


if __name__ == "__main__":
    main()
