#!/usr/bin/env python3
"""Decode the guest-Home supervisor's state from an emurig (melonDS) savestate.

  tools/hsvinfo.py STATE_DIR_OR_MST [...] [--elf homesupervisor.elf] [--json]

Shows, from main RAM:
  - hsvState (HSV_BSS_BASE 0x02AE9000, persistent across sessions): counters,
    the last session's capture, resume lines, faults, present() figures;
  - the link page (HSV_LINK_BASE 0x02AE8000): ARM7/ARM9 lines, keys, the
    install record;
  - inside a session only (these live in lent card-cache memory, which the game
    reuses afterwards): the boot block (0x02400000), present()'s state
    (0x02400400), the fault record (0x02400600) and the SD mailbox (0x02400700).
The layouts below mirror retail/homesupervisor/source/sv_main.c (HsvState) and
retail/common/include/{home_supervisor.h,homeGuestAbi.h}. With --elf, the
size of hsvState in the ELF must equal this decoder's (a moved field fails
loudly instead of printing wrong numbers).
"""
import argparse
import json
import struct
import subprocess
import sys
from pathlib import Path

RIG_LIB = Path(__file__).resolve().parents[2] / "ds" / "emurig" / "lib"
sys.path.insert(0, str(RIG_LIB))
from mstate import MelonState  # noqa: E402

HSV_BSS_BASE = 0x02AE9000
HSV_LINK_BASE = 0x02AE8000
# ABI 2.2 reservation layout (home_supervisor.h, home_supervisor_asm.h)
HSV_RES_BOOT = 0x02400000
HSV_RES_PRESENT = 0x02400400
HSV_RES_FAULT = 0x02400600
HSV_RES_SD = 0x02400700

# HsvState (sv_main.c), in order. n = count of u32, or a named composite.
STATE_FIELDS = [
    ("magic", 1), ("version", 1), ("bytes", 1),
    ("calls", 1), ("declined", 1), ("deferred", 1), ("refused", 1), ("cancelled", 1), ("sessions", 1),
    ("lastSeq", 1), ("lastAnswer", 1), ("refuseReason", 1),
    ("feedbackActive", 1), ("mbA", 1), ("mbB", 1),
    ("entryMode", 1), ("ime", 1), ("ie", 1), ("ifEntry", 1), ("ifBeforeFix", 1), ("ifExit", 1),
    ("dispcntA", 1), ("dispcap", 1), ("dispstat", 1), ("powcnt1", 1),
    ("bank", 1), ("bankRank", 1), ("vramcntBank", 1), ("reserved0", 1),
    ("scfgClk", 1), ("clockFlags", 1),
    ("divcnt", 1), ("sqrtcnt", 1), ("numer", 2), ("denom", 2), ("sqrtParam", 2),
    ("irqVecGame", 1), ("irqChkGame", 1),
    ("exitCode", 1), ("guestFlags", 1), ("nonResumeExits", 1), ("arm7LeaveTimeouts", 1), ("tcmChanged", 1),
    ("cp15Game", 17), ("cp15AfterGuest", 17),
    ("timers", "timers"), ("dma", "dma"), ("dmaFree", 1),
    ("slotCount", 1), ("slots", "ranges32"), ("lentCount", 1), ("lent", "ranges8"),
    ("heapBytes", 1), ("reportFrames", 1), ("reportDetail", 1),
    ("presented", 1), ("vblanks", 1),
    # 2.1
    ("dmaFill", 4), ("biosDebug", 8),
    ("gfBank", 1), ("gfWhy", 1), ("gfArmLine", 1), ("gfBackupEndLine", 1), ("gfSessions", 1),
    ("faults", 1), ("faultPc", 1), ("faultPsr", 1), ("faultLr", 1), ("faultInstr", 1),
    ("prevExitCode", 1), ("prevFaultPc", 1), ("prevFaultPsr", 1),
    ("entryLine", 1), ("exitLine", 1),
    ("copyLinesFirst", 1), ("copyLinesMax", 1), ("badFrames", 1), ("presentRearms", 1), ("gfWaits", 1),
    ("gfLate", 1), ("gfBehind", 1), ("gfA7WaitLines", 1), ("entryRearms", 1),
    ("exitSignalLine", 1), ("ifPeriodicCleared", 1),
    ("keysAtPause", 1), ("keysWaitFrames", 1),
    ("goReadback", 1), ("leaveSeen", 1),
    ("cacheEmptiedEntry", 1), ("cacheEmptiedExit", 1), ("cacheKept", 1), ("writtenTop", 1), ("cacheAllWhy", 1),
    ("guestCallLine", 1), ("firstPresentLine", 1),
    # 2.2
    ("winCount", 1), ("win", "ranges2"), ("loLog2", 1), ("hi2Log2", 1), ("heapBudget", 1),
    ("validAtEntry", 1), ("validInside", 1), ("evacMoved", 1), ("evacStop", 1), ("evacLines", 1),
    ("emptiedInside", 1), ("keptOutside", 1), ("evacEarlyMoved", 1), ("evacEarlyStop", 1), ("emptiedSv", 1),
    ("biosRepairs", 1), ("firstFrameShown", 1), ("firstFrameLine", 1), ("firstFrameLines", 1),
    ("guestWaitLines", 1),
    ("slotsKeyTable", 1), ("slotsKeySlots", 1), ("slotsKeyBlock", 1), ("requestLine", 1), ("takeoverStartLine", 1),
    # the card cache's refill after the guest (sv_main.c cacheRefill)
    ("snapSlots", 1), ("refillReads", 1), ("refillCopies", 1), ("refillFailed", 1), ("refillSkipped", 1),
    ("refillSvSlots", 1), ("refillWhy", 1), ("refillFrames", 1), ("refillLines", 1), ("refillAnswerMax", 1),
    ("refillUnfilled", 1),
    ("prevRefuse", 1), ("resolvedExit", 1), ("saveAge", 1), ("sessionMutex", 1),
]
REFILL_WHY = ["done", "no snapshot at entry", "ce7 refused a read", "ce7 stopped answering", "time limit",
              "card errors in a row"]

