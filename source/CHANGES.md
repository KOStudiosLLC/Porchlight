# What was changed, and when

**Porchlight Beta 5 by KO Studios.** Updates over Wi-Fi: Porchlight finds a new version, fetches it and puts it in at the next start. If that one does not start well, the old one comes back. Notifications open what they tell about. The game preview stops while Your DSi is open. The TWiLight Menu++ from before can stay on the same card, and the DSi switches between the two.

**Porchlight Beta 4 by KO Studios.** Fixes for sound after a pause, for homebrew, for DS games set to DSi mode, for Quick Swap and for manuals made on a Mac. Setup makes cartridge labels. A plain zip for people who copy files to the card by hand.

**Porchlight Beta 3 by KO Studios.** Fixes for pausing, Home and Setup, found while playing on a real DSi.

**Porchlight Beta 2 by KO Studios.** Setup records previews with sound from a person's own games, makes manuals from a PDF or pictures, and gets every box front ready for the menu. The preview recorder is a changed melonDS 1.1; its changes are in `maker/recorder/melonDS-changes.patch`.

**Porchlight Beta 1 by KO Studios.** Paused games keep their pictures in Recent, folders and Quick Swap. Hold X in Quick Swap to close games in sequence. Release to stop. Setup prepares space for six paused games and a temporary slot.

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

**29 and 30 December 2026, for Beta 2.** A game without box art has its own drawn box from the first moment, and the box of the next homebrew game is read ahead in every list. A dark theme writes the box's words in its own colours at once, and the lower screen no longer goes black for a moment while another theme comes. The start of a small homebrew program picks its pace as for every other game. Genre and A to Z folders show their first games while the selection rests on them, like folders of the card.

**31 December 2026, for Beta 4.** Setup turned the colours of a manual's pages with a matrix product that numpy's OpenBLAS gets wrong on Macs with Apple chips when several threads multiply at once; it adds them up by itself now. A game that records its own sound while it is left by Quick Swap no longer writes up to 32 bytes into the memory of the game that takes its place. A DS game set to DSi mode starts as the DS game it is, with the fast processor, so Home comes to it and it takes a place among the paused games. A manual may have 500 pages. Setup makes a cartridge's label from a picture beside the game. The rest of Home is no longer read inside the second processor's blank interrupt after a game came back from the card: up to an eighth of a second there made a game's sound alarm lose beats for good. What a game records left and right goes on in step at every return. POWER pressed while a paused game loads brings Home. A homebrew program that keeps a transfer armed for good is paused after four attempts; before, it was asked again for ever and lost one picture in three. The volume and brightness display stands over the scene that starts a game. Brightness shows over a running game although the power chip says nothing of the button there: while SELECT is down the level itself is read. Over a running game the display is put in for the whole picture in the blank and taken out below its own rows, with whatever sprite place, colours or memory it borrows given back; before, it gave way whenever the game was late, and for good after one late write. It has no place on a screen whose picture memory is all in use without any for sprites (a few of 363 saved scenes), and it waits for the first picture of a screen that is off. Quick Swap brings back the edges of the main screen's windows, which cannot be read: they are measured by captures nobody sees, one for each window that is on (Super Princess Peach had her sprites cut below row 96 after a swap). A game kept by a held POWER keeps the photo of its moment. Homebrew's box is made from `boxart/<file name>.png` as well as from a picture beside the program, and its cartridge keeps the program's icon.

**30 December 2026, for Beta 3.** An SD card that needs longer than a few milliseconds no longer makes Home refuse its own pictures, letters and sound for the whole visit; it is given half a second and asked again. The first pause of a game that went on after the console was off is drawn in the theme's colour. The small picture of a paused game is always the one of its latest pause. The first move up or down in Home slides the other row in with its own icons. The row of games stays away while a manual opens. Setup passes over a damaged cover picture and a game file whose name a card cannot hold, goes on without a picture viewer, and leaves other people's folders alone.

**1 January 2027, after Beta 4.** Games at the top of the card stand in the row of games, or in its letter folders, when there are games in folders too; until now they were left out. The files that start the console or another menu from there (BOOT.NDS, ntrboot.nds, LAUNCHER.nds, UNLAUNCH.DSI) are not listed unless hidden files are shown.

Home opens over homebrew built with an older library (libnds up to 1.8, and programs made with its start routine, like many BlocksDS ones): the loader did not know the place where such a program says how far memory goes, so Home stayed away and a tap on POWER restarted the console.

A tap on POWER in a DSiWare title or in DSi-mode homebrew no longer waits for a transfer of the SD card that is over. Two notes in the card controller's status stand until a program's driver takes them back, and not every driver does; Home took them for work under way and put the tap off for six seconds or longer.

A tap on POWER in a DSiWare title or in DSi-mode homebrew no longer stops the console for good. There the second processor's part of Home runs in the main memory, which most programs give to that processor first; while it waited for the first one, that one got nothing from the memory any more and never answered. The first processor comes first now, from the tap until the program goes on.

After such a program was closed in Home, the next one did not start: both screens stayed on one colour. There the first processor waited for the second one's answer by reading the main memory without a pause, and left it no turn to answer. It leaves one now.

## Good to know
- Setup keeps the original TWiLight Menu++ title program on the card and installs a matching Porchlight title program. Removing Porchlight restores the original.
- Save in each suspended game and close it before changing versions. A different loader or Home image can make suspended games unable to resume.

**2 January 2027.** A homebrew program can ask to be told before Home opens over it, so that it can put the sound processor and the speakers' other rate away first and have them back afterwards (`README.md`, "For homebrew"). Home was silent over such a program until now. Home also opens over homebrew built with BlocksDS from January 2027 on, whose start routine is written in C: the loader did not find the place where it says how far memory goes. In some of these programs (RoBrew is one) that routine does not carry the number the loader knew it by. It is now also known by what it does, choosing between the three sizes of memory there are. Without that, Home was not there in such a program and POWER did not pause it. And a program built with that BlocksDS that has an interrupt at a screen line (RoBrew, and apvp on its menu) stood still at the tap, and the console then started again into the menu or not at all. For one picture before Home opens, the loader notes what such an interrupt writes to the screen's registers, by way of the processor's exceptions. It dropped the cache line in which the console's exception code had just left the place to go back to. In older programs that place is not cached and nothing was lost.
