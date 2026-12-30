# Guest Home runtime

A Home guest is this menu (or the small "guest hello") running while a DS game
is paused. The Home supervisor, which lives in the Home loader (the
nds-bootstrap fork), enters the guest as a plain function and takes the game
back when it returns. Everything between the two is governed by
`include/homeGuestAbi.h`, a verbatim copy of the supervisor lane's published
file (`ds/suspend-home-20260915/architecture-20260922/stage1/abi/homeGuestAbi.h`).
This README describes ABI 2.2 (Stage 2, 2026-09-25); the section numbers below
are that file's.

This folder holds what makes a guest build different from the normal menu:

| Path | What it is |
|---|---|
| `include/homeGuestAbi.h` | the contract (never edited here; copied from the supervisor lane) |
| `include/homeGuestRuntime.h` | what guest code may call: `hgExit`, the fault codes, heap stats, keys, the status line and clock, the top publisher, the display backend, SD sectors |
| `include/hgClock.h` | the console clock's registers as `time()` counts them (host-tested) |
| `runtime/` | entry and exit (`hgEntry.s`), start-up and shutdown (`hgStartup.c`), heap (`hgHeap.c`), keys, status line and clock (`hgService.c`), SD sectors (`hgSd.c`), top publisher (`hgDisplay.c`), the display backend (`hgVideo.c`), `operator new` (`hgNew.cpp`) |
| `../include/common/homeGuestVideo.h` | force-included into every guest-built file: the display hardware as RAM (palettes, OAM, VRAM windows, registers) and libnds' inline helpers over it |
| `../../romsel_dsimenutheme/arm9/source/homeGuest/menuHome.cpp` | what the menu runs as Home (its start-up, its top screen, B or A leaves) |
| `calico/` | the two Calico files carried with local changes, their licence, and the stand-ins (below) |

The normal menu build does not use any of it and compiles to the same bytes.

## Building

```
LC_ALL=en_US.UTF-8 make -C romsel_dsimenutheme guest       CALICO=<pinned calico> DEVKITPRO=/opt/devkitpro
LC_ALL=en_US.UTF-8 make -C romsel_dsimenutheme guest-hello CALICO=<pinned calico> DEVKITPRO=/opt/devkitpro
```

`guest` links the whole menu into the Home arena (`universal/arm9/ds9_guest.ld`)
as `arm9/romsel_dsimenutheme-guest.elf`; `guest-hello` links only
`source/homeGuest/hello`. Both then run the image check
(`tools/home-guest/guest_image_check.py`, checks 1-5 below) and pack the
`.hgi` file the Home loader reads (`tools/home-guest/pack_guest.py`, which
also checks the header against the ABI). Pin `LC_ALL`: make 3.81 orders
`$(wildcard)` by locale, and the build path is baked in through `assert` and
`__FILE__`, so compare builds made in the same folder.

## The rules the runtime keeps

**No vectors, no MPU, no CP15 but c7.** A guest installs no exception vectors
and puts nothing in the TCMs: code and data marked for ITCM or DTCM are linked
as ordinary memory, so the paused game's TCM contents are never swapped, and
`ds9_guest.ld` fails the link if a bootstub, crt0, vector, DLDI or TLS section
appears. It never programs the MPU: the session MPU and CP15 are the
supervisor's (section 7). The guest touches CP15 only for c7
cache maintenance and wait-for-interrupt. The arena that holds the image is
read-only while the guest runs; in 2.2 so is every byte of main RAM outside
the write window (below).

