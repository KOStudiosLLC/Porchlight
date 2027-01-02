# Porchlight Beta 5

Published by KO Studios

This folder is the complete source of Porchlight Beta-5, a home menu for the Nintendo DSi, and of its installer.

| Folder | What | Stands on |
|---|---|---|
| `menu` | the menu, Home, Settings, Manual | TWiLight Menu++ by Rocket Robz and the DS-Homebrew contributors, commit `68d04c1a621a8d330e7233efcfcb93c94b30a3a6`, 23 May 2026 |
| `loader` | what starts the games and holds them | nds-bootstrap by Rocket Robz, ahezard, shutterbug2000, Pk11, Gericom and the DS-Homebrew contributors, commit `3791a9e6ceb03ed0c06463bf205a60583afa3e14`, 18 September 2026 |
| `title` | startup handoff and recovery pages for a missing or incomplete menu | TWiLight Menu++ with Porchlight changes |
| `boot-helper` | a small start program from TWiLight Menu++, with its source | the same |
| `installer` | puts Porchlight on a card and takes it off | our own |
| `desktop` | Setup, its launchers, guide and packaging tools | our own |
| `maker` | records previews from a person's own games; the whole source of its recorder is in `maker/recorder` | melonDS 1.1 by Arisotura and the melonDS team, changed |
| `start` | the porch with the lamp, shown when the console starts: its scene, the tools that pack it into `menu/booter`, and the shared code that program stands on | scene and tools our own; `start/universal` is TWiLight Menu++, commit `d3078436b`, 15 August 2026 |
| `word-sounds` | makes the menu's small sounds (`fxvocab-P.bin`) from numbers | our own |
| `facts` | facts about games, and who wrote them (`library-credits.md`) | Wikidata, Wikipedia, Universal-DB |

Porchlight is a **changed version** of TWiLight Menu++ and nds-bootstrap, and its preview recorder is a changed melonDS. It is not made, checked or supported by their makers. Their credits
stand in `menu/UPSTREAM-README.md` and `loader/UPSTREAM-README.md`. What we changed, and when: `CHANGES.md`.
Claude and Codex helped with implementation and testing under human direction.

## Build
`OFFICIAL=<unpacked official TWiLight Menu++> build/build.sh <new folder>` makes the kit; the head of that file says what it
needs. The version of the official TWiLight Menu++ is named in `installer/make_kit.py`.

To assemble Setup with Python 3.9 or newer, start in this folder and run
`python3 desktop/release/make_program.py NEW_FOLDER KIT_FOLDER OFFICIAL_FOLDER . --maker maker`
Use the kit built above and the unpacked official release. Setup checks the kit and copies the guide and licence texts.
The three recorders come from `maker/recorder/build.sh`, once for each system. Without `--maker maker` they are not needed, and Setup records no previews.
For the zip that people copy to the card by hand, unpack the Python download and run
`python3 desktop/release/make_card_zip.py PYTHON_DOWNLOAD OFFICIAL_FOLDER NEW.zip`

To bundle Python on a supported computer, see `desktop/release/pack_program.py`. It takes PyInstaller, NumPy, Pillow, lz4 and pypdfium2 from the folder you name.

## For homebrew

Home opens over a homebrew program in DSi mode and plays its sounds through the DSi's sound processor. It borrows that only if the program has left everything as the console starts with it: the sound processor off, its memory (blocks B and C) with the first processor, the address windows of those blocks as the official header has them (`MBK7 = 0x07C03740`, `MBK8 = 0x07403700`) and the speakers at 32 kHz with the whole mix on the ordinary channels (`SNDEXTCNT = 0x8008` or `0x800F`). Otherwise Home opens without sound.

A program that needs the sound processor or the other rate for itself can ask to be told before it is held. It has this block in its first processor's binary, on a boundary of 32 bytes:

```c
struct __attribute__((aligned(32))) {
    char     tag[16];           /* "HOME-PAUSE-ASKED", without an end */
    uint32_t zero[4];           /* 0 */
    volatile uint32_t ask;      /* not 0: Home is about to come. 0: nobody is there, or the visit is over */
    volatile uint32_t answer;   /* the program's: not 0, it is ready */
    uint32_t pad[6];
} notice = { "HOME-PAUSE-ASKED" };
```

Once in every picture the program looks at `ask`, through an address that is not cached. When it is no longer 0, the program puts away what it has of the above and sets `answer`. Home waits 20 pictures for that and comes then all the same. When `ask` is 0 again, the program clears `answer` and sets everything up as it was. Without Porchlight nobody ever writes there.

## Updates
`menu/updates` is the program that fetches a new version over Wi-Fi. `build/updates-page` names the page it asks, and `menu/romsel_dsimenutheme/arm9/source/porchlight/porchKeys.h` holds the public halves of the keys it trusts.
The DSi asks that page for a file and sends nothing about the person, the console or the games.

A DSi takes only updates that are signed with one of those keys. To give out a version of your own, put in your own page and your own keys:
1. Make an Ed25519 key, in a YubiKey (`ykman piv keys generate -a ed25519 9c public.pem`) or as a file (`openssl genpkey -algorithm ed25519 -out secret.pem`, then `openssl pkey -in secret.pem -pubout -out public.pem`). `python3 installer/yubikey.py lines public.pem` writes its public half the way `porchKeys.h` holds it.
2. `python3 installer/make_update.py KIT_FOLDER OFFICIAL_FOLDER NUMBER NEWS.txt NEW_FOLDER versions.txt --key public.pem SIGN_FOLDER` leaves `SIGN_FOLDER/head.bin` and stops. Sign that file with `installer/yubikey.py sign public.pem SIGN_FOLDER` or `openssl pkeyutl -sign -rawin -inkey secret.pem -in head.bin -out head.sig`. The same call again then makes the files for the page. Each version needs a higher number than the one before.
3. `python3 installer/make_kit.py --list KIT_FOLDER NEW_FOLDER/version.lst` puts the signed list into the kit, and `--check` says whether the kit may go out.

Steps 1 and 2 need the Python package `cryptography`. For a trial, build with `TRIAL_KEY=1` and leave `--key` out. Everybody has that key, so never give such a build to anyone.

## Version history
Keep the newest entry first in `versions.txt`. The first heading must use the version in `VERSION` and the date of that build. The build checks the text and produces `gameinfo/versions.bin`.

## What is not in here
- **Letters, skins, music, tables of other people.** The installer reads them out of the person's own official TWiLight Menu++.
- **Sound effects.** The finished program includes sound effects made with ElevenLabs. These effects are separate works governed by the ElevenLabs terms. The GPL does not cover them. You may not extract and redistribute them on their own. The source archive uses silent stand-ins and builds and runs without the original recordings. See [ElevenCreative Terms, Exhibit 4](https://elevenlabs.io/creative-terms).
- nds-bootstrap's ready-made inputs (1,437 files, sums in `build/loader-files.SHA256SUMS`): the build takes them from its repository.

## License
GNU General Public License, version 3: `LICENSE`. No warranty. Parts with their own terms: `LICENCES.md`.