PRESENT_FIELDS = [
    ("switched", 1), ("presented", 1), ("guestIrq", 1), ("bank", 1), ("vramcnt", 1), ("dispcntA", 1),
    ("dispcap", 1), ("mbA", 1), ("rearm", "rearm5"), ("pausedA", 1), ("vblanks", 1), ("tailCalls", 1),
    ("rearmPasses", 1), ("gfBank", 1), ("gfPending", 1), ("dispcapSaved", 1), ("gfVramcnt", 1),
    ("presentRearms", 1), ("badFrames", 1), ("copyLinesFirst", 1), ("copyLinesMax", 1), ("startLine", 1),
    ("gfWaits", 1), ("firstCallLine", 1),
    # 2.3: present2() on the other screen
    ("switchedB", 1), ("presentedB", 1), ("vramcntD", 1), ("vramcntI", 1), ("dispcntB", 1), ("bldB", 1),
    ("dSource", 1), ("pausedB", 1), ("copyLinesFirstB", 1), ("copyLinesMaxB", 1), ("badFramesB", 1),
    ("refusedB", 1), ("dRow", 1),
]

HEX = {"magic", "ifEntry", "ifExit", "ifBeforeFix", "ie", "dispcntA", "dispcap", "mbA", "mbB", "irqVecGame",
       "irqChkGame", "scfgClk", "powcnt1", "vramcntBank", "exitCode", "prevExitCode", "faultPc", "faultPsr",
       "faultLr", "prevFaultPc", "prevFaultPsr", "guestFlags", "dispstat", "ifPeriodicCleared", "guestIrq",
       "vramcnt", "gfVramcnt", "vramcntD", "vramcntI", "dispcntB", "bldB", "reportDetail", "dmaFree", "keysAtPause", "goReadback", "leaveSeen", "writtenTop"}
WHY = ["OK", "PHASE", "INSTALL", "GUEST", "VECTORS", "DTCM", "SLOTS", "RESERVE", "LENT_HI", "HEAP", "BANK", "MODE",
       "DISPLAY", "BIOS"]
GF_WHY = ["OK", "NO_BANK", "DISPLAY_MODE", "LATE", "INCOMPLETE"]
CACHE_WHY = ["the guest's writtenTop", "all lent: fault", "all lent: writtenTop 0", "all lent: writtenTop outside"]
EVAC_STOP = ["done", "nothing colder outside", "count limit", "time limit"]


