# Porchlight

**A home menu for the Nintendo DSi.** Pause a game, play another, and come back to where you were.

| ![Recent games on both screens](media/recent.png) | ![A paused game waiting in Home](media/paused.png) | ![Quick Swap with six paused games](media/quick-swap.png) |
|:---:|:---:|:---:|
| Your recent games come first | Tap **POWER** to pause | Tap it twice for **Quick Swap** |

**[Download 0.3 beta 1](https://github.com/KOStudiosLLC/Porchlight/releases/tag/v0.3-beta1)** · [See everything it does](https://kostudiosllc.github.io/Porchlight/) · [Installation guide](https://kostudiosllc.github.io/Porchlight/guide.html)

> **This is a beta.** Back up your whole SD card before you install it.

## What it does

- **Pause a game with one tap.** Home opens over it. Tap again and you're back in the game.
- **Quick Swap.** Tap twice and switch between up to six paused games. They're still there after you turn the DSi off.
- **Folders that sort themselves.** By genre, from A to Z, or your own folders. Your files stay where they are.
- **A page for every game.** Turn the box around, open it, and choose the language and how the game runs.
- **Volume and brightness** without leaving what you're doing.

## What you need

- A **Nintendo DSi** that already starts TWiLight Menu++ from a FAT32 SD card.
- The official **[TWiLight Menu++ v27.25.1](https://github.com/DS-Homebrew/TWiLightMenu/releases/tag/v27.25.1)** on that card.
- A computer with a card slot.

This beta is not for the 3DS or 2DS, and not for flashcards. Pausing and Quick Swap don't work there, and the rest hasn't been tested.

## Download

| For | File | Size |
|---|---|---:|
| Windows 11, 64-bit Intel or AMD | [Porchlight-0.3-beta1-Windows.zip](https://github.com/KOStudiosLLC/Porchlight/releases/download/v0.3-beta1/Porchlight-0.3-beta1-Windows.zip) | 36.6 MB |
| Mac with Apple silicon | [Porchlight-0.3-beta1-Mac.dmg](https://github.com/KOStudiosLLC/Porchlight/releases/download/v0.3-beta1/Porchlight-0.3-beta1-Mac.dmg) | 42.0 MB |
| Linux, 64-bit Intel or AMD, glibc 2.28 or newer | [Porchlight-0.3-beta1-Linux.tar.gz](https://github.com/KOStudiosLLC/Porchlight/releases/download/v0.3-beta1/Porchlight-0.3-beta1-Linux.tar.gz) | 39.7 MB |
| Any computer with Python 3.9 or newer, Intel Macs too | [Porchlight-0.3-beta1-Python.zip](https://github.com/KOStudiosLLC/Porchlight/releases/download/v0.3-beta1/Porchlight-0.3-beta1-Python.zip) | 30.7 MB |
| Source code | [Porchlight-0.3-beta1-source.tar.gz](https://github.com/KOStudiosLLC/Porchlight/releases/download/v0.3-beta1/Porchlight-0.3-beta1-source.tar.gz) | 12.0 MB |

You can compare your download with [SHA256SUMS](https://github.com/KOStudiosLLC/Porchlight/releases/download/v0.3-beta1/SHA256SUMS).

## Install

1. If Porchlight or paused games are already on the card, save inside each game and close it.
2. Turn the DSi off, put its card in the computer and **back up the whole card**.
3. Unpack the download and open the start file: **Start on Windows.bat**, **Start on Mac**, or `./start-on-linux.sh`.
4. Choose your card, then **Put Porchlight on the card**. Nothing changes before you say yes.

Setup keeps every file it replaces, leaves your games and saves alone, and can take Porchlight off again. The DSi's own memory is never touched. Updates, removal and card problems are covered in the [guide](https://kostudiosllc.github.io/Porchlight/guide.html).

## Good to know

- Some games can't be paused.
- You can pause and resume homebrew, but it closes when you start another game.
- A paused game can stop working after an update, so save and close your games before you update.
- Porchlight includes no games, and no artwork, music or video from games.

## Something's wrong?

[Open an issue](https://github.com/KOStudiosLLC/Porchlight/issues/new/choose) and say what you pressed just before it happened. A photo or a short video helps a lot. We read them all, but we can't promise a reply or a fix.

Please don't ask the TWiLight Menu++ or nds-bootstrap teams for help with Porchlight. They didn't make it and don't support it.

## Source

The complete source is in [`source`](source), and [its README](source/README.md) explains how to build it. The same files are in the source archive of each release.

## Credits and licence

Porchlight is a changed version of [TWiLight Menu++](https://github.com/DS-Homebrew/TWiLightMenu) and [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap) by Rocket Robz and the DS-Homebrew contributors. It wouldn't exist without their work.

Published by KO Studios under the [GNU General Public License, version 3](LICENSE). Parts with their own terms are listed in [LICENCES.md](source/LICENCES.md). Claude and Codex helped to build and test it.

The finished program includes sound effects made with ElevenLabs. They fall under the [ElevenLabs terms](https://elevenlabs.io/creative-terms), not the GPL, and may not be extracted and passed on by themselves. The source uses silent stand-ins.

The pictures come from an emulator and show sample games made for this page. Nintendo DSi is a trademark of Nintendo. Porchlight is not affiliated with Nintendo.
