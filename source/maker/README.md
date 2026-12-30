# Preview clips from your own DS games

    python3 dsclip.py "My Game.nds" OUT --sheet look.png

makes `OUT/preview/<letter>/My Game/clip.pv` and `OUT/gamesfx/<letter>/My Game.wav`: ten seconds, the title and four lively scenes, with the game's own sound. It watches the opening, then plays up to sixteen minutes of the game by itself, with the buttons and the pen: past menus, names, languages and save questions, back and another way when nothing new comes. Copy the two folders to the card's `_nds/TWiLightMenu` folder. No clip, game or console file comes with this program and it has no list of games; it needs only your game file, reads it, and sends nothing anywhere.

Porchlight Setup asks which games, runs this program for each, and shows every clip before it goes on the card. In the packed Setup nothing else is needed.

By itself it needs Python 3 with numpy, lz4 and Pillow (for `--sheet` and `--still`), and the recorder for your system in `programs`, one file without libraries beside it. Each is built from the source in `recorder`; nothing is fetched:

    recorder/build.sh mac NEW_FOLDER        # on a Mac: Apple and Intel processors, macOS 10.15 and newer (11 on Apple's own)
    recorder/build.sh linux NEW_FOLDER      # on x86-64 Linux
    recorder/build.sh windows NEW_FOLDER    # anywhere with MinGW-w64

The same game and `--seed` give the same clip on all of them.

Code 0: clip written. Code 2: too few lively scenes, no clip written (`--anyway` writes the clip all the same). Code 1: any other error, with the reason. `--still FOLDER` also leaves the title as a standing picture there: `0.bin` for the menu's `preview/<letter>/My Game` folder, `0.png` to look at.

**How sure it is.** Every clip comes with a figure, "NN % sure", from how lively its middle scenes are. Below 55 it adds "doubtful": look before you use it, or use the title picture instead. The figure is a guess about liveliness: a menu over a rich, moving background can still score high, and a quiet game low.

**How good it is.** Judged by eye on 40 games it had never seen: 9 clips with real play, 14 fair ones (title, opening film, story scenes), 8 bad ones (menus, the title again and again) and 9 games refused. Of the 28 clips it was sure of, 23 were good or fair; all 3 doubtful ones were bad.

**Still look at `look.png`.** If a clip is dull, try `--seed 2` (it plays differently) or more `--minutes`. Hardest are games with long set-up pages, and games that want exact pen strokes. Games made only for the DSi do not start.

`test_maker.py` checks the whole path without a game.

**The recorder** is melonDS 1.1 (commit b86390e4428bf38ce4c1ce0e9ca446d6d25955e8, github.com/melonDS-emu/melonDS) without its window, and is GPL-3.0-or-later, like melonDS. `recorder/melonDS` is its source as we changed it on 14 to 26 September 2026: a saved state goes on exactly where it was, and sound does not drop out. `recorder/melonDS-changes.patch` has every change. Left out, because the recorder does not use them: its window (`src/frontend`), its network part (`src/net`), its icons and packaging tools. The makers of melonDS did not make or check this program. Other parts and their terms: `LICENCES.md`.