def decode(raw, fields):
    out, off = {}, 0
    for name, n in fields:
        if n == "timers":
            out[name] = [dict(zip(("counter", "reload", "control"), struct.unpack_from("<3H", raw, off + 8 * i)))
                         for i in range(4)]
            off += 32
        elif n == "dma":
            out[name] = [dict(zip(("sad", "dad", "cnt", "paused"), struct.unpack_from("<4I", raw, off + 16 * i)))
                         for i in range(4)]
            off += 64
        elif n in ("ranges32", "ranges8", "ranges2"):
            k = {"ranges32": 32, "ranges8": 8, "ranges2": 2}[n]
            out[name] = [struct.unpack_from("<2I", raw, off + 8 * i) for i in range(k)]
            off += 8 * k
        elif n == "rearm5":
            out[name] = [dict(zip(("cntHigh", "value", "engineB"), struct.unpack_from("<3I", raw, off + 12 * i)))
                         for i in range(5)]
            off += 60
        else:
            v = list(struct.unpack_from("<%dI" % n, raw, off))
            out[name] = v[0] if n == 1 else v
            off += 4 * n
    return out, off


def elf_symbol_size(elf, sym):
    nm = "arm-none-eabi-nm"
    for cand in ("/opt/devkitpro/devkitARM/bin/arm-none-eabi-nm", nm):
        try:
            txt = subprocess.check_output([cand, "-S", str(elf)], text=True)
            break
        except (OSError, subprocess.CalledProcessError):
            txt = None
    if txt is None:
        raise SystemExit("hsvinfo: cannot run arm-none-eabi-nm for --elf")
    for line in txt.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3] == sym:
            return int(parts[1], 16)
    raise SystemExit("hsvinfo: %s has no symbol %s" % (elf, sym))


