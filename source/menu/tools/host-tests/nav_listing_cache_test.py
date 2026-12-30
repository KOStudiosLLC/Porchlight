#!/usr/bin/env python3
"""RAM folder listings: the real listing code and write hooks against a fake card.

    python3 tools/host-tests/nav_listing_cache_test.py

Pastes the EXACT production code into nav_listing_cache_test.cpp - fileBrowse.cpp's
getDirectoryContents() and the helpers it calls, navListingInputs.h (navListing.h,
navFolderOrder.h and navFolderOrderStore.h are included as they are), navFsHooks.cpp's
write wrappers and navCatalogue.h's capacity rules - compiles it under ASan and UBSan
with navListingCache.cpp and the REAL CIniFile (universal/source/common/inifile.cpp,
its fopen() routed so a save reaches the write wrapper as it does on the console),
and runs it in a scratch directory where the menu's INI paths are real files, as
nav_reorder_test does. Part G is built again with each of the signature's non-setting
inputs taken out, and must then fail. Then checks, from the sources and (when a build
has left one) the linked ARM9 map, that every path-based call that can change a
listing is wrapped, and that every input the scan reads is in navListingSignature().
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
src = root / 'romsel_dsimenutheme/arm9/source'
inc = root / 'romsel_dsimenutheme/arm9/include'
uni = root / 'universal'
browse = (src / 'fileBrowse.cpp').read_text()
hooks = (src / 'navFsHooks.cpp').read_text()
listing_h = (src / 'navListing.h').read_text()
inputs_h = (src / 'navListingInputs.h').read_text()
catalogue_h = (src / 'navCatalogue.h').read_text()
makefile = (root / 'romsel_dsimenutheme/arm9/Makefile').read_text()


def braced(source, start):
    """From `start` to the brace that closes the first '{' after it."""
    brace = source.index('{', start)
    depth, end = 1, brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return end


def function(source, signature):
    # A template's own "template <...>" line comes with it.
    m = re.search(r'^(?:template <[^>\n]*>\n)?' + re.escape(signature) + r'\s*\(', source, re.M)
    assert m, ('missing', signature)
    # Past the parameter list first: a default argument can hold braces ("= {}").
    depth, end = 1, m.end()
    while depth:
        depth += (source[end] == '(') - (source[end] == ')')
        end += 1
    return source[m.start():braced(source, end)]


def struct(source, name):
    m = re.search(r'^struct ' + re.escape(name) + r'\s*\{', source, re.M)
    assert m, ('missing struct', name)
    end = braced(source, m.start())
    assert source[end] == ';'
    return source[m.start():end + 1]


# --- navCatalogue.h's capacity rules, verbatim ------------------------------------
capacity = []
for name in ('NAVCAT_MAX_ENTRIES', 'NAV_DIRINFO_PAGE_ENTRIES', 'NAV_DIRINFO_MAX_PAGES', 'NAV_DIRINFO_MAX_ENTRIES'):
    m = re.search(r'^#define ' + name + r' .*$', catalogue_h, re.M)
    assert m, name
    capacity.append(m.group(0))
for name in ('static inline int navDirectoryEntryCapacity', 'static inline bool navDirectoryCanAppend'):
    capacity.append(function(catalogue_h, name))

# --- navListingInputs.h, verbatim but for the include the harness stands in for (the
# capacity rules pasted above); its CIniFile is the real one ------------------------
for line in ('#pragma once', '#include "navCatalogue.h"'):
    assert inputs_h.count(line) == 1, ('navListingInputs.h', line)
inputs_text = (inputs_h.replace('#pragma once', '// #pragma once: pasted into the harness')
                       .replace('#include "navCatalogue.h"', "// navCatalogue.h: its capacity rules are pasted above"))

# --- fileBrowse.cpp, verbatim ----------------------------------------------------
# The static_asserts that pin navListing.h's constants to libfat's and TWLSettings'
# come too: here they pin them to the harness's stand-ins.
pins = [a for a in re.findall(r'^static_assert\(.*?\);$', browse, re.M | re.S) if 'NavListing::' in a]
assert len(pins) == 2, ('navListing.h pins', len(pins))
# The menu's own (Home has none). The heap it asks for room is the harness's.
own = browse.index('extern "C" char *fake_heap_end;\nstatic bool navPlayedAhead()')
ahead = browse[browse.index('static struct { CIniFile recent, times;'):browse.index('#ifdef HOME_GUEST\nstatic bool navPlayedAhead()')] + 'static struct { size_t fordblks; } hostHeap = {32u << 20};\n' \
    + browse[own:browse.index('#endif', own)].replace('extern "C" char *fake_heap_end;\n', '').replace('sbrk(0)', '&hostHeap').replace('fake_heap_end', '&hostHeap').replace('mallinfo()', 'hostHeap')
names = 'namespace NavGames { static bool found = false; static bool on() { return found; } static std::string key() { return ms().romfolder[ms().secondaryDevice]; } }   // a folder of the card (navGames.h)\n'
listing = '\n\n'.join([names, function(browse, 'static bool navOrderIsAside'), function(browse, 'static bool navFoldersShown'), function(browse, 'int navRowSort'), ahead, function(browse, 'bool extension'), function(browse, 'bool nameEndsWith')] + pins + [
    function(browse, sig) for sig in (
        'void recalculateBoxesCount', 'static void navApplySortInputs', 'static u32 navListingSignature',
        'static bool navOrderListing',)] + [
    'static struct { void drop() {} } listAhead;   // the reader that goes ahead of a press\n'] + [
    function(browse, 'static void navReadFolder').replace('static void navReadFolder(', 'void getDirectoryContents(')])
direntry = struct((src / 'dirEntry.h').read_text(), 'DirEntry')

# --- navFsHooks.cpp, verbatim but for two includes the harness stands in for -----
assert hooks.count('#include <reent.h>') == 1 and hooks.count('#include "navCatalogue.h"') == 1
hooks_text = (hooks.replace('#include <reent.h>', '// <reent.h>: struct _reent is the harness\'s')
                   .replace('#include "navCatalogue.h"', '// navCatalogue.h: navCatalogueNoteChange() is the harness\'s')
                   .replace('#include "fileBrowse.h"', 'void navPlayedForget();')
                   .replace('#include "navGames.h"', 'namespace NavGames { void heard(const char *) {} }   // navGames.h: its own test is nav_games_found_test.py'))

template = Path(__file__).with_suffix('.cpp').read_text()


def generate(listing_code):
    text = template
    for marker, part in (('// PRODUCTION_CAPACITY_RULES', '\n'.join(capacity)),
                         ('// PRODUCTION_LISTING_INPUTS', inputs_text),
                         ('// PRODUCTION_DIRENTRY', direntry),
                         ('// PRODUCTION_LISTING_CODE', listing_code),
                         ('// PRODUCTION_FS_HOOKS', hooks_text)):
        assert text.count(marker) == 1, marker
        text = text.replace(marker, part)
    return text


out = Path(os.environ.get('BUILDER2_FIXTURE_ROOT') or tempfile.mkdtemp(prefix='nav-listing-cache-'))
out.mkdir(parents=True, exist_ok=True)
SAN = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-sanitize-recover=all']
INC = ['-I', str(src), '-I', str(inc), '-I', str(uni / 'include')]

# The real CIniFile, as nav_reorder_test builds it, with its fopen() routed to the
# harness's iniFopen(); stringtool.cpp only needs newlib's integer-only vasiprintf
# mapped onto the host's vasprintf, and its <malloc.h> is newlib's.
(out / 'shim').mkdir(exist_ok=True)
(out / 'shim' / 'malloc.h').write_text('#include <stdlib.h>\n')
(out / 'ini_route.h').write_text('#include <cstdio>\nFILE *iniFopen(const char *path, const char *mode);\n#define fopen iniFopen\n')
objs = []
for unit, extra in (('source/common/inifile.cpp', ['-include', str(out / 'ini_route.h')]),
                    ('source/common/stringtool.cpp', ['-Dvasiprintf=vasprintf'])):
    obj = out / (Path(unit).stem + '.o')
    subprocess.run(['clang++', '-std=gnu++17', '-w', *SAN, '-c', *extra, *INC, '-isystem', str(out / 'shim'),
                    str(uni / unit), '-o', str(obj)], check=True)
    objs.append(str(obj))


def build(listing_code, name):
    tu = out / (name + '.gen.cpp')
    tu.write_text(generate(listing_code))
    binary = out / name
    subprocess.run(['clang++', '-std=gnu++17', '-Wall', '-Wextra', '-Werror', *SAN, *INC, str(tu),
                    str(src / 'navListingCache.cpp'), *objs, '-o', str(binary)], check=True)
    return binary


def run(binary, *args, check=True):
    # A fresh scratch card for each run: ./sd: holds the INI files, the marker says
    # the harness may empty it.
    card = Path(tempfile.mkdtemp(prefix='inicard-', dir=str(out)))
    (card / 'nav-listing-cache-inicard').write_text('')
    (card / 'sd:' / '_nds' / 'TWiLightMenu' / 'extras').mkdir(parents=True)
    return subprocess.run([str(binary), *args], cwd=str(card), check=check, capture_output=not check, text=True)


binary = build(listing, 'nav-listing-cache-test')
run(binary)

# --- Part G's negative controls: each input taken out of navListingSignature() ------
# The listing code is pasted again with one line of the signature gone; Part G must
# then fail, and on the case that names that input. A proof that cannot fail is not
# a proof.
sig_fn = function(browse, 'static u32 navListingSignature')
MUTANTS = [
    ("the working directory's exact spelling", 'for (const char *c = cwd; *c; ++c) sig = NavListingCache::mix(sig, (u8)*c);',
     '(void)cwd;', 'two spellings: sd:/ROMS/NDS/party lists its own order'),
    ("the order store's revision", 'sig = NavListingCache::mix(sig, navOrderStore.revision());',
     '(void)0;', 'unheard order change: the new hand-made order is listed'),
    ('navLibraryEnabled()', 'sig = NavListingCache::mix(sig, navLibraryEnabled() ? 1 : 0);',
     '(void)0;', 'library view off: the Recent order again'),
]
AHEAD = ('void navPlayedForget() { navPlayed.hasRecent = navPlayed.hasTimes = navPlayed.noRoom = false; }', 'void navPlayedForget() {}', 'played files ahead: a write to them is not missed')
for n, (what, line, stub, expect) in enumerate(MUTANTS):
    assert sig_fn.count(line) == 1, ('the signature no longer has', what)
    mutant = build(listing.replace(sig_fn, sig_fn.replace(line, stub)), 'mutant-%d' % n)
    r = run(mutant, 'G', check=False)
    caught = r.returncode != 0 and any(l.startswith('FAIL') and expect in l for l in r.stdout.splitlines())
    assert caught, ('negative control not caught: signature without ' + what, r.stdout[-2000:])
    print('PASS: caught - the signature without ' + what + ' serves a stale listing in Part G')

assert listing.count(AHEAD[0]) == 1
r = run(build(listing.replace(AHEAD[0], AHEAD[1]), 'mutant-ahead'), 'G', check=False)
assert r.returncode != 0 and any(l.startswith('FAIL') and AHEAD[2] in l for l in r.stdout.splitlines()), r.stdout[-2000:]
print('PASS: caught - the played files read ahead outlive a write to them')

# --- Part H's negative control: the store no longer reading the stock layout ---------
# navFolderOrderStore.h, copied with its section renamed, so a stock gameorder.ini
# says nothing to it; Part H must then fail on the stock order.
store_h = (inc / 'navFolderOrderStore.h').read_text()
assert store_h.count('constexpr const char *Section = "ORDER";') == 1, 'the store no longer reads [ORDER]'
mdir = out / 'mutant-store'
mdir.mkdir(exist_ok=True)
(mdir / 'navFolderOrderStore.h').write_text(store_h.replace('constexpr const char *Section = "ORDER";',
                                                             'constexpr const char *Section = "ORDER_V2";'))
INC.insert(0, str(mdir))
INC.insert(0, '-I')
blind = build(listing, 'mutant-store-layout')
INC[:2] = []
r = run(blind, 'H', check=False)
assert r.returncode != 0 and any(l.startswith('FAIL') and 'stock order (library view' in l for l in r.stdout.splitlines()), \
    ('negative control not caught: a store that does not read the stock layout', r.stdout[-2000:])
print('PASS: caught - a store that does not read the stock [ORDER] layout loses the stock order in Part H')

# --- structural: every path-based mutator is wrapped, and the wraps are linked -----
wrapped = ['_open_r', '_unlink_r', '_rename_r', '_rmdir_r', 'rmdir', 'mkdir', 'FAT_setAttr', '_stat_r']
fswrap = re.search(r'^FSWRAP\s*:=\s*(.*)$', makefile, re.M)
assert fswrap, 'arm9/Makefile has no FSWRAP'
flags = set(re.findall(r'--wrap=([A-Za-z_]+)', fswrap.group(1)))
assert flags == set(wrapped), ('FSWRAP wraps', sorted(flags))
assert re.search(r'^LDFLAGS\s*=.*\$\(FSWRAP\)', makefile, re.M), 'LDFLAGS does not use $(FSWRAP)'
for sym in wrapped:
    assert re.search(r'^int __wrap_' + re.escape(sym) + r'\(', hooks, re.M), ('no wrapper for', sym)
    assert '__real_' + sym + '(' in hooks, ('wrapper does not call the real', sym)
# getDirectoryContents keeps and serves listings in exactly one place each.
body = function(browse, 'static void navReadFolder')
assert body.count('NavListingCache::restore(') == 1 and body.count('NavListingCache::store(') == 1
assert body.index('NavListingCache::restore(') < body.index('access("dirInfo.twlm.ini"'), 'restore after dirInfo probe'
assert body.index('if (navLibraryRecent())') < body.index('NavListingCache::restore('), 'Recent must not be cached'

# --- every setting the scan reads is in the signature ------------------------------
# The listing rules themselves (navListing.h, navListingInputs.h) read no setting:
# everything reaches them as an argument, from the scan below or from the folder
# tile. So the settings a kept listing depends on are exactly the ms()/sys()
# settings and global predicates the scan reads from where the cache is consulted
# on - getDirectoryContents() and the navApplySortInputs() it calls - and each must
# be folded into navListingSignature(), the one place the key is built. One read
# only decides WHETHER a folder may be kept, never what its listing says.
SETTING = r'\b(?:ms|sys)\(\)\.\w+(?:\(\))?|\bdsiFeatures\(\)|\bnavLibrary\w*\(\)|\bnavFoldersShown\(\)'


def code_only(text):
    """The source with its comments blanked out: what is read, not what is said."""
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


for name, text in (('navListing.h', listing_h), ('navListingInputs.h', inputs_h)):
    assert not re.findall(SETTING, code_only(text)), (name, 'reads a setting instead of taking it as an argument')
not_listing = {'sys().isRunFromSD()': 'which device the menu runs from: NavListingCache::onDevice(), cacheability'}
scan = code_only(body[body.index('const bool navCacheable'):] + function(browse, 'static void navApplySortInputs'))
signature_body = code_only(function(browse, 'static u32 navListingSignature'))
if 'navRowSort()' in signature_body: signature_body += code_only(function(browse, 'int navRowSort'))   # the sort, asked through the one function the scan asks too


def unsigned_reads(sig_text):
    return sorted(r for r in set(re.findall(SETTING, scan)) - set(not_listing) if r not in sig_text)


reads = sorted(set(re.findall(SETTING, scan)) - set(not_listing))
assert reads, 'no settings found in the scan: the pattern no longer matches the code'
assert not unsigned_reads(signature_body), ('read by the scan but not in navListingSignature():',
                                            unsigned_reads(signature_body))
# Negative control: the same check, on a signature with one input taken out, fails.
assert unsigned_reads(signature_body.replace('ms().showHidden', 'false')) == ['ms().showHidden']
# The hand-made orders: a scan that reads the order store keys its listing on the
# store's revision; and the order files are keyed by the exact working directory,
# which the cache key folds, so the signature takes the directory as spelled.
if 'navOrderStore.' in scan:
    assert 'navOrderStore.revision()' in signature_body, 'the scan reads the order store; the signature must hold its revision'
assert re.search(r'navListingSignature\(\s*const char \*cwd', signature_body) and '*c' in signature_body, \
    'the signature must take the working directory as spelled'
print('signature: every input the scan reads is folded in:', ', '.join(reads + ['navOrderStore.revision()', 'the exact cwd']))

mapfile = root / 'romsel_dsimenutheme/arm9/build/romsel_dsimenutheme.map'
if mapfile.exists():
    linked = mapfile.read_text()
    # libsysbase members that change a listing by path and that navFsHooks.cpp does
    # not wrap. None is linked today; one appearing means a new kind of write that
    # the RAM listings would not hear about.
    for member in ('chmod', 'fchmod', 'truncate', 'utime', 'utimes', 'link', 'symlink'):
        assert not re.search(r'libsysbase\.a\(libsysbase_libsysbase_a-' + member + r'\.o\)', linked), \
            ('unwrapped mutator linked:', member)
    for sym in wrapped:
        assert re.search(r'\b__wrap_' + re.escape(sym) + r'\b', linked), ('wrapper not linked:', sym)
    print('linked map: every listing-changing call is wrapped, no unwrapped mutator linked')
else:
    print('linked map: not built here, map checks skipped')
print('nav_listing_cache_test: PASS')