**Memory.** The image never changes during a game session. Its initialised
data runs from lent memory (the card cache nds-bootstrap lends during Home) and
is copied there from the image at every entry; the zero-filled data is cleared
at every entry, because lent memory is not zeroed. The heap is the rest of the
lent ranges the boot block lists (`hgHeap.c`): lowest region first, a block is
served whole from one region or refused whole (malloc returns NULL and the
refusal is counted), never across two regions. `operator new` has no NULL to
return, so a failed one leaves Home with `HG_FAULT_NO_MEMORY` and the size.
Lent memory is the paused game's card cache: at exit the runtime reports
`report.writtenTop`, the highest break the heap reached (regions are used in
ascending order and a trim never lowers it), and the supervisor empties only
the cache slots below it and under the image's own span, so the game keeps the
rest of its card data (section 3). Nothing in a guest may write lent memory
except through the heap, the image's span or its stacks.

**Memory in 2.2: the write window.** The session MPU makes all of main RAM
read-only to the guest except its write window (`boot->write[]`: the
supervisor's 64 KiB guest area, the image's span and the heap
`header.heapBudgetBytes` asks for, rounded up to MPU blocks) and the BIOS
exception page. A store anywhere else aborts and the fault catcher resumes the
game; the ARM7's SD service refuses any buffer outside `boot->lent[]`. The
supervisor moves the hottest card data out of the window and empties the
window whole at entry, so `report.writtenTop` is only a diagnostic now. The
menu's budget is 2 MiB (`HG_HEAP_BUDGET_BYTES`), including the 96 KiB
captured-game frame reservation (1,998,848 bytes remain for malloc). With the
qualified 2,501,216-byte static span, both the former 1.5 MiB cap and 2 MiB
select the same `[0x02B00000, 0x02FFC000)` high write window: 2,725,280 bytes
are available after the span. Raising this cap therefore consumes existing
window headroom, without additional game-RAM backup or cache eviction for
that layout. The planner still checks actual cache slots and DTCM per title;
this arithmetic is not a title-universal or timing guarantee. The former
1.5 MiB cap reduced eviction relative to an older 4 MiB / larger-window
configuration. Keep cover/sleeve ownership exclusion even with more room;
a budget too small ends in `HG_FAULT_NO_MEMORY` with `report.failCaller`, the
caller of the `operator new` that failed.

**Card files: the SD service.** The menu's disc interface (`my_sd.c`) reads
sectors through `hgSdReadSectors()` (`hgSd.c`, section 3a): a mailbox the
ARM7 key service polls, one request of up to 64 KiB at a time, bounced
through a 16 KiB buffer in lent memory. Reads only; a write is refused.

**The clock, the battery, the volume: the status line.** The ARM7 service
samples the console clock and the power chip for the guest (section 3b).
Calico's `time()` in a guest is `hgClockUnixTime()` (the clock's local date
and time, as the menu's own ARM7 publishes it outside Home, `hgClock.h`);
`menuHome.cpp` feeds battery and volume to the menu's own status handler.

**Display: the menu's code on RAM hardware.** `homeGuestVideo.h` redirects
the display registers, palettes, OAM and VRAM windows the menu writes to RAM
(`__hg_vv` and friends in `hgVideo.c`), the 3D engine's registers to the
software gl2d's (`__hg_3d`, `hgGl2d.h`), and turns DMA copies into CPU copies;
the 3D engine is never touched (the image check refuses its registers). gl2d
and the videoGL texture calls are the software gl2d (`hgGl2d.c`, named in
`guestVideoStubs.cpp`): textures and palettes copied into its own 128 + 16
KiB, polygons drawn a line at a time as the DS rendering engine draws what
gl2d submits. `hgVideoPresent()` composes the engine whose screen the paused
game's engine A shows, and with `present2()` the other one (`hgCompose.c`:
bitmap BGs, the 3D layer as BG0 and sprites by priority, with the colour
effects), and hands them to `present()`/`present2()`.
`tools/home-guest/display-parity` checks both files against the real engines
pixel for pixel. The supervisor puts `header.firstFrame` up
itself on the frame after the press (section 6), so the guest's first
`present()` is a second frame, not the takeover.