def show(path, elf=None, as_json=False):
    st = MelonState(path)
    ram = st.region("main_ram")

    def mem(addr, n):
        o = addr & 0xFFFFFF
        return ram[o:o + n]

    state, size = decode(mem(HSV_BSS_BASE, 0x800), STATE_FIELDS)
    if elf:
        want = elf_symbol_size(elf, "hsvState")
        if want != size:
            raise SystemExit("hsvinfo: hsvState is %d bytes in %s, this decoder reads %d: update STATE_FIELDS"
                             % (want, elf, size))
    link = mem(HSV_LINK_BASE, 0x400)
    lent7 = struct.unpack_from("<7I", link, 0x40)
    a7p_sd = dict(zip(("sdServed", "sdRefused", "sdErrors", "sdSectors"), struct.unpack_from("<4I", link, 0x140 + 36)))
    a7 = dict(zip(("magic", "seq", "quiet", "phase", "loops", "retries", "timeouts", "sendLine", "keysAtSend"),
                  struct.unpack_from("<7IHH", link, 0)))
    a9 = dict(zip(("seq", "answer", "phase", "sessions"), struct.unpack_from("<4I", link, 0x20)))
    keys = dict(zip(("seq", "held", "homeKeys", "samples", "powerTaps"), struct.unpack_from("<IHHII", link, 0x100)))
    sl = struct.unpack_from("<II7sBBBBBII", link, 0x60)   # the status line (ABI 2.2 section 3b)
    status = {"seq": sl[0], "samples": sl[1], "rtc": sl[2].hex(), "rtcStatus1": sl[3], "battery": sl[4],
              "volume": sl[5], "brightness": sl[6], "valid": sl[7], "rtcSamples": sl[8], "rtcSkipped": sl[9]}
    inst = dict(zip(("magic", "status", "guestSource", "guestBytes", "guestCrc32", "guestFileStatus",
                     "supervisorBytes", "fixedValid", "backlightLevel", "mbkWord", "warmAddress", "warmBytes",
                     "warmStatus", "protectAddress", "gameInfo", "homePages"), struct.unpack_from("<16I", link, 0x200)))
    rq = struct.unpack_from("<5I", link, 0xC0)
    ra = struct.unpack_from("<3I", link, 0xE0)
    rom = {"reqSeq": rq[0], "refill": rq[4], "done": ra[0], "status": ra[1], "served": ra[2]}
    a7p_sd.update(dict(zip(("powerPollFrame", "powerOff", "sdWrites", "sdWriteSectors", "sdProtected", "sdSyncs", "sdWroteAny"),
                           struct.unpack_from("<7I", link, 0x1C0))))
    a7p_sd["pmMode"] = struct.unpack_from("<I", link, 0x1DC)[0]
    out = {"state": state, "a7": a7, "a9": a9, "keys": keys, "install": inst, "rom": rom,
           "linkLent": {"count": lent7[0], "r": [lent7[1 + 2 * i:3 + 2 * i] for i in range(3)]}, "sdService": a7p_sd,
           "status": status}
    in_session = a9["phase"] in (1, 2)
    if in_session:
        ps, _ = decode(mem(HSV_RES_PRESENT, 0x100), PRESENT_FIELDS)
        b = mem(HSV_RES_BOOT, 928)
        boot = {"magic": struct.unpack_from("<I", b, 0)[0], "abi": struct.unpack_from("<HH", b, 4),
                "flags": struct.unpack_from("<I", b, 12)[0], "session": struct.unpack_from("<I", b, 16)[0],
                "lentCount": struct.unpack_from("<I", b, 32)[0],
                "lent": [struct.unpack_from("<2I", b, 36 + 8 * i) for i in range(8)],
                "fbBank": struct.unpack_from("<I", b, 104)[0]}
        # ABI 2.1 fields after report (32 bytes) and fbAddress: see homeGuestAbi.h HomeGuestBoot
        rep = 928 - 25 * 4 - 6 * 4 - 4 - 32
        boot["sdMailbox"] = struct.unpack_from("<I", b, 116)[0]
        boot["report"] = dict(zip(("exitDetail", "heapHighWater", "allocFailures", "framesShown", "writtenTop",
                                   "failCaller"), struct.unpack_from("<6I", b, rep)))
        boot["fbAddress"] = struct.unpack_from("<I", b, rep + 32)[0]
        gfv = struct.unpack_from("<6I", b, rep + 36)
        boot.update(dict(zip(("gameFrame", "gameFrameBank", "gameFrameWhy", "prevExitCode", "prevFaultPc",
                              "prevFaultPsr"), gfv)))
        v22 = struct.unpack_from("<13I", b, rep + 60)
        boot.update({"firstFrameShown": v22[0], "heapBudget": v22[1], "writeCount": v22[2],
                     "write": [v22[3 + 2 * i:5 + 2 * i] for i in range(3)],
                     "statusAddress": v22[9], "present2": v22[10], "warmAddress": v22[11], "warmBytes": v22[12]})
        if boot["abi"][1] >= 4:
            boot.update(dict(zip(("exitRecord", "saveAge", "prevRefuse", "gameInfo", "sdWrite", "gameMainScreen"),
                                 struct.unpack_from("<6I", b, 880))))
        sdb = struct.unpack_from("<16I", mem(HSV_RES_SD, 64), 0)
        out["sdMailbox"] = {"req": dict(zip(("seq", "op", "sector", "count", "buffer"), sdb[:5])),
                            "rep": dict(zip(("seq", "status", "sectors", "served"), sdb[8:12]))}
        fault = struct.unpack_from("<20I", mem(HSV_RES_FAULT, 80), 0)
        out.update({"present": ps, "boot": boot, "faultRecord": {"r": fault[:13], "excLr": fault[13],
                                                                  "spsr": fault[14], "excCpsr": fault[15],
                                                                  "sp": fault[16], "lr": fault[17], "count": fault[18]}})
    try:
        io = st.io()
        out["io"] = {k: io[k] for k in io if any(t in k.upper() for t in ("VRAMCNT", "DISPCAPCNT", "MASTER_BRIGHT"))}
    except Exception as e:  # noqa: BLE001 (states without a schema)
        out["io"] = {"unavailable": str(e)}
    if as_json:
        print(json.dumps(out, indent=1, default=str))
        return
    h = lambda k, v: ("%08x" % v) if (k in HEX and isinstance(v, int)) else v  # noqa: E731
    s = state
    print("state: " + ", ".join("%s=%s" % (k, h(k, v)) for k, v in s.items()
                                if k not in ("slots", "lent", "cp15Game", "cp15AfterGuest", "timers", "dma",
                                             "biosDebug", "dmaFill", "numer", "denom", "sqrtParam")))
    print("  refuseReason: %s  gfWhy: %s" % (WHY[s["refuseReason"]] if s["refuseReason"] < len(WHY) else s["refuseReason"],
                                             GF_WHY[s["gfWhy"]] if s["gfWhy"] < len(GF_WHY) else s["gfWhy"]))
    if s.get("exitSignalLine"):
        print("  exit signal at line %d, GO %s" % (s["exitSignalLine"] & 0xFFFF,
              "with it (no bank of the ARM7's borrowed)" if s["exitSignalLine"] & 0x10000 else "at R's VBlank"))
    if "cacheAllWhy" in s:
        print("  card cache: %d slots emptied at entry, %d after the guest (%s), %d still hold card data" % (
            s["cacheEmptiedEntry"], s["cacheEmptiedExit"],
            CACHE_WHY[s["cacheAllWhy"]] if s["cacheAllWhy"] < len(CACHE_WHY) else s["cacheAllWhy"], s["cacheKept"]))
    if "winCount" in s:
        print("  window: %s  lo 2^%d hi2 2^%d  heapBudget %d  firstFrame shown %d (line %d, %d lines), guest waited %d lines"
              % ([("%08x" % a, "%08x" % e) for a, e in s["win"][:s["winCount"]]], s["loLog2"], s["hi2Log2"],
                 s["heapBudget"], s["firstFrameShown"], s["firstFrameLine"], s["firstFrameLines"], s["guestWaitLines"]))
        print("  card cache at entry: %d valid; supervisor's slots: %d moved out early (%s), %d emptied; window: %d "
              "valid inside, %d moved out (%s, %d lines), %d emptied; %d keep card data; BIOS page repairs %d"
              % (s["validAtEntry"], s["evacEarlyMoved"],
                 EVAC_STOP[s["evacEarlyStop"]] if s["evacEarlyStop"] < len(EVAC_STOP) else s["evacEarlyStop"],
                 s["emptiedSv"], s["validInside"], s["evacMoved"],
                 EVAC_STOP[s["evacStop"]] if s["evacStop"] < len(EVAC_STOP) else s["evacStop"], s["evacLines"],
                 s["emptiedInside"], s["keptOutside"], s["biosRepairs"]))
    if "refillWhy" in s:
        print("  card cache refill after the guest: %s; %d slots snapshotted, %d read again, %d copied back, %d failed, "
              "%d left empty by a stop, %d supervisor's slots left empty, %d never-filled slots' entries only; %d VBlanks, %d lines, slowest read %d lines; "
              "ce7 %s" % (REFILL_WHY[s["refillWhy"]] if s["refillWhy"] < len(REFILL_WHY) else s["refillWhy"],
                          s["snapSlots"], s["refillReads"], s["refillCopies"], s["refillFailed"], s["refillSkipped"],
                          s["refillSvSlots"], s["refillUnfilled"], s["refillFrames"], s["refillLines"], s["refillAnswerMax"], out["rom"]))
    print("  link lent: %s  SD service: %s" % (out["linkLent"], out["sdService"]))
    print("  status line: %s" % out["status"])
    print("timers:", s["timers"])
    print("dma:", [{k: "%08x" % v for k, v in d.items()} for d in s["dma"]])
    print("lent:", [("%08x" % a, "%08x" % e) for a, e in s["lent"][:s["lentCount"]]])
    print("a7:", {k: (("%08x" % v) if k == "magic" else v) for k, v in a7.items()})
    print("a9:", a9)
    print("keys:", keys)
    print("install:", {k: (("%08x" % v) if k in ("magic", "guestCrc32", "fixedValid", "mbkWord", "warmAddress") else v)
                       for k, v in inst.items()})
    if in_session:
        print("present:", {k: h(k, v) for k, v in out["present"].items() if k != "rearm"})
        print("  rearm:", [{k: "%x" % v for k, v in r.items()} for r in out["present"]["rearm"] if r["cntHigh"]])
        print("boot:", {k: (("%08x" % v) if isinstance(v, int) and k in ("magic", "gameFrame", "fbAddress",
                                                                      "prevExitCode") else v)
                        for k, v in out["boot"].items() if k != "lent"})
        print("fault record:", out["faultRecord"])
    print("io:", {k: ("%08x" % v if isinstance(v, int) else v) for k, v in out["io"].items()})


def main():
    p = argparse.ArgumentParser()
    p.add_argument("states", nargs="+")
    p.add_argument("--elf")
    p.add_argument("--json", action="store_true")
    a = p.parse_args()
    for path in a.states:
        if not a.json:
            print("==", path)
        show(path, a.elf, a.json)


if __name__ == "__main__":
    main()
