# Porchlight: the loader

Starts your own Nintendo DS and DSi games from the SD card, can lay a running game aside when you press POWER, and goes on
exactly there later. It is a **changed version of [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap)** by Rocket Robz,
ahezard, shutterbug2000, Pk11, Gericom and the DS-Homebrew contributors. It is not their release, and they do not support it.
Please do not send them reports about it.

- **Stands on:** nds-bootstrap commit `3791a9e6ceb03ed0c06463bf205a60583afa3e14` (18 September 2026). Everything up to there is
  their work; their credits are in `UPSTREAM-README.md` and stay with every copy.
- **Changed since,** September to December 2026: Home over a running game, with laying aside and going on (`retail/homeresident`,
  `retail/homesupervisor`, `retail/cardenginei`), the volume and light pill over a game (`retail/homehud`), the picture while a
  game is prepared (`retail/waitscene`), and repairs for single faults these brought to light. The memory code for Slot-2
  (`myMalloc.c`) was written anew.
- **Ready-made inputs:** About 1,440 binary files (letters, tables, patches) are not in this folder. They are the same as in nds-bootstrap
  at the commit above; take them from there to build.
- **An AI helped build it.** Most of the changes were written with Claude (Anthropic) under a person's direction, and tried on
  emulators and on a real DSi.

License: GNU General Public License, version 3 (`LICENSE`). You may use, study, change and pass on this program under it.
There is no warranty. Parts with their own terms carry them in their files: PolarSSL, Mbed TLS, easysave, DLDI drivers, libnds.

Nintendo DSi is a trademark of Nintendo. This project has nothing to do with Nintendo.