**Interrupts: the guest owns only what it was given.** While the guest runs,
the BIOS IRQ word `[DTCM+3FFCh]` holds the supervisor's tail dispatcher, which
re-arms the paused game's raster DMAs on a VBlank and branches to the guest's
`header.irqEntry` exactly as the BIOS calls any IRQ handler (section 5). That
entry is `__hg_irq_entry`, the vendored `irq_handler.32.s` in guest mode:

- the sources the guest owns are `boot->irqAllowed` limited to what the runtime
  uses: VBlank, HBlank, VCount, and timers 2 and 3 only when the header asks
  for them (`HG_GUEST_FLAGS`) and the boot block grants them;
- it acknowledges only `IE & IF & owned`; every other pending bit belongs to
  the paused game and stays set; a source enabled without being owned is taken
  back out of IE and counted (`__hg_irq_strays`);
- VBlank is enabled and acknowledged every frame; IE is 0 at entry and 0 again
  at exit.

**One way out: back to the supervisor.** Every exit ends in `hgExit(code,
detail)`: returning from `main`, `exit()`, `abort()`, `assert()`, a failed
`operator new`, an `HG_RELOC` of a word with no copy, a path marked
`HG_GUEST_UNREACHABLE`, a boot block that fails the start-up checks. `hgExit`
masks IRQs, fills `boot->report`, stops the guest's timers, clears IE, puts
DISPSTAT's bits back, waits for any DMA the guest started, cleans and
invalidates the data cache, and `__hg_leave` (`hgEntry.s`) restores the
caller's stack, banked registers and CPSR so `entry()` returns the code
(section 4). Codes are `HGA_EXIT_*` or the `HG_FAULT_*` codes in
`homeGuestRuntime.h`; the supervisor logs a fault and resumes the game.

A CPU exception in the guest (a data or prefetch abort, for example a stray
access the session MPU stops, or an undefined instruction) never reaches
`hgExit`. In ABI 2.1 the supervisor's fault catcher (the BIOS debug vector)
ends the session there, restores the game exactly as for a return and resumes
it; the next session's boot block reports the fault (`prevExitCode =
HGA_EXIT_FAULT`, `prevFaultPc`, `prevFaultPsr`). The guest gets no chance to
clean up, so nothing outside its lent memory may depend on its exit path
(section 4).

**Stacks and canaries.** The guest runs on its own stacks in lent memory
(`ds9_guest.ld`), opening the high lent range at 0x02B00000 in this order:

| Stack | Size | If it overflows |
|---|---|---|
| main thread (SYS) | 32 KiB, three times the menu's measured depth | it runs into the read-only arena directly below 0x02B00000 and aborts (the fault catcher ends the session) |
| SVC | 512 bytes, eight times Calico's | reaches the canary in its lowest 32 bytes |
| IRQ | 4 KiB, twice the menu's interrupt worst case | reaches the canary in its lowest 32 bytes |

The runtime writes both canaries at entry and checks them at exit: a canary
that is gone turns any exit into `HG_FAULT_STACK` (detail bit 0 = IRQ, bit 1 =
SVC). Check 5 bounds the interrupt handlers' worst case from the linked image,
so an IRQ stack too small fails the build before it can fail at run time.

**Display and registers.** A guest shows pictures only through
`boot->present()` (section 6): whole 256x192 frames from its lent memory,
copied ahead of the beam, the first call being the takeover from the paused
game's own picture, with no foreign frame at any point. In ABI 2.1 the boot
block can also carry the paused game's picture (`boot->gameFrame`, section 6a),
captured undimmed from the frame after the press when a VRAM bank can be
borrowed for it. The registers a guest may write are listed in section 6;
`hgDisplay.c` writes only MASTER_BRIGHT A.

**Input.** The menu's own ARM7 program is not running during Home.
`keypadGetState()` (`hgService.c`) reads the ARM7 key service's sample at
`boot->keysAddress` (section 3, a seqlock; in 2.2 the cached alias, its line
invalidated before each read); touch reports no touch. Everything above it (libnds `scanKeys()`, the menu's input layer) is
unchanged.

## How Calico is carried

A guest links the pinned SDK's `libcalico_ds9.a` unchanged, except for the
members that would touch the paused game's world:

- **Two vendored files**, in `calico/source`, each with its own note at the
  top and its local change inside `// home-guest` blocks:
  - `nds/irq_handler.32.s`: with `CALICO_GUEST_MODE` it defines
    `__hg_irq_entry` (above) instead of the ITCM-vector handler;
  - `system/newlib_syscalls.c`: with `CALICO_GUEST_MODE` the time reads 0
    ("unknown") instead of reading the ARM7 transfer region at 0x02FFFF60.

  Outside their blocks both are upstream devkitPro/calico 81b75e3 (calico
  1.2.0-1, the archive the menu links) byte for byte; `calico/COPYING` is
  upstream's licence (ZPL-2.1) verbatim.
