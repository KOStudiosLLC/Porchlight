<p align="center">
  <img src="media/banner.webp" width="100%" alt="Porchlight: a red porch lamp clicks on at night, a moth wakes up on the name and flies around the light">
</p>

<h3 align="center">A home menu for the Nintendo DSi.<br>Pause a game, play another, and come back to where you were.</h3>

<p align="center">
  <a href="https://github.com/KOStudiosLLC/Porchlight/releases/tag/v0.3-beta1"><img src="media/button-download.png" height="48" alt="Download 0.3 beta 1"></a>&nbsp;
  <a href="https://kostudiosllc.github.io/Porchlight/"><img src="media/button-features.png" height="48" alt="See everything it does"></a>&nbsp;
  <a href="https://kostudiosllc.github.io/Porchlight/guide.html"><img src="media/button-guide.png" height="48" alt="Installation guide"></a>
</p>

<p align="center">Free and open source. Built on TWiLight Menu++. Nothing on the DSi itself is changed.</p>

<p align="center"><a href="https://kostudiosllc.github.io/Porchlight/#films"><img src="media/watch.webp" width="720" alt="Watch the trailer: a new home for your DSi"></a></p>

<table>
<tr>
<td width="50%" valign="top" align="center">
<img src="media/pause.webp" width="360" alt="A rocket game shrinks into the menu as a photo, then goes on from the same height">
<h3>Tap POWER. Your game waits.</h3>
<p>Home opens over it. Tap again and you're back in the same moment.</p>
</td>
<td width="50%" valign="top" align="center">
<img src="media/swap.webp" width="360" alt="Quick Swap: six paused games as photos; two are pulled away and brought back">
<h3>Tap twice for Quick Swap.</h3>
<p>Up to six paused games lie in front of you. They're still there after you turn the DSi off. Hold <b>X</b> to clear them away, press <b>Y</b> to bring one back.</p>
</td>
</tr>
</table>

<table>
<tr>
<td width="25%" valign="top" align="center">
<img src="media/start.webp" width="210" alt="A game's box opens, its card slides in, and beads build its icon">
<h4>Games start in style</h4>
<p>The card slides in, and beads in the game's own colours build its picture.</p>
</td>
<td width="25%" valign="top" align="center">
<img src="media/folders.webp" width="210" alt="Folders by genre open and close, games fly in and out">
<h4>Folders sort themselves</h4>
<p>By genre, from A to Z, or your own. Your files stay where they are.</p>
</td>
<td width="25%" valign="top" align="center">
<img src="media/box.webp" width="210" alt="A game's box turns, opens, and the card comes out">
<h4>A page for every game</h4>
<p>Turn the box, open it, take out the card. Choose the language and how the game runs.</p>
</td>
<td width="25%" valign="top" align="center">
<img src="media/volume.webp" width="210" alt="Bars for volume and brightness over the menu">
<h4>Volume and brightness</h4>
<p>Change them without leaving what you're doing.</p>
</td>
</tr>
</table>

> **This is a beta.** Back up your whole SD card before you install it.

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

- Every game tested so far can be paused, but not every game has been tested.
- Homebrew and DSi games close when you start another game. Porchlight asks first.
- A paused game can stop working after an update, so save and close your games before you update.
- Porchlight includes no games, and no artwork, music or video from games.

## Something's wrong?

[Open an issue](https://github.com/KOStudiosLLC/Porchlight/issues/new/choose) and say what you pressed just before it happened. A photo or a short video helps a lot. We read them all, but we can't promise a reply or a fix.

Please don't ask the TWiLight Menu++ or nds-bootstrap teams for help with Porchlight. They didn't make it and don't support it.

## Tips

Porchlight is free. Tips are optional: [tip jar](https://ko-fi.com/yolomar).

## Source

The complete source is in [`source`](source), and [its README](source/README.md) explains how to build it. The same files are in the source archive of each release.

## Credits and licence

Porchlight is a changed version of [TWiLight Menu++](https://github.com/DS-Homebrew/TWiLightMenu) and [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap) by Rocket Robz and the DS-Homebrew contributors. It wouldn't exist without their work.

Published by KO Studios under the [GNU General Public License, version 3](LICENSE). Parts with their own terms are listed in [LICENCES.md](source/LICENCES.md). Claude and Codex helped to build and test it.

The finished program includes sound effects made with ElevenLabs. They fall under the [ElevenLabs terms](https://elevenlabs.io/creative-terms), not the GPL, and may not be extracted and passed on by themselves. The source uses silent stand-ins.

The moving pictures are recorded in an emulator at real speed and show sample games made for this page. Nintendo DSi is a trademark of Nintendo. Porchlight is not affiliated with Nintendo.
