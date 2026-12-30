#!/usr/bin/env python3
"""Fail when a built ARM9 image spends its memory budget.

Two images, six lines (tools/cold-pages/memory-budget.json):

  resident    normal and Home guest: every allocated section that is not
              zero-filled (code, read-only and initialised data, fixed boot
              sections). INFO cold pages do not count. Round 1's line.
  DS-mode     normal: everything the linker places in main RAM between ORIGIN(main) = 0x02001000 and
              its "DS-mode sections overflow DS ARM9 memory size (3.5 MB)" check
              at 0x02380000 - code, data, BSS, cold pages and alignment. Read
              as the linker's own location counter at that check
              (__heap_start_ntr) or the end of the last section placed there,
              whichever is later; DSi-only .twl* sections do not count.
  guest total Home guest: resident + zero-filled + cold pages (the arena image
              and what it takes of the lent card cache).
  data        every image: no initialised-data object over data_object_max_bytes
              unless memory-budget.json allows it by name, at most its size.
              A buffer or cache that big belongs in BSS or on the heap; one
              non-zero default member puts a whole object in .data (the 87 KB
              tray cache did, 2026-09-25), where it costs the image and Home's
              copy at every entry as well.
  one copy    every image: no read-only table of const_copy_min_bytes or more
              is in the image twice (the same bytes at two addresses) unless
              memory-budget.json allows it by name. A table defined static
              const in a header gets a copy in every file that includes it.
  menu room   normal image, DSi mode: under each theme of memory-budget.json
              menu_room, the largest piece of memory left at the tightest place
              of a visit must stay at least least_piece_bytes (200 KiB), and the
              covers' store at least least_covers. Worked out from the image: it
              starts its working memory at __heap_start_twl, and navInit()
              (navCatalogue.cpp) keeps navMenuReserveBytes beside the store. What
              a theme takes before the store and what a visit takes after it are
              measured in the emulator and written in menu_room; code that takes
              more memory at run time is only seen when they are measured again.

The section headers and symbols are read directly (no binutils needed), so
the verdict is the same on every host.
"""
import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

MAIN_ORIGIN = 0x02001000          # Calico ds9.ld: main : ORIGIN = 0x2001000
DS_MODE_CHECK = 0x02380000        # Calico ds9.ld: ASSERT( . <= 0x2380000, ... 3.5 MB)
MAIN_RAM = (0x02000000, 0x02400000)
SHT_SYMTAB, SHT_NOBITS, SHF_WRITE, SHF_ALLOC = 2, 8, 0x1, 0x2
STT_OBJECT = 1


