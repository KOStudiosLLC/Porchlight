#!/usr/bin/env python3
"""The tiles beside the page, read ahead (navPageAhead.cpp), with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]; S = ROOT / 'romsel_dsimenutheme/arm9/source'
STUBS = r'''
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
struct sNDSBannerSlot { u8 icon[512]; u16 titles[1][128]; };
extern char gameTid[41][5]; extern u8 romVersion[41], unitCode[41]; extern u16 headerCRC[41]; extern u32 a7mbk6[41];
extern bool isValid[41], isCutShort[41], isTwlm[41], isUnlaunch[41], bnrSysSettings[41], isDSiWare[41], isHomebrew[41], isModernHomebrew[41], requiresRamDisk[41];
extern int bnrWirelessIcon[41], requiresDonorRom[41], customIcon[41];
struct DirEntry { std::string name; bool isDirectory; std::string fullPath; u32 fileSize, fatTime; };
struct Settings { bool showCustomIcons = true, animateDsiIcons = true, secondaryDevice = false; int game = 0; std::string romfolder[2] = {"sd:/roms", "fat:/"};
	int getGameLanguage() { return game; } int getTitleLanguage() { return 0; } };
struct System { bool isRunFromSD() { return true; } };
Settings &ms(); System &sys(); extern int PAGENUM;
inline bool nameEndsWith(const std::string_view n, const std::vector<std::string_view> &ends) { for (auto e : ends) if (n.size() >= e.size() && n.substr(n.size() - e.size()) == e) return true; return false; }
void getGameInfo(bool, const char *, int, bool = false, bool = false);
bool navGameAhead(const char *, u16); bool navEntryServes(int); bool navIconKnownAbsent(const char *); bool navFolderInfoResident(const char *); bool navFolderIconAhead(const char *);
struct NavGameLocation { std::string was; bool ok; explicit NavGameLocation(const std::string &); ~NavGameLocation(); bool valid() const { return ok; } };
bool navIndexAheadHas(const char *, const char *, u32);
#define F_OK 0
extern size_t heapNow; struct Heap { size_t fordblks; }; inline Heap mallinfo() { return {heapNow}; } inline void *sbrk(int) { return nullptr; } extern "C" char *fake_heap_end;
namespace NavListing { inline int rowIconType(const char *) { return 0; } }
#define access playedAccess
int access(const char *, int);
'''
hook = ('navPageAhead.cpp', 'if (navPageAheadMinds(path)) { forget(); inner.again(); }', '(void)path;')
variants = [('real', []),
    ('renames-unheard', [hook]),
    ('place-alone', [('navPageAhead.cpp', ' && size == e.fileSize && time == e.fatTime && name == e.name', '')]),
    ('settings-unasked', [('navPageAhead.cpp', 'madeWith == settingsNow() && ', '')]),
    ('folder-unasked', [('navPageAhead.cpp', ' && madeIn == here', '')]),
    ('page-kept-unasked', [('navPageAhead.cpp', '!known[k] || ', '')]),
    ('icons-not-minded', [('navPageAheadRule.h', '"/icons", ', '')]),
    ('game-settings-not-minded', [('navPageAheadRule.h', '"/gamesettings", ', '')]),
    ('every-write-minded', [('navPageAheadRule.h', 'return rest.size() < 2;', 'return true;')]),
    ('page-left-forgotten', [('navPageAhead.cpp', '		slotKeep(k, room[at]);\n		places[at].whole = true;', '		places[at].index = -1;')]),
    ('half-read-forgotten', [('navPageAhead.cpp', 'if (job >= 0) places[job].index = -1; stop(); }', 'stop(); }')]),
    ('unopened-kept-ahead', [('navPageAhead.cpp', ' && (isValid[40] || NavListing::rowIconType(name))', '')]),
    ('unopened-kept-behind', [('navPageAhead.cpp', '!isValid[k] || ', '')]),
    ('memory-never-back', [('navPageAhead.cpp', 'if (room && heapFree() < 256 * 1024) { room.reset(); refused = true; }', '')]),
    ('first-game-not-asked', [('navPageAhead.cpp', 'if (p.index % Page == 0) who = job;', '')]),
    ('folder-writes-unheard', [('navPageAhead.cpp', '{ forget(); inner.again(); }', '{ forget(); }')]),
    ('folder-of-another', [('navPageAhead.cpp', ' && inner.folder == bare(madeIn)', '')]),
    ('folder-place-alone', [('navPageAhead.cpp', 'inner.places[i].is(index, row[index])', 'inner.places[i].index == index')]),
    ('folder-settings-unasked', [('navPageAhead.cpp', 'inner.room && inner.with == settingsNow() && ', 'inner.room && ')]),
    ('folder-read-here', [('navPageAhead.cpp', 'NavGameLocation there(inner.folder + "/" + p.name);', 'NavGameLocation there(bare(madeIn) + "/" + p.name);')]),
    ('folder-unopened-kept', [('navPageAhead.cpp', '!inner.asked[i] || (!isValid[40] && !NavListing::rowIconType(name))', '!inner.asked[i]')]),
    ('folder-memory-kept', [('navPageAhead.cpp', 'inner.who = -1; inner.room.reset(); }', 'inner.who = -1; }')]),
    ('folder-own-picture-unseen', [('navPageAhead.cpp', 'if (ms().showCustomIcons && !navIconKnownAbsent(name)) continue;', '')]),
    ('nothing-makes-room', [('navPageAhead.cpp', 'away > 1 || (!away && !itself)', 'false')])]
with tempfile.TemporaryDirectory(prefix='page-ahead-') as tmp:
    for name, changes in variants:
        work = Path(tmp) / name; (work / 'common').mkdir(parents=True); (work / 'stubs.h').write_text(STUBS)
        for h in ('ndsheaderbanner.h', 'fileBrowse.h', 'dirEntry.h', 'iconTitle.h', 'navCatalogue.h', 'navListing.h', 'navGameKey.h', 'navLibrary.h', 'malloc.h', 'unistd.h', 'common/systemdetails.h', 'common/twlmenusettings.h'):
            (work / h).write_text('#pragma once\n#include "%sstubs.h"\n' % ('../' if '/' in h else ''))
        for f in ('navPageAhead.cpp', 'navPageAhead.h', 'navPageAheadRule.h', 'slotRecord.h'):
            text = (S / f).read_text()
            for file, old, new in changes:
                if file == f: assert text.count(old) == 1, (name, old, text.count(old)); text = text.replace(old, new)
            (work / f).write_text(text)
        subprocess.run(['c++', '-std=c++20', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Wno-unused', '-Wno-unused-parameter', '-I' + str(work),
            str(ROOT / 'tools/host-tests/nav_page_ahead_test.cpp'), str(work / 'navPageAhead.cpp'), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check')], capture_output=True, text=True)
        if not changes: print(r.stdout, end=''); assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and 'ssertion' in r.stderr, (name, r.stdout, r.stderr); print('PASS caught negative control:', name)
