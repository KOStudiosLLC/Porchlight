#!/usr/bin/env python3
"""In the one folder for all saves every installed program has a save of its own (universal/include/common/savesFolder.h), every other game keeps the name it had,
and no place that builds a path into that folder leaves the name out. Breaks of the header and of a place must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, shutil, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; H = R / 'universal/include/common/savesFolder.h'; T = Path(__file__).with_suffix('.cpp')
F = ('romsel_dsimenutheme/arm9/source/main.cpp', 'romsel_dsimenutheme/arm9/source/fileBrowse.cpp', 'romsel_dsimenutheme/arm9/source/iconTitle.cpp', 'title/arm9/source/main.cpp')
def run(header):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'inc/common').mkdir(parents=True); (d / 'inc/common/savesFolder.h').write_text(header); [shutil.copy(H.parent / n, d / 'inc/common') for n in ('saveFile.h', 'firmFile.h')]; (d / 'run').mkdir()
        subprocess.run(['clang++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', str(d / 'inc'), str(T), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], cwd=d / 'run', capture_output=True, text=True)
def places(texts):
    """(those that put a file's name behind that folder, those of them that leave out whose it is)"""
    all_, bare = 0, []
    for f, t in texts.items():
        for l in t.splitlines():
            if re.search(r'twlmSavesFolder \+ "/" \+|TWiLightMenu/saves/|const std::string save = at \+', l):   # the second: whatever follows
                all_ += 1
                if 'nameInSavesFolder(' not in l: bare.append((f, l.strip()))
    return all_, bare
s = H.read_text(); r = run(s); print(r.stdout, end='')
if r.returncode: sys.exit('saves_folder_test: FAIL')
for name, a, b in (('no numbers', 'return whose + "-" + name;', 'return name;'), ('the kind left out', 'whose + "-"', 'whose.substr(9) + "-"'),
                   ('any folder of that depth', 'strncasecmp(folder.c_str() + at - title, "/title/", title)', 'false'), ('any letters', "!isxdigit((unsigned char)whose[i])", 'false'),
                   ('a save of its own is written over', 'look(save.c_str()).empty() || !there.empty()', 'look(save.c_str()).empty()'), ('its own name again', '|| !strncasecmp(name.c_str(), own.c_str(), numbers)', ''),
                   ('any folder of saves', '|| strncasecmp(save.c_str() + at - end, all, end)', ''), ('not said when it fails', 'return copy(save.c_str(), to.c_str());', 'copy(save.c_str(), to.c_str()); return Made::Whole;'),
                   ('the first save never said', 'nameInSavesFolder(folder, name) != name && ', 'nameInSavesFolder(folder, name) == name && '), ('the first save said every time', '&& SaveFile::look(pub.c_str()).empty() && SaveFile::look(prv.c_str()).empty()', '&& &pub != &prv'),
                   ('moved, not copied', 'return copy(save.c_str(), to.c_str());', 'return rename(save.c_str(), to.c_str()) ? Made::Unreadable : Made::Whole;')):
    assert s.count(a) == 1, name; r = run(s.replace(a, b)); print('control:', name, '-> caught' if r.returncode else '-> NOT CAUGHT')
    if not r.returncode: sys.exit('saves_folder_test: FAIL')
texts = {f: (R / f).read_text(errors='replace') for f in F}; n, bare = places(texts)
print(n, 'places name a file in that folder')
if bare or n != 17: print(*bare, sep='\n'); sys.exit('saves_folder_test: FAIL: a place without the program\'s numbers, or another number of places than was looked at')
# the menu's start of a DS game and Home's have one place for it since 25 Dec 2026 (there were two): both must ask there
one = ('const std::string savepath = gameSavePath(romFolderNoSlash, filename)', 'ini.SetString("NDS-BOOTSTRAP", "SAV_PATH", gameSavePath(folder, name))', 'return gameSavePath(at, name);')
if any(texts[F[0]].count(x) != 1 for x in one): sys.exit("saves_folder_test: FAIL: a start or Home's switch no longer asks gameSavePath() where the save lies")
o = 'TWiLightMenu/saves/") + nameInSavesFolder(folder, save)'; assert o in texts[F[0]]
if not places({**texts, F[0]: texts[F[0]].replace(o, 'TWiLightMenu/saves/") + save')})[1]: sys.exit('saves_folder_test: FAIL: control: a bare place in gameSavePath() is not caught')
f = F[0]; a = 'dsiWarePubPath = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, filename)'; assert a in texts[f]
g = F[3]; c = 'saves/") + nameInSavesFolder(romFolderNoSlash, savename)'; assert c in texts[g]
if not places({**texts, g: texts[g].replace(c, 'saves/") + savename')})[1]: sys.exit('saves_folder_test: FAIL: control: a bare place in the title program is not caught')
if not places({**texts, f: texts[f].replace(a, 'dsiWarePubPath = twlmSavesFolder + "/" + filename')})[1]: sys.exit('saves_folder_test: FAIL: control: a bare place is not caught')
def forgets(t):   # where the program started last is written anew without its save having been looked after first
    return [t[:m.start()].count('\n') + 1 for m in re.finditer(r'ms\(\)\.dsiWareSrlPath = (?!before)', t) if 'takeOverSharedSave(ms().dsiWareSrlPath' not in t[max(0, m.start() - 900):m.start()]]
for f in (F[0], F[3]):
    if texts[f].count('ms().dsiWareSrlPath = ') - texts[f].count('ms().dsiWareSrlPath = before') != 1 or forgets(texts[f]): sys.exit('saves_folder_test: FAIL: %s forgets the program started last before its shared save is taken over' % f)
    if not forgets(texts[f].replace('takeOverSharedSave(ms().dsiWareSrlPath', 'nothing(')): sys.exit('saves_folder_test: FAIL: control: a forgotten takeover is not caught')
print('control: a forgotten takeover -> caught, in both programs')
def asks(t):   # the first save is said before anything about this start is kept, and B leaves the one started last as it was
    a = t.find('ms().dsiWareSrlPath = std::string('); b = t.find('newSaveBegins(', a); c = t.find('ms().launchType', a); k = t.find('ms().saveSettings()', a); part = t[b:c]
    return 0 < a < b < c < k and 'ms().romPath' not in t[a:b] and 'createDSiWareSave(' not in t[a:b] and all('ms().dsiWare%sPath = before[%d]' % (n, i) in part for i, n in enumerate(('Srl', 'Pub', 'Prv', 'Bnr'))) and part.find('before[3]') < part.find('startRefused();')
if 'firstSaveOfInstalled(' not in texts[F[0]].split('static bool newSaveBegins(const sNDSHeaderExt &header')[-1][:700]: sys.exit('saves_folder_test: FAIL: what begins a new save is not asked of the rule')
if not asks(texts[F[0]]): sys.exit('saves_folder_test: FAIL: an installed program\'s first save is not said before the start is kept')
if asks(texts[F[0]].replace('ms().dsiWarePrvPath = before[2]; ', '')): sys.exit('saves_folder_test: FAIL: control: a path B does not put back is not caught')
print('control: a path B does not put back -> caught')
print('control: a bare place -> caught'); print('saves_folder_test: PASS')
