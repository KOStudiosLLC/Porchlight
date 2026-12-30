#!/usr/bin/env python3
"""Build both ARM9 images, enforce the memory budget, and prove each line bites.

Images: the normal menu and the Home guest. Lines (tools/cold-pages/memory-budget.json,
read by tools/cold-pages/check-memory-budget.py): resident for normal and guest; the
DS-mode sections the linker checks at 3.5 MB for normal; the guest's whole image.

Negative controls: for each of the four lines, a copy of the ELF padded one
byte past that line must be rejected with that line's message. Resident and
guest-total padding is a loadable section; DS-mode padding is an allocated
section placed exactly where the DS-mode sections end. The initialised-data
line (no object over data_object_max_bytes in .data unless allowed by name):
a copy of the normal ELF whose largest zero-filled object is re-homed into
.main.rw must be rejected (the 87 KB tray cache became .data that way on
2026-09-25), and so must the real image against a budget that allows its
largest one byte less than its size. The one-copy line (no read-only table of
const_copy_min_bytes or more in the image twice): a copy of the normal
ELF with the smallest such table's bytes written over the start of
the largest (its symbol cut to that size) - the same table at two addresses,
as a static const table in a header included by two files was - must be
rejected. The menu-room line (200 KiB in one piece under the heaviest theme):
a copy of the normal ELF that keeps so much less beside the covers' store that
one byte is missing must be rejected, and so must one whose working memory
starts so much later that the store would fall below its least covers.

The ceilings of the budget file itself are tried first, without a build: a Home
line above the Home arena must be refused, the menu's may be above it (the menu
never lies there) but not above its own DS-mode line.

MENU_FIT_IMAGES=<folder with menu9.elf, guesthw.elf> checks these
finished images instead of building.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import contextlib
import io
import struct
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MENU = ROOT / "romsel_dsimenutheme"
CHECK = ROOT / "tools/cold-pages/check-memory-budget.py"
BUDGET = ROOT / "tools/cold-pages/memory-budget.json"
NORMAL = MENU / "romsel_dsimenutheme.arm9.elf"
GUEST = MENU / "arm9/romsel_dsimenutheme-guesthw.elf"   # the Home that ships


def run(args, *, env=None, what=None):
    proc = subprocess.run(args, cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT)
    if proc.returncode:
        lines = proc.stdout.splitlines()
        overflow = [l for l in lines if "overflow" in l or "Error:" in l]
        print(f"menu-fit: FAIL {what or 'command'}: " + " ".join(map(str, args)))
        if overflow:
            print("menu-fit: the linker says: " + overflow[0].split("ld: ", 1)[-1])
        print("\n".join(lines[-35:]), flush=True)
        raise RuntimeError(f"exit {proc.returncode}")
    return proc.stdout


def ceilings():
    load = runpy.run_path(str(CHECK))["load_budget"]
    real = json.loads(BUDGET.read_text())
    arena, whole = real["home_arena_ceiling_bytes"], real["normal_ds_mode_max_bytes"]
    with tempfile.TemporaryDirectory(prefix="menu-fit-budget-") as scratch:
        path = Path(scratch) / "budget.json"

        def refused(**changed):
            path.write_text(json.dumps({**real, **changed}))
            try:
                load(path)
            except ValueError as exc:
                return str(exc)
            return ""

        for changed, says in (({}, ""), ({"home_guest_resident_max_bytes": arena}, ""),
                              ({"home_guest_resident_max_bytes": arena + 1}, "home_guest_resident_max_bytes is above the Home arena ceiling"),
                              ({"normal_resident_max_bytes": arena + 1}, ""), ({"normal_resident_max_bytes": whole}, ""),
                              ({"normal_resident_max_bytes": whole + 1}, "normal_resident_max_bytes is above the normal image's DS-mode line")):
            got = refused(**changed)
            if (says not in got) if says else got:
                raise RuntimeError(f"budget with {changed}: expected {says or 'no refusal'!r}, got {got!r}")
    print("menu-fit: a Home line above the Home arena is refused, a menu line only above its own DS-mode line")


def main():
    global NORMAL, GUEST
    ceilings()
    env = os.environ.copy()
    devkitpro = Path(env.get("DEVKITPRO", "/opt/devkitpro"))
    env["DEVKITPRO"] = str(devkitpro)
    env["DEVKITARM"] = str(devkitpro / "devkitARM")
    env["PATH"] = f"{devkitpro}/devkitARM/bin:{devkitpro}/tools/bin:" + env.get("PATH", "")
    # sdk.mk explicitly refuses DEVKITPRO/calico: it is not the isolated pin.
    candidates = [env.get("CUT_CANDIDATE_CALICO"), env.get("CALICO")]
    calico = next((x for x in candidates if x and (Path(x) / "include").is_dir()), None)
    built = env.get("MENU_FIT_IMAGES")
    if built:
        NORMAL, GUEST = (Path(built).resolve() / n for n in ("menu9.elf", "guesthw.elf"))
    if not calico and not built:
        raise RuntimeError("no Calico SDK found; set CUT_CANDIDATE_CALICO or CALICO")

    # The cutter already builds normal; repeating make binds a direct guard run
    # to today's source as well. The guest has its own build folder.
    budget = json.loads(BUDGET.read_text())
    for label, args in () if built else (("normal", ["-C", str(MENU)]), ("Home guest", ["-C", str(MENU / "arm9"), "HOME_GUEST=1", "HOME_GUEST_HW=1", "HG_HARDWARE_SESSION=1", "HG_SAYS_ABI_MINOR=7"])):
        print(f"menu-fit: building {label}", flush=True)
        run(["make", *args, f"CALICO={calico}", "-j1"], env=env, what=f"{label} build (it must link)")
    if built:
        print(f"menu-fit: finished images from {built}", flush=True)
    good = subprocess.run([sys.executable, str(CHECK), "--normal", str(NORMAL),
                           "--guest", str(GUEST)], text=True, capture_output=True)
    print(good.stdout, end="")
    if good.returncode:
        print(good.stderr, end="", file=sys.stderr)
        raise RuntimeError("an unmodified build is over its budget")

    Image = runpy.run_path(str(CHECK))["Image"]
    objcopy = str(devkitpro / "devkitARM/bin/arm-none-eabi-objcopy")
    images = {"normal": NORMAL, "Home guest": GUEST}
    controls = (
        # label, image, line key, measured size, message, where the padding goes
        ("normal", "resident", "normal_resident_max_bytes", lambda i: i.resident(), None),
        ("Home guest", "resident", "home_guest_resident_max_bytes", lambda i: i.resident(), None),
        ("normal", "DS-mode sections", "normal_ds_mode_max_bytes", lambda i: i.ds_mode_bytes(), lambda i: i.ds_mode_end()),
        ("Home guest", "total", "home_guest_total_max_bytes",
         lambda i: i.resident() + i.zero_filled() + i.cold_bytes(), None),
    )
    rejected = 0
    with tempfile.TemporaryDirectory(prefix="menu-fit-negative-") as scratch:
        scratch = Path(scratch)
        for n, (label, what, key, measure, place) in enumerate(controls):
            original = images[label]
            img = Image(original)
            pad = budget[key] - measure(img) + 1
            if pad <= 0:
                raise RuntimeError(f"{label} {what} is already over budget; cannot form its negative control")
            padding = scratch / f"padding{n}.bin"
            with padding.open("wb") as output:
                output.truncate(pad)
            padded = scratch / f"padded{n}.elf"
            args = [objcopy, "--add-section", f".menu_fit_padding={padding}",
                    "--set-section-flags", ".menu_fit_padding=alloc,load,readonly,data"]
            if place:
                args += ["--change-section-address", f".menu_fit_padding=0x{place(img):08X}"]
            run(args + [str(original), str(padded)], env=env, what="objcopy")
            chosen = {k: (padded if k == label else v) for k, v in images.items()}
            if place and measure(Image(padded)) != budget[key] + 1:
                raise RuntimeError(f"{label} padded image does not end one byte past its {what} line")
            negative = subprocess.run([sys.executable, str(CHECK), "--normal", str(chosen["normal"]),
                                       "--guest", str(chosen["Home guest"])],
                                      text=True, capture_output=True)
            if negative.returncode != 1 or f"FAIL {label} {what} exceeds" not in negative.stdout:
                raise RuntimeError(f"{label} {what}: padded ELF was not rejected: {negative.stdout} {negative.stderr}")
            print(f"menu-fit: padded {label} image by {pad:,} B (one byte past its {what} line): rejected")
            rejected += 1

        # The data line. 1: the largest zero-filled object of the normal image
        # re-homed into initialised data (its symbol's section index patched).
        img = Image(NORMAL)
        rw = next(i for i, sec in enumerate(img.sections) if sec["name"] == ".main.rw")
        nobits = {i for i, sec in enumerate(img.sections) if sec["type"] == 8 and sec["flags"] & 2}
        victim = max((r for r in img.sized if r[2] in nobits), key=lambda r: r[1])
        data = bytearray(NORMAL.read_bytes())
        patched = 0
        for sec in img.sections:
            if sec["type"] != 2:
                continue
            strbase = img.sections[sec["link"]]["offset"]
            for i in range(sec["size"] // 16):
                off = sec["offset"] + i * 16
                st_name, _, st_size, _, _, st_shndx = struct.unpack_from("<IIIBBH", data, off)
                if st_shndx in nobits and st_size == victim[1] and st_name and \
                        data[strbase + st_name:data.index(b"\0", strbase + st_name)].decode("latin-1") == victim[0]:
                    struct.pack_into("<H", data, off + 14, rw)
                    patched += 1
        if not patched:
            raise RuntimeError(f"could not re-home {victim[0]} for the data control")
        moved = scratch / "normal-data.elf"
        moved.write_bytes(bytes(data))
        negative = subprocess.run([sys.executable, str(CHECK), "--normal", str(moved),
                                   "--guest", str(GUEST)], text=True, capture_output=True)
        if negative.returncode != 1 or f"FAIL normal data: {victim[0]} ({victim[1]:,} B) is initialised data" not in negative.stdout:
            raise RuntimeError(f"a {victim[1]:,} B object in .data was not rejected: {negative.stdout} {negative.stderr}")
        print(f"menu-fit: normal image with {victim[0]} ({victim[1]:,} B) moved into .main.rw: rejected")
        # 2: an allowed object one byte over what the budget allows.
        tight = json.loads(BUDGET.read_text())
        # When the real build has no large initialized object, use the oversized copy above.
        subject = NORMAL if Image(NORMAL).data_objects(budget["data_object_max_bytes"]) else moved
        allowed, size, _ = Image(subject).data_objects(budget["data_object_max_bytes"])[0]
        tight["data_objects_allowed"][allowed] = size - 1
        tight["data_objects_why"][allowed] = "Test only. The planted object is one byte too large."
        tight_path = scratch / "budget-tight.json"
        tight_path.write_text(json.dumps(tight))
        negative = subprocess.run([sys.executable, str(CHECK), "--normal", str(subject),
                                   "--guest", str(GUEST), "--budget", str(tight_path)], text=True, capture_output=True)
        if negative.returncode != 1 or f"FAIL normal data: {allowed} grew to" not in negative.stdout:
            raise RuntimeError(f"{allowed} one byte over its allowance was not rejected: {negative.stdout} {negative.stderr}")
        print(f"menu-fit: {allowed} one byte over what the budget allows it: rejected")
        # The one-copy line: the same read-only table at two addresses.
        least = budget["const_copy_min_bytes"]
        copies_rejected = 0
        for label in ("normal",):
            path = images[label]
            if path is None:
                continue
            img = Image(path)
            readonly = [o for o in img.objects if o[2] >= least and o[3] < len(img.sections)
                        and img.sections[o[3]]["flags"] & 2 and not img.sections[o[3]]["flags"] & 1
                        and img.sections[o[3]]["type"] != 8]
            victim = min(readonly, key=lambda o: o[2])
            host = max((o for o in readonly if o[1] != victim[1]), key=lambda o: o[2])
            if host[2] < victim[2]:
                raise RuntimeError(f"{label}: no read-only table large enough to take a copy of {victim[0]}")
            data = bytearray(Path(path).read_bytes())
            vsec, hsec = img.sections[victim[3]], img.sections[host[3]]
            voff, hoff = vsec["offset"] + victim[1] - vsec["addr"], hsec["offset"] + host[1] - hsec["addr"]
            data[hoff:hoff + victim[2]] = data[voff:voff + victim[2]]
            cut = 0
            for sec in img.sections:
                if sec["type"] != 2:
                    continue
                strbase = img.sections[sec["link"]]["offset"]
                for i in range(sec["size"] // 16):
                    off = sec["offset"] + i * 16
                    st_name, st_value, st_size, _, _, st_shndx = struct.unpack_from("<IIIBBH", data, off)
                    if st_value == host[1] and st_size == host[2] and st_shndx == host[3] and st_name and \
                            data[strbase + st_name:data.index(b"\0", strbase + st_name)].decode("latin-1") == host[0]:
                        struct.pack_into("<I", data, off + 8, victim[2])
                        cut += 1
            if not cut:
                raise RuntimeError(f"could not cut {host[0]} for the one-copy control")
            twice = scratch / f"{label}-twice.elf"
            twice.write_bytes(bytes(data))
            chosen = {k: (twice if k == label else v) for k, v in images.items()}
            negative = subprocess.run([sys.executable, str(CHECK), "--normal", str(chosen["normal"]),
                                       "--guest", str(chosen["Home guest"])], text=True, capture_output=True)
            if negative.returncode != 1 or f"FAIL {label} one copy:" not in negative.stdout:
                raise RuntimeError(f"{label}: a second copy of {victim[0]} ({victim[2]:,} B) was not rejected: "
                                   f"{negative.stdout} {negative.stderr}")
            print(f"menu-fit: {label} image with a second copy of {victim[0]} ({victim[2]:,} B, written over "
                  f"{host[0]}): rejected")
            copies_rejected += 1
        if not copies_rejected:
            raise RuntimeError("no one-copy control ran")
        # The menu-room line, with the image's own two numbers changed in a copy.
        tool = runpy.run_path(str(CHECK))
        img, room = tool["Image"](NORMAL), budget["menu_room"]
        reserve, start = img.word("navMenuReserveBytes"), img.symbols["__heap_start_twl"]

        def verdict(new_reserve, new_start):
            copy = tool["Image"](NORMAL)
            copy.word, copy.symbols = (lambda _: new_reserve), dict(copy.symbols, __heap_start_twl=new_start)
            with contextlib.redirect_stdout(io.StringIO()):
                return tool["menu_room"](copy, room)

        def patched(new_reserve, new_start):
            data = bytearray(NORMAL.read_bytes())
            addr = img.symbols["navMenuReserveBytes"]
            sec = next(q for q in img.alloc() if q["type"] != 8 and q["addr"] <= addr < q["addr"] + q["size"])
            struct.pack_into("<I", data, sec["offset"] + addr - sec["addr"], new_reserve)
            for q in img.sections:
                for i in range(q["size"] // 16 if q["type"] == 2 else 0):
                    at = q["offset"] + 16 * i
                    n = img.sections[q["link"]]["offset"] + struct.unpack_from("<I", data, at)[0]
                    if data[n:n + 17] == b"__heap_start_twl\0":
                        struct.pack_into("<I", data, at + 4, new_start)
            path = scratch / "room.elf"
            path.write_bytes(bytes(data))
            return path

        less = next(n for n in range(0, reserve, 1024) if not verdict(reserve - n, start))
        later = next(n for n in range(0, 8 << 20, 4096) if not verdict(reserve, start + n))
        for what, args, words in ((f"{less:,} B less beside the covers' store", (reserve - less, start), "in one piece is less than"),
                                  (f"working memory starting {later:,} B later", (reserve, start + later), "store falls below")):
            negative = subprocess.run([sys.executable, str(CHECK), "--normal", str(patched(*args)),
                                       "--guest", str(GUEST)], text=True, capture_output=True)
            if negative.returncode != 1 or "FAIL menu room under" not in negative.stdout or words not in negative.stdout:
                raise RuntimeError(f"an image with {what} was not rejected: {negative.stdout} {negative.stderr}")
            print(f"menu-fit: normal image with {what}: rejected")
    print(f"PASS menu-fit: both images {'checked' if built else 'built and checked'}; each of the {rejected} enforced size lines rejects an "
          "image one byte over it, the menu-room line rejects less memory and fewer covers, the data line rejects a large object in .data, and the one-copy line rejects a "
          f"second copy of a read-only table in {copies_rejected} images")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, KeyError) as exc:
        print(f"menu-fit: FAIL {exc}", file=sys.stderr)
        sys.exit(1)