- **Stand-ins** for members whose every call would talk to the menu's own ARM7
  or program the machine: `calico/guest/hgCalicoGuest.c` (PXI, power
  management, the block device, the DLDI stub, sound: every call answers "not
  available here" at once), `runtime/hgService.c` (keypad, touch),
  `runtime/hgEntry.s` (in place of the bootstub) and `runtime/hgStartup.c`
  (start-up, `exit`, `abort`, `assert`).
- **The member check** (check 2) reads the link map and fails the build when
  any member guest mode replaces or forbids is pulled from the archive anyway
  (start-up, MPU set-up, exception handlers, PXI, power management, keypad,
  touch, block devices, sound, wireless, the card bus, the GBA slot and the
  rest of `CALICO_FORBIDDEN` in `guest_image_check.py`). For guest hello,
  libnds may contribute only the key reader and the console font.

## Fixed addresses: the HG_* forms

The menu used fixed addresses the paused game owns during Home. Every such
guest-built site takes one of these forms (`universal/include/common/homeGuestFixed.h`,
which a guest build includes before anything else). In the normal build each
form expands to the tokens that were there before.

| Form | For | In a guest |
|---|---|---|
| `HG_RELOC(addr)` | a read the guest still needs: the DSi user settings at 0x02000400-0x020004FF, the NVRAM user settings at 0x02FFFC80-0x02FFFCEF, the words at 0x02003000, 0x02FFE1A0 and 0x02FFFDF0 | reads the runtime's copy `__hg_fixed`, filled at entry from the boot block; any other address leaves Home (`HG_FAULT_FIXED_ADDR`) |
| `PersonalData` | libnds' NVRAM settings (0x02FFFC80) | redefined to the copy (`HG_PERSONAL_DATA`) |
| `HG_GUEST_VALUE(e, v)` | a probe of hardware the paused game owns (the Slot-2 marker, the Memory Expansion Pak) | `v`, the guest's answer; `e` is never evaluated. `if (HG_GUEST_VALUE(e, false)) { ... }` makes that body dead code in a guest |
| `HG_GUEST_UNREACHABLE();` | the first statement of a launch, reset or hand-off path (Home launches through the supervisor) | leaves Home (`HG_FAULT_UNREACHABLE`, detail = the line); what follows is dead code |
| `HG_GUEST_SKIP();` / `HG_GUEST_SKIP_RETURN(v);` | the first statement of a function that only drives hardware the paused game owns | returns at once (with `v`) |
| `HG_NOT_IN_GUEST(stmt)` | one statement a guest does not run | nothing |
| `#ifndef HOME_GUEST` | whole blocks a guest never compiles | not compiled |

Modules whose every line drives what the paused game owns are not linked into
a guest at all (the arm9 Makefile's two filter-out lists: the DLDI space, the
menu's own .nds loaders, the exception screen, the rumble pak, `resetARM7`,
the Pico launcher); `source/homeGuest/guestOff.cpp` and `launchOff.cpp` stand
in for their entry points.

## The checks

Every guest build runs `guest_image_check.py` on the linked image; any failure
fails the build:

1. **placement**: every loadable byte lies in the image window with load
   address = run address, except the initialised data, whose run copy is in
   the high lent range; zero-fill and stacks lie in the high lent range; the
   64-byte header is first and the ELF entry is `__hg_entry`.
2. **members**: no Calico member guest mode replaces is linked (above).
3. **fixed**: no word in a code literal pool, and no relocated pointer, holds an
   address in a forbidden window (the game's RAM, the supervisor's reserve,
   the nds-bootstrap block, the top 16 KiB, WRAM, the GBA slot, the uncached
   mirror, the image or lent range hard-coded instead of linked) unless its
   `ALLOW` entry names the value and the object and says why.
4. **tracked**: the code is disassembled and constants are followed through
   registers within each function, so an address built in registers (a Thumb
   compiler builds 0x02100000 as `movs r3, #132; lsls r3, r3, #18`) is caught
   at the load, store or call that uses it.
5. **stacks** (`guest_stacks.py`): the main stack opens the high lent range
   above the read-only arena and keeps the menu's measured floor; the
   interrupt handlers' worst case from `__hg_irq_entry`, plus the BIOS frame,
   fits the IRQ stack; SVC keeps its floor. Five negative controls run every
   time and must fail.

### Call-argument metadata boundary

The tracked check normally treats every known value in r0-r3 at a call as
an argument. It may classify a register as caller scratch only from complete,
consistent compiler metadata in that exact linked ELF. This trusts correctly
compiled, ABI-conforming, defined C/C++ execution. It does not prove whole-program
memory safety, receiver validity, forged-metadata resistance, or safety under
arbitrary corrupted returns or ABI-violating inline assembly.

The supported classifier binds actual unconditional Thumb BL bytes and width,
decoded target, caller/function ranges, return PC, concrete callee, complete
declaration/origin chain, ordered formals (including artificial `this`), canonical
types, entry-register locations and call-site parameter locations. It hashes the
ELF before and after inspection. It uses streaming SDK readelf/objdump output;
there is no persistent metadata cache or extra dependency. `DW_AT_call_all_calls`
is not a parameter-completeness assertion, and names do not determine arity.

The initial subset has one to four single-register integer/pointer arguments,
ordinary nonvariadic C++ or prototyped C, normal calling convention, and void or
simple scalar results without a hidden result pointer. Void member functions
(including constructors/destructors), unsupported type/location expressions,
hidden/static-chain arguments, opaque assembly/custom conventions, ambiguous
clones, incomplete metadata and inconsistent mappings remain conservative.
The current call-value expression subset is a register plus signed offset.
Entry location lists require one unambiguous physical register and zero location
views. Unsupported evidence keeps the original r0-r3 warnings.

Every certified actual argument is still checked, including integer arguments
whose values resemble forbidden addresses. Certification does not exempt known
loads/stores, instruction targets, placement, archive members, literals,
relocations or stack budgets. Each excluded would-have-warned scratch register
produces an audit note with call/target/register/mask/DIE chain and ELF identity.
No local callee liveness or saved-return proof is an alternate suppression path.

The prior disassembly-only return/overwrite positives now exercise conservative
fallback without metadata. Forged-return and caller-supplied stack-alias shapes
also retain warnings in that case. Tests do not claim that code mutations paired
with unchanged trusted compiler metadata are a supported corruption-proof model.

Host tests, in `tools/host-tests/GUARDS` (python3 and a host C compiler only):

- `home_guest_heap_test`: the heap core under ASan/UBSan; 4 mutated copies must
  fail.
- `home_guest_fixed_test`: the sources, the forms and the image check's own
  parts:
  - a scan of every guest-built source and header (every SOURCES and INCLUDES
    folder classified, `#if` followed three ways: true, false, or unknown and
    then both branches) that fails any constant in a forbidden window outside
    the forms above, a filtered-out module or its `SOURCE_ALLOW` list (each
    entry with its reason; a stale entry fails);
  - `homeGuestFixed.h` compiled on the host as a guest: every relocated word
    and PersonalData read `__hg_fixed`, the edges of both copied ranges reach
    the slow path, `HG_GUEST_VALUE` and `HG_NOT_IN_GUEST` never evaluate the
    normal expression, and the normal forms expand to the original tokens;
  - `track()`, `window()` and `allowed()` of the image check on synthetic input.
- `home_guest_calico_test`: the two vendored files reduce to upstream 81b75e3's
  sha256 once the note and the guest part of every block are dropped;
  `COPYING` is verbatim.

## The negative controls

A check that has never failed proves nothing, so each one is shown failing:

| Control | Must |
|---|---|
| `make guest-hello HG_HELLO_CONTROL=stray` (one write into the game's RAM) | fail check 4 |
| `make guest-hello HG_HELLO_CONTROL=irqstack` (a handler too deep for the IRQ stack) | fail check 5; run anyway, the IRQ canary reports it |
| `make guest-hello HG_HELLO_CONTROL=mainstack` (a main-stack overflow) | pass the image check, then abort on the read-only arena at run time |
| `guest_stacks.py`'s five (Calico's stock 256-byte IRQ stack, a leaf one word too big, a main stack below its floor or off the arena's edge, an unresolved handler call) | fail check 5, every build |
| `home_guest_heap_test`: no correction slack, no ascending sort, no overlap check, a partial serve | fail |
| `home_guest_fixed_test` part 1: a raw write, an unwrapped `HG_RELOC` word, `HG_RELOC(0x02000300)`, `HG_GUEST_UNREACHABLE` moved after a write, a constant in `HG_GUEST_VALUE`'s second argument, an unclassified SOURCES folder, a filtered-out module linked again, a guest-false `if` made guest-true, a write under an `#if` the scan cannot decide, a raw write in a header, guest code using a name an allowance hides behind, a stale allowance (and one positive control: a write under `#ifndef HOME_GUEST` passes) | fail |
| part 2: ten mutated copies of `homeGuestFixed.h` (a range one word long or one byte low, a word dropped or mapped to the wrong field, guest forms that evaluate or run what they must not, PersonalData left on libnds' address, normal forms with a token more or the wrong argument) | fail |
| part 3: ten mutated copies of `guest_image_check.py` (shifts not followed, stores or call arguments not reported, no reset at a function start or an unconditional branch, a window edge moved, linked image words flagged, allowances ignoring the object or the scope, libnds passed as a generic runtime) | fail |
| `home_guest_calico_test`: one changed byte in upstream text, in a kept `#else` part, in `COPYING`; a block without its `#else` marker | fail |

The emulator runs (`tools/home-guest/harness`, a test double of the supervisor
and the ARM7 key service, not a second supervisor) enter the guest the way the
ABI says and check it came back clean: the IRQ-stack control leaves with
`HG_FAULT_STACK`, and the main-stack control's abort is caught.

### Options lookup within a Home session

A complete title lookup retains a 272-byte, CRC-protected slot hint, bound to
that title and Home session. It retains no settings-record data. Each reuse
rereads both banks directly through ARM7 and validates their records; a changed
slot, invalid hint, different title or session triggers the full lookup again.
The negative result relies on the admitted Home session being the store's sole
writer. A successful commit changes the hint from absent to present. ARM7 still
independently verifies the mapped slot, title, next generation and CRC, writes
the alternate bank, and requires exact device readback plus card readiness.

After the initial absent-title lookup, construction of the save INI and the
save-slot search use four record reads and one commit request instead of two
512-sector scans. Existing-title saves use the same five requests. This is an
SD-request bound, not a UI latency guarantee: Options rendering/closing time
must be measured separately. No full duplicate store is allocated.