class Image:
    def __init__(self, path):
        self.path = str(path)
        d = Path(path).read_bytes()
        if len(d) < 52 or d[:7] != b"\x7fELF\x01\x01\x01":
            raise ValueError(f"{path}: not a little-endian ELF32 image")
        if struct.unpack_from("<H", d, 18)[0] != 40:
            raise ValueError(f"{path}: not an ARM image")
        shoff = struct.unpack_from("<I", d, 32)[0]
        entsize, count, shstrndx = struct.unpack_from("<HHH", d, 46)
        if entsize < 40 or not count or shoff + entsize * count > len(d):
            raise ValueError(f"{path}: missing or truncated section table")
        raw = [struct.unpack_from("<IIIIIIIIII", d, shoff + entsize * i) for i in range(count)]
        names = raw[shstrndx][4] if shstrndx < count else None

        def name(off, base):
            end = d.index(b"\0", base + off)
            return d[base + off:end].decode("latin-1")
        self.sections = []
        for r in raw:
            self.sections.append(dict(name=name(r[0], names) if names is not None else "", type=r[1], flags=r[2],
                                      addr=r[3], offset=r[4], size=r[5], link=r[6]))
        self.data = d
        self.symbols = {}
        self.sized = []   # (name, size, section index) of every symbol with a size
        self.objects = []   # (name, address, size, section index) of every sized data object
        for s in self.sections:
            if s["type"] != SHT_SYMTAB:
                continue
            strbase = self.sections[s["link"]]["offset"]
            for i in range(s["size"] // 16):
                st_name, st_value, st_size, st_info, _, st_shndx = struct.unpack_from("<IIIBBH", d, s["offset"] + i * 16)
                if st_name:
                    sym = name(st_name, strbase)
                    self.symbols.setdefault(sym, st_value)
                    if st_size:
                        self.sized.append((sym, st_size, st_shndx))
                        if st_info & 0xF == STT_OBJECT:
                            self.objects.append((sym, st_value, st_size, st_shndx))

    def alloc(self):
        return [s for s in self.sections if s["flags"] & SHF_ALLOC and s["size"]]

    def cold(self):
        # Cold pages: .cold.pages, an INFO section (not allocated) loaded from NitroFS.
        return [s for s in self.sections if s["name"].startswith((".cold.pages", ".cold.start")) and not s["flags"] & SHF_ALLOC and s["size"]]

    def resident(self):
        return sum(s["size"] for s in self.alloc() if s["type"] != SHT_NOBITS)

    def zero_filled(self):
        return sum(s["size"] for s in self.alloc() if s["type"] == SHT_NOBITS)

    def cold_bytes(self):
        return sum(s["size"] for s in self.cold())

    def data_objects(self, over):
        """(name, size, section) of each initialised-data object larger than `over`:
        a symbol in an allocated, writable section that is not zero-filled."""
        out, seen = [], set()
        for sym, size, shndx in self.sized:
            if size <= over or shndx >= len(self.sections) or (sym, size) in seen:
                continue
            sec = self.sections[shndx]
            if sec["flags"] & SHF_ALLOC and sec["flags"] & SHF_WRITE and sec["type"] != SHT_NOBITS:
                out.append((sym, size, sec["name"]))
                seen.add((sym, size))
        return sorted(out, key=lambda r: -r[1])

    def const_copies(self, minimum):
        """[(size, names, copies)] for each read-only table of `minimum` bytes or more whose
        bytes are in the image at more than one address. Read-only: an allocated, loaded,
        non-writable section (Calico links .rodata into .main with the code)."""
        where = {}
        for sym, addr, size, shndx in self.objects:
            if size < minimum or shndx >= len(self.sections):
                continue
            sec = self.sections[shndx]
            if not sec["flags"] & SHF_ALLOC or sec["flags"] & SHF_WRITE or sec["type"] == SHT_NOBITS:
                continue
            off = sec["offset"] + addr - sec["addr"]
            if addr < sec["addr"] or off + size > sec["offset"] + sec["size"]:
                continue
            key = (size, hashlib.sha1(self.data[off:off + size]).digest())
            where.setdefault(key, {}).setdefault(addr, set()).add(sym)
        out = []
        for (size, _), at in where.items():
            if len(at) > 1:
                out.append((size, sorted(set().union(*at.values())), len(at)))
        return sorted(out, key=lambda r: -r[0] * (r[2] - 1))

    def word(self, symbol):
        """The 32-bit value a read-only or initialised object holds in the image."""
        addr = self.symbols.get(symbol)
        for s in self.alloc():
            if addr is not None and s["type"] != SHT_NOBITS and s["addr"] <= addr <= s["addr"] + s["size"] - 4:
                return struct.unpack_from("<I", self.data, s["offset"] + addr - s["addr"])[0]
        raise ValueError(f"{self.path}: no value for {symbol} in the image")

    def ds_mode_end(self):
        """End of the DS-mode sections, where the linker checks 0x02380000."""
        ends = [s["addr"] + s["size"] for s in self.alloc() + self.cold()
                if MAIN_RAM[0] <= s["addr"] < MAIN_RAM[1] and not s["name"].startswith(".twl")]
        heap = self.symbols.get("__heap_start_ntr")
        if heap is not None and MAIN_RAM[0] <= heap < MAIN_RAM[1]:
            ends.append(heap)
        if not ends:
            raise ValueError("no section in DS-mode main RAM (is this the Home guest?)")
        return max(ends)

    def ds_mode_bytes(self):
        return self.ds_mode_end() - MAIN_ORIGIN


def kib(n):
    return f"{n / 1024:,.1f} KiB"


def line(label, what, actual, limit):
    margin = limit - actual
    print(f"menu-fit: {label} {what} {actual:,} B / {limit:,} B ({margin / 1024:+,.1f} KiB margin)")
    if actual > limit:
        print(f"menu-fit: FAIL {label} {what} exceeds its budget by {actual - limit:,} B")
        return False
    return True


def store(free, reserve, room):
    """navInit()'s choice: (covers kept, bytes left beside the store). Covers go one by one; below least_covers the store falls a tier."""
    avail, one = free - reserve, room["cover_bytes"]
    less = max(0, -(-(room["whole_store_bytes"] - avail) // one))
    return room["whole_store_covers"] - less, free - room["whole_store_bytes"] + less * one


def menu_room(img, room):
    """The largest piece left under each theme that was measured, for this image."""
    ok = True
    grown = img.symbols["__heap_start_twl"] - room["measured_heap_start"]
    reserve = img.word("navMenuReserveBytes")
    for theme, m in room["themes"].items():
        # When it was measured the store still held the clips' first sounds, 256 KB more.
        _, left_then = store(m["free_before_store"], room["measured_reserve_bytes"], dict(room, whole_store_bytes=room["measured_store_bytes"]))
        covers, left = store(m["free_before_store"] - grown, reserve, room)
        piece = left - (left_then - m["least_piece"])
        print(f"menu-fit: menu room under {theme}: {covers} covers, largest piece at the tightest place {piece:,} B "
              f"(least {room['least_piece_bytes']:,} B)")
        if covers < room["least_covers"]:
            print(f"menu-fit: FAIL menu room under {theme}: the covers' store falls below {room['least_covers']} covers. The image or "
                  f"the reserve grew by more than the store can give up")
            ok = False
        elif piece < room["least_piece_bytes"]:
            print(f"menu-fit: FAIL menu room under {theme}: {piece:,} B in one piece is less than {room['least_piece_bytes']:,} B. "
                  f"Give navMenuReserveBytes (navCatalogue.cpp) more, or let the visit take less and measure it again")
            ok = False
    return ok


def check(normal, guest, budget):
    ok = True
    n, g = Image(normal), Image(guest)
    ok &= line("normal", "resident", n.resident(), budget["normal_resident_max_bytes"])
    ok &= line("Home guest", "resident", g.resident(), budget["home_guest_resident_max_bytes"])
    ok &= line("normal", "DS-mode sections", n.ds_mode_bytes(), budget["normal_ds_mode_max_bytes"])
    gt = g.resident() + g.zero_filled() + g.cold_bytes()
    ok &= line("Home guest", "total", gt, budget["home_guest_total_max_bytes"])
    for label, img in (("normal", n),):
        free = DS_MODE_CHECK - img.ds_mode_end()
        print(f"menu-fit: {label} ends at 0x{img.ds_mode_end():08X}, {kib(free)} under the linker's 3.5 MB check")
    ok &= menu_room(n, budget["menu_room"])
    over, allowed = budget["data_object_max_bytes"], budget["data_objects_allowed"]
    for label, img in (("normal", n), ("Home guest", g)):
        big = img.data_objects(over)
        for sym, size, sec in big:
            if sym not in allowed:
                print(f"menu-fit: FAIL {label} data: {sym} ({size:,} B) is initialised data ({sec}). A buffer or "
                      f"cache this big belongs in BSS or on the heap: give every field a zero default (one non-zero "
                      f"default member puts the whole object in .data), or allow it in memory-budget.json "
                      f"data_objects_allowed with the reason")
                ok = False
            elif size > allowed[sym]:
                print(f"menu-fit: FAIL {label} data: {sym} grew to {size:,} B of initialised data, over the "
                      f"{allowed[sym]:,} B memory-budget.json allows it")
                ok = False
        print(f"menu-fit: {label} initialised-data objects over {over:,} B: "
              + (", ".join(f"{sym} {size:,} B" for sym, size, _ in big) if big else "none"))
    least, allowed_copies = budget["const_copy_min_bytes"], budget["const_copies_allowed"]
    for label, img in (("normal", n), ("Home guest", g)):
        copies = img.const_copies(least)
        for size, names, count in copies:
            if not any(sym in allowed_copies for sym in names):
                print(f"menu-fit: FAIL {label} one copy: {', '.join(names)} ({size:,} B) is in the image {count} times "
                      f"({size * (count - 1):,} B spent twice). A table defined static const in a header gets a copy in "
                      f"every file that includes it: define it once in a .cpp and declare it extern in the header, or "
                      f"allow it in memory-budget.json const_copies_allowed with the reason")
                ok = False
        print(f"menu-fit: {label} read-only tables of {least:,} B or more in more than one copy: "
              + (", ".join(f"{names[0]} {size:,} B x{count}" for size, names, count in copies) if copies else "none"))
    if ok:
        print("PASS menu-fit: both built ARM9 images fit their resident, whole-image, menu-room, data and one-copy budgets")
    return ok


def load_budget(path):
    budget = json.loads(Path(path).read_text())
    if budget.get("schema") != 2:
        raise ValueError(f"{path}: unknown budget schema {budget.get('schema')}")
    keys = ("normal_resident_max_bytes", "home_guest_resident_max_bytes", "ds_mode_ceiling_bytes",
            "normal_ds_mode_max_bytes", "home_guest_total_max_bytes",
            "home_guest_total_ceiling_bytes", "home_arena_ceiling_bytes")
    for key in keys:
        if type(budget.get(key)) is not int or budget[key] <= 0:
            raise ValueError(f"{path}: invalid {key}")
    if budget["ds_mode_ceiling_bytes"] != DS_MODE_CHECK - MAIN_ORIGIN:
        raise ValueError(f"{path}: ds_mode_ceiling_bytes is not the linker's 0x{DS_MODE_CHECK:08X} - 0x{MAIN_ORIGIN:08X}")
    for key in ("normal_ds_mode_max_bytes",):
        if budget[key] > budget["ds_mode_ceiling_bytes"]:
            raise ValueError(f"{path}: {key} is above the linker's own DS-mode line")
    # Only Home lies in the arena; the menu is an image of its own, its program a part of what the DS-mode line holds.
    if budget["home_guest_resident_max_bytes"] > budget["home_arena_ceiling_bytes"]:
        raise ValueError(f"{path}: home_guest_resident_max_bytes is above the Home arena ceiling")
    if budget["normal_resident_max_bytes"] > budget["normal_ds_mode_max_bytes"]:
        raise ValueError(f"{path}: normal_resident_max_bytes is above the normal image's DS-mode line")
    if budget["home_guest_total_max_bytes"] > budget["home_guest_total_ceiling_bytes"]:
        raise ValueError(f"{path}: home_guest_total_max_bytes is above its ceiling")
    if type(budget.get("data_object_max_bytes")) is not int or budget["data_object_max_bytes"] <= 0:
        raise ValueError(f"{path}: invalid data_object_max_bytes")
    allowed = budget.get("data_objects_allowed")
    if not isinstance(allowed, dict) or any(type(v) is not int or v <= 0 for v in allowed.values()):
        raise ValueError(f"{path}: invalid data_objects_allowed")
    why = budget.get("data_objects_why", {})
    missing = [k for k in allowed if not why.get(k)]
    if missing:
        raise ValueError(f"{path}: data_objects_allowed without a reason in data_objects_why: {', '.join(missing)}")
    if type(budget.get("const_copy_min_bytes")) is not int or budget["const_copy_min_bytes"] <= 0:
        raise ValueError(f"{path}: invalid const_copy_min_bytes")
    room = budget.get("menu_room")
    keys = ("least_piece_bytes", "least_covers", "measured_heap_start", "measured_reserve_bytes", "cover_bytes",
            "whole_store_covers", "whole_store_bytes")
    if not isinstance(room, dict) or any(type(room.get(k)) is not int or room[k] <= 0 for k in keys):
        raise ValueError(f"{path}: invalid menu_room")
    themes = room.get("themes")
    if not isinstance(themes, dict) or not themes or any(type(m.get(k)) is not int or m[k] <= 0 for m in themes.values()
                                                         for k in ("free_before_store", "least_piece")):
        raise ValueError(f"{path}: menu_room without a measured theme")
    copies = budget.get("const_copies_allowed")
    if not isinstance(copies, dict):
        raise ValueError(f"{path}: invalid const_copies_allowed")
    copies_why = budget.get("const_copies_why", {})
    missing = [k for k in copies if not copies_why.get(k)]
    if missing:
        raise ValueError(f"{path}: const_copies_allowed without a reason in const_copies_why: {', '.join(missing)}")
    return budget


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--normal", required=True, type=Path)
    parser.add_argument("--guest", required=True, type=Path)
    parser.add_argument("--budget", type=Path, default=Path(__file__).with_name("memory-budget.json"))
    args = parser.parse_args()
    try:
        return 0 if check(args.normal, args.guest, load_budget(args.budget)) else 1
    except (OSError, ValueError, KeyError, IndexError, struct.error) as exc:
        print(f"menu-fit: FAIL cannot check the built images: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
