# Genre folders: where the list comes from

`gameinfo/groups.bin` tells the menu in which of the fifteen folders of "Genre" a game stands. It is made from two files here:

- `names.tsv`: 3,987 public game titles in several languages. The titles are those of `gameinfo/library.pack` (Wikidata, CC0). The folder of
  each was chosen by a language model on our own computer from the title, maker, genre and text of that public record, then corrected by the
  rules for well-known series. Nobody's own list of games went into it.
- `series.tsv`: our own words ("nintendogs", "ace attorney", "sudoku") for games whose whole title is not in the list.

Build it: `python3 tools/groups/groups.py OUT/gameinfo/groups.bin` (Python 3, nothing else).
Check it: `c++ -std=c++20 -I romsel_dsimenutheme/arm9/include tools/groups/test.cpp -o test && ./test OUT/gameinfo/groups.bin`

The menu asks in this order: the genre you chose yourself, the game's own title (six languages), its file name, a word of the title, a word
of the file name. A game nobody knows is in "Other games". `--codes FILE` adds a person's own choices by game code; such a file is private
and never part of a download.
