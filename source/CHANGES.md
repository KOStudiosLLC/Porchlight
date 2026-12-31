# What was changed, and when

**Porchlight 0.3 beta 3 by KO Studios.** Fixes for pausing, Home and Setup, found while playing on a real DSi.

**Porchlight 0.3 beta 2 by KO Studios.** Setup records previews with sound from a person's own games, makes manuals from a PDF or pictures, and gets every box front ready for the menu. The preview recorder is a changed melonDS 1.1; its changes are in `maker/recorder/melonDS-changes.patch`.

**Porchlight 0.3 beta 1 by KO Studios.** Paused games keep their pictures in Recent, folders and Quick Swap. Hold X in Quick Swap to close games in sequence. Release to stop. Setup prepares space for six paused games and a temporary slot.

All changes are to the two programs at the commits named in `README.md`, made between September and December 2026.

**September 2026.** The menu builds with today's tools. Games stand as cases, cards and folders on the top screen and glide with the row.
Folders open and close as folders. A page about each game with its case and booklet. Recent games. Picking up, moving, hiding and
deleting. A pill for volume and light. One table for all buttons. First version of Home over a running game.

**15 to 18 December 2026.** Home draws without the 3D part of the console, so the game's own picture can stay. The game's sound stops and goes on.
The first games lie aside and go on.

**21 and 22 December 2026.** Closing and switching a game as scenes. Boxes, cards and titles drawn for games without artwork. Facts
for games from Wikidata and Wikipedia. The menu's own sounds. Page turns and drops without waiting. The game's picture stays when Home opens.

**23 and 24 December 2026.** Settings and Manual open at once. A scene while a game is prepared. The pill over a running game. Home for DSi games and
for games that draw their picture line by line. Many repairs for single faults.

**24 December 2026, for this release.** Names of people and machines out. Other people's pictures, letters, music and sounds out; new bubbles, plain sounds,
new memory code for Slot-2 (`myMalloc.c`). A first manual page. The installer.

**25 December 2026.** The menu's own start: a porch whose lamp is switched on. The games come first when nothing was played yet. Home from every row, with the
page of the paused game kept. Settings and Manual now use the Porchlight name. The Manual includes SD card troubleshooting. A drawn label for a card nobody knows. Plainer
words in Setup, the guides and the menu. Nintendo's two tables for game cards are out of the programs; Setup takes them from the person's own official TWiLight Menu++.

**26 and 27 December 2026.** Home can resume a supported game, ask before closing it and browse folders while a game is paused.
Brightness changes in Home now use a separate command from launch audio. Setup repairs an interrupted final write and preserves
pre-existing settings during removal. The package includes version history and a recovery screen for missing menu files.

**27 December 2026.** The main menu groups games by genre or name and can show all games in one list. Each game keeps its real path. Game Options can correct a genre. The menu gives feedback while creating a folder. After closing a game, Home responds to a POWER tap with a visual cue. Audio depends on the active sound output.

**27 December 2026, Quick Swap and sound.** Color returns across the upper picture during a slow switch. With six games paused, A or a tap can resume an existing game instead of starting the seventh. Canceling the new start clears the choice of which game to close. Home now uses the same audio checks for homebrew and DSi software when the sound processor is idle.

**28 December 2026.** A paused game has the same framed picture in Recent, in folders and in Quick Swap. The picture moves between Home and Quick Swap instead of being drawn anew, and changes direction when another button is pressed. Closing a game from the row pulls its picture into the slot and puts the cartridge back in its box. The pictures slide at the full speed of the screen. A second POWER tap opens Quick Swap from every place in Home. Home answers at once while it prepares a theme. The booklet in Details keeps the title and the button line in place.

**29 and 30 December 2026, for 0.3 beta 2.** A game without box art has its own drawn box from the first moment, and the box of the next homebrew game is read ahead in every list. A dark theme writes the box's words in its own colours at once, and the lower screen no longer goes black for a moment while another theme comes. The start of a small homebrew program picks its pace as for every other game. Genre and A to Z folders show their first games while the selection rests on them, like folders of the card.

**30 December 2026, for 0.3 beta 3.** An SD card that needs longer than a few milliseconds no longer makes Home refuse its own pictures, letters and sound for the whole visit; it is given half a second and asked again. The first pause of a game that went on after the console was off is drawn in the theme's colour. The small picture of a paused game is always the one of its latest pause. The first move up or down in Home slides the other row in with its own icons. The row of games stays away while a manual opens. Setup passes over a damaged cover picture and a game file whose name a card cannot hold, goes on without a picture viewer, and leaves other people's folders alone.

## Good to know
- Setup keeps the original TWiLight Menu++ title program on the card and installs a matching Porchlight title program. Removing Porchlight restores the original.
- Save in each suspended game and close it before changing versions. A different loader or Home image can make suspended games unable to resume.
