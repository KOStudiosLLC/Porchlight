#!/usr/bin/env python3
"""previewPlaces.h: a game that has a preview, under its name or under its ID, is never taken for one without; and on a card with none
nothing is asked. The folder names come from the menu's own gamePreviewBucket() and noPlaceFor(). With required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re, subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]; S = ROOT / 'romsel_dsimenutheme/arm9/source'
src = (S / 'gamePreview.cpp').read_text(); rule = (S / 'previewPlaces.h').read_text()
def body(head):
    at = src.index(head); return src[at:src.index('\n}\n', at) + 3]
MAIN = r'''
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "previewPlaces.h"
namespace NavBeside { enum { Preview = 4 }; }
std::string file[1], beside[1]; char gameTid[1][5];
std::string navSlotFile(int i) { return file[i]; }
std::string navSlotBeside(int i, int) { return beside[i]; }
bool unread; bool navSlotBesideUnread(int) { return unread; }
PreviewPlaces places;
char gamePreviewBucket(const char *stem);
// The card, played: preview/ and its names in their order; `reads` counts what one tick asks for.
struct dirent { char d_name[32]; }; struct DIR { size_t at; };
std::vector<std::string> names; bool folder, broken; int reads, opened; dirent entry; size_t breaksAt = ~size_t(0);
const char *previewDir() { return "sd:/_nds/TWiLightMenu/preview"; }
#define F_OK 0
int access(const char *, int) { ++reads; if (!folder) errno = broken ? EIO : ENOENT; return folder ? 0 : -1; }
DIR *opendir(const char *) { ++reads; if (broken) { errno = EIO; return nullptr; } ++opened; return new DIR{0}; }
int closedir(DIR *d) { --opened; delete d; return 0; }
dirent *readdir(DIR *d) { ++reads; if (d->at == breaksAt) { errno = EIO; return nullptr; } if (d->at >= names.size()) return nullptr; strcpy(entry.d_name, names[d->at++].c_str()); return &entry; }
@BODY@
int main() {
	std::mt19937 random(7);
	const std::string first = "AbZz09_-[&\xC3\xE3 #qQ";
	for (int turn = 0; turn < 20000; ++turn) {
		// A card with previews for some games, each in the folder its first letter names, written large or small on the card.
		std::vector<std::string> has;
		places = {}; places.known = true;
		for (int n = random() % 4; n > 0; --n) {
			has.push_back(std::string(1, first[random() % first.size()]) + "bc");
			char folder[2] = {gamePreviewBucket(has.back().c_str()), 0};
			if (random() & 1 && folder[0] >= 'A' && folder[0] <= 'Z') folder[0] += 32;
			places.note(folder);
		}
		places.note("."); places.note(".."); places.note("_old"); places.note("");
		file[0] = std::string(1, first[random() % first.size()]) + "bc"; strcpy(gameTid[0], random() & 1 ? "Abc" : "qbc");
		beside[0] = random() % 8 ? "" : "sd:/x.menu.pv";
		bool there = !beside[0].empty();
		for (const auto &p : has) there |= p == file[0] || p == gameTid[0];
		unread = false;
		if (there) assert(!noPlaceFor(0) && !noPlaceFor(0, true));
		if (has.empty() && beside[0].empty()) assert(noPlaceFor(0));     // nobody's card: known at once
	}
	// "Recently played": where a preview would lie is only a guess. At rest it is asked for; while the row moves it holds nothing back.
	places = {}; places.none(true); file[0] = "Amber"; strcpy(gameTid[0], "YAAE"); beside[0] = "sd:/Amber.menu.pv"; unread = true;
	assert(!noPlaceFor(0) && noPlaceFor(0, true));
	unread = false;
	places = {}; file[0] = "Amber"; beside[0] = ""; strcpy(gameTid[0], "YAAE");
	assert(!noPlaceFor(0));                                              // not read yet
	places.none(false); assert(!noPlaceFor(0));                          // the card did not say
	places.none(true); assert(noPlaceFor(0));
	// A write into preview/, or one nobody can name, forgets what was read. The menu's own log beside it must not: it is written all the time.
	auto kept = [](const char *path) { places.asked = true; places.none(true); gamePreviewNoteChange(path); return places.known && places.asked; };
	assert(!kept(nullptr) && !kept("sd:/_nds/twilightmenu/preview") && !kept("sd:/_nds/twilightmenu/preview/a/amber/clip.pv"));
	assert(kept("sd:/_nds/twilightmenu/preview.log") && kept("sd:/_nds/twilightmenu/previews.txt") && kept("sd:/roms/nds/amber.sav"));
	places.none(true);
	// The reading itself. Two calls that say no after each other: it is over, or this game has waited long enough.
	for (int turn = 0; turn < 20000; ++turn) {
		places = {}; if (placesDir) closedir(placesDir); placesDir = nullptr; names = {".", ".."}; folder = true; broken = false; breaksAt = ~size_t(0);
		uint64_t want = 0;
		for (int n = random() % 40; n > 0; --n) { const char c = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_"[random() % 37]; want |= uint64_t(1) << PreviewPlaces::bit(c); names.insert(names.begin() + random() % (names.size() + 1), std::string(1, c)); }
		for (int n = random() % 4 ? 0 : random() % 400; n > 0; --n) names.insert(names.begin() + random() % (names.size() + 1), "._stray");
		const int fault = random() % 12;
		if (fault == 0) breaksAt = random() % (names.size() + 1);
		if (fault == 1) folder = false;
		if (fault == 2) { folder = false; broken = true; }
		if (fault == 3) broken = true;
		int games = 0, ticks = 0; const int writes = random() % 3 ? -1 : int(random() % 12);
		while (!places.asked) {
			for (int used = 0; placesLook(); ++used) {
				assert(reads <= 8 && used < 16); reads = 0; assert(places.asked || !places.known);
				if (++ticks == writes) { gamePreviewNoteChange("sd:/_nds/TWiLightMenu/preview/Q/Quartz/clip.pv"); names.insert(names.begin(), "Q"); want |= uint64_t(1) << PreviewPlaces::bit('Q'); used = 0; }
			}
			assert(++games < 12);                                        // however full it is, it comes to its end
		}
		assert(!opened && !placesDir);
		if (fault == 0 || fault == 2 || fault == 3) assert(!places.known);
		else if (fault == 1) assert(places.known && !places.there);
		else assert(places.known && places.there == want);
	}
	file[0] = ""; assert(!noPlaceFor(0));                                // a folder, or a tile that is not read
	puts("PASS a preview that is there is never denied, and a card without any is known at once");
}
'''
code = 'DIR *placesDir = nullptr;\n' + body('bool placesLook() {') + '\n' + body('bool noPlaceFor(int slot, bool unlooked = false) {') + '\n' + body('char gamePreviewBucket(const char *stem) {') + '\n' + body('void gamePreviewNoteChange(const char *path) {')
variants = [('real', '', '', ''), ('id-forgotten', 'code', ' && !places.has(gamePreviewBucket(gameTid[slot]))', ''), ('beside-forgotten', 'code', ' && (navSlotBeside(slot, NavBeside::Preview).empty() || (unlooked && navSlotBesideUnread(slot)))', ''),
    ('guess-taken-for-a-look', 'code', '(unlooked && navSlotBesideUnread(slot))', 'navSlotBesideUnread(slot)'), ('a-look-taken-for-a-guess', 'code', '(unlooked && navSlotBesideUnread(slot))', 'unlooked'),
    ('unread-taken-for-none', 'code', 'if (!places.known) return false;', ''), ('small-letters-lost', 'rule', "name[0] >= 'a' && name[0] <= 'z' ? name[0] - 32 : name[0]", 'name[0]'),
    ('log-forgets-all', 'code', '(!at[8] || at[8] == \'/\')', 'true'), ('write-forgets-nothing', 'code', "places.known = places.asked = false, places.step = 0", '(void)0'),
    ('write-goes-on-reading', 'code', ', places.step = 0', ''), ('all-in-one-go', 'code', 'n < 8', 'true'), ('said-before-the-end', 'code', 'places.none(false);', 'places.none(true);'),
    ('no-game-gets-a-turn', 'code', 'if (step % 16 == 15) return false;', ''), ('never-goes-on', 'code', 'if (step % 16 == 15) return false;', 'if (step % 16 == 15) { --places.step; return false; }'),
    ('left-open', 'code', 'if (placesDir) closedir(placesDir); placesDir = nullptr; };', 'placesDir = nullptr; };'), ('broken-off-taken-for-the-end', 'code', 'done(errno == 0)', 'done(true)'),
    ('unsure-taken-for-none', 'rule', 'known = sure;', 'known = true;')]
with tempfile.TemporaryDirectory(prefix='places-') as tmp:
    for name, where, old, new in variants:
        c, r = code, rule
        if where == 'code': assert c.count(old) == 1, name; c = c.replace(old, new)
        if where == 'rule': assert r.count(old) == 1, name; r = r.replace(old, new)
        d = Path(tmp) / name; d.mkdir(); (d / 'previewPlaces.h').write_text(r); (d / 'main.cpp').write_text(MAIN.replace('@BODY@', c))
        subprocess.run(['c++', '-std=c++20', '-O1', '-Wall', str(d / 'main.cpp'), '-o', str(d / 'check')], check=True)
        out = subprocess.run([str(d / 'check')], capture_output=True, text=True)
        if name == 'real': print(out.stdout, end=''); assert out.returncode == 0, out.stderr
        else: assert out.returncode != 0 and 'ssertion' in out.stderr, (name, out.stdout); print('PASS caught negative control:', name)
assert 'gamePreviewNoteChange(ok ? p.c_str() : nullptr);' in (S / 'navFsHooks.cpp').read_text()
print('PASS the write hook tells it')
