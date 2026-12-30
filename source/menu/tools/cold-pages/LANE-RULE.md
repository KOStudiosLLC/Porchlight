# Where new code and data go, so the menu keeps fitting in Home

Home runs this same menu while a game is paused. Everything resident (code and
initialised data) has to fit the Home arena. `home-fit-guard.py` checks every
cut: it fails over the 1,792 KiB line, and it warns when one change adds more
than 32 KiB. The menu grows about 50 KB a day, so a new feature does not get
resident space by default. It goes where it costs nothing until it is used.

## The default for new work

| What you are adding | Where it goes |
|---|---|
| Code that runs every frame, or on the frame after a press, in Browse, Details, a transition or the HUD (drawing, input, motion, sound mixing) | Resident. Keep it lean. |
| Code that runs when a screen or an action opens: settings screens, dialogs, the manual and cover reader, file operations, cheats, launch paperwork, one-shot setup | A **cold page** (below). |
| Tables, pictures and blobs over 4 KB | A **NitroFS file**, read on first use or prefetched in quiet passes, kept in the heap. Never a `const` array in the image. |
| Buffers over 4 KB | The heap, when the feature opens. Not a static array: in Home, zero-filled data comes out of the lent heap. |
| Code Home can never use while a game is paused (the radio, the loaders, boot hand-offs) | Compiled out of the guest with a `HOME_GUEST` switch. Only these: anything else must fit, or be a page. |

## Making a cold page

1. Put `COLD_PAGE_CODE(<page>)` in front of each of the feature's functions
   (`source/coldPages.h`).
2. Give the feature one resident entry, marked `COLD_GATE`, that calls
   `coldPageEnsure(<page>)` and then the page. If that returns false, play the
   refusal sound and change nothing. `perGameSettings()` is the example.
3. Add the page to the `ColdPage` enum and to `coldPages.cpp`'s table. Add its
   lines inside `.cold.pages` in `arm9/cold_pages_ds9.ld` and
   `arm9/cold_pages_guest.ld`, copying the `pgs` lines (all pages share that
   one section: this binutils aborts on a second one).
4. Add the object to `COLDPAGE_OBJECTS` in `arm9/Makefile`. It is then built
   with one section per function, so jump tables follow their function into the
   page.

**Header-only code**, such as the file operations core (`navFileOps.h`), cannot
carry the attribute on its inline functions. Include it in one `.cpp` of its
own, and place that object in the page by file name in the linker scripts:
`*navFileOpsPage.o(.text .text._Z* .rodata .rodata.*)`. Link that object last
in the Makefile (`OFILES := $(filter-out X.o,$(OFILES)) X.o`), so the resident
copy of any shared inline function is the one the linker keeps.

## The rules

- **Resident code reaches a page only through a gate.** The linker enforces
  this. A direct call, a function pointer, a vtable or a jump table pointing
  into a page fails the link with "prohibited cross reference ... in
  .cold.<page>". Fix it by moving the caller into the page, or by adding a
  gate. Never by removing the check.
- **A page loads once per session and is never evicted.** Pointers into it stay
  valid for the session. In Home a session ends at resume, when lent memory
  goes back to the game.
- **Pages load in the background**, one 4 KB chunk per quiet Browse pass that
  no other reader used. A gate that has to load its page itself is a **miss**:
  `preview.log` says `cold page <name>: MISS`, and the press waits for the rest
  of the page: about 9 ms for 32 KB on the console (the test DSi). A miss in a test
  run is a bug. Make the page smaller, or open the feature later.
- **Nothing in a page runs before `main()`.** No global object with a
  constructor in a page's file. The linker catches it (`.init_array`).
- **No page code in an interrupt handler.** A gate may block on the card.
- **Pages cannot call each other.** A gate loads only its own page. Put shared
  code in the resident image. `home-fit-guard.py` checks this on the guest
  build.
- **A page's string literals stay resident.** They are small, and resident code
  may share them.
- **Budget.** In Home, pages sit in the low lent card cache at `0x02700000`, a
  768 KiB window. The link fails past it. They count against the Home heap,
  not the arena.

## Boot-time work in a page (file operations recovery)

Power-cut recovery must run at boot, before `navHookStart()` and `ms()`.
Keep only the question "is a journal on the card?" resident: one `stat()` of
`_nds/TWiLightMenu/nav-fileops.jnl`. When the answer is yes, the gate loads the
page at that point (NitroFS is mounted just before, in `sys().initFilesystem()`)
and runs recovery. Boot is not a press, so that load waits for nothing the
user sees. When there is no journal, boot is unchanged. Home never runs
recovery: entering Home is not a boot.

## How to check

- `make` fails on a bad cross reference. `tools/cold-pages/pack-cold-pages.py`
  fails on a page that would be packed into the resident binary.
- The cut runs `home-fit-guard.py`. It reports the resident size, this change,
  today's growth, the days left to the line and the cold page bytes. Over
  32 KiB in one change it warns; later it fails.
- `preview.log` (`NAV_TRACE=1`) shows `cold page <name>: ready` for every page,
  and no `MISS`.
