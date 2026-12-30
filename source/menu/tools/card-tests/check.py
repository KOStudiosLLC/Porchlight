#!/usr/bin/env python3
"""Compile the production readers against small local adapters and check synthetic cards."""
import argparse
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SHIM = ROOT / 'tools/host-tests'
FAT = SHIM / 'fatfs-r0.14b'
UNIVERSAL = ROOT / 'universal'
MENU = ROOT / 'romsel_dsimenutheme/arm9'
FLAGS = ['-O1', '-gline-tables-only', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
         '-fno-omit-frame-pointer', '-funsigned-char']
CASES = {
    'saves': ['fat'],
    'cleanup': ['fat'],
    'stage': ['fat'],
    'relaunch': ['fat'],
    'ini': ['fat', 'stringtool'],
    'ini_retry': ['fat', 'stringtool'],
    'library': ['fat'],
    'folders': ['fat_utf8'],
    'directory': ['stringtool', 'listing'],
    'fonts': [],
    'cases': ['fat'],
    'pages': ['fat'],
    'ini_space': ['fat', 'stringtool'],
}


def run(step, cmd, cwd, timeout=120):
    try:
        subprocess.run(list(map(str, cmd)), check=True, cwd=cwd, timeout=timeout)
    except (subprocess.SubprocessError, OSError) as e:
        sys.exit(f'FAIL {step} — {e}')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('cases', nargs='*', help='optional names from ' + ', '.join(CASES))
    p.add_argument('--seconds', type=int, default=0, help='extra generated compatibility checks per program')
    p.add_argument('--seed', type=int, default=20261225)
    p.add_argument('--returned-row', type=pathlib.Path, action='append', default=[],
                   help='also verify a games.bin from the blank 5,000-file emulator case')
    args = p.parse_args()
    cases = args.cases or list(CASES)
    if set(cases) - CASES.keys() or args.seconds < 0 or not 0 <= args.seed < 2**32:
        p.error('choose known cases, nonnegative seconds and a 32-bit seed')
    if args.returned_row and 'folders' not in cases:
        p.error('--returned-row requires folders')
    started = time.monotonic()
    os.nice(15)
    # A new private sandbox even when the current directory already contains save files.
    with tempfile.TemporaryDirectory(prefix='card-', dir=os.environ.get('TMPDIR', HERE)) as scratch:
        base = pathlib.Path(scratch).resolve()
        os.environ['TMPDIR'] = str(base)
        os.environ['ASAN_OPTIONS'] = 'quarantine_size_mb=16:detect_leaks=0:abort_on_error=1'
        os.environ['UBSAN_OPTIONS'] = 'halt_on_error=1:print_stacktrace=1'
        inc = ['-I', UNIVERSAL / 'include', '-I', SHIM, '-I', FAT, '-I', HERE, '-I', base, '-I', UNIVERSAL / 'source',
               '-I', MENU / 'include', '-I', MENU / 'source', '-I', SHIM / 'shim']
        common = ['clang++', '-std=c++17', *FLAGS, *inc, '-Dvasiprintf=vasprintf']
        needed = {part for name in cases for part in CASES[name]}
        if {'library', 'folders'}.intersection(cases):
            source = (MENU / 'source/navGames.cpp').read_text()
            (base / 'navGames.inc').write_text(source[source.index('namespace NavGames {'):])
        if 'pages' in cases:
            cover = (MENU / 'source/gameCover.cpp').read_text()
            try:
                pieces = []
                for first, after in [('constexpr size_t MaxPixels', ';'), ('constexpr u32 PictureBytes', ';'),
                                     ('void coverPath(', 'CoverPaint::Place laid')]:
                    start = cover.index(first)
                    stop = cover.index(after, start)
                    pieces.append(cover[start:stop + int(after == ';')])
                (base / 'detailsScan.inc').write_text('\n'.join(pieces))
            except ValueError:
                sys.exit('FAIL locate the full cover and manual reader')
        if 'cases' in cases:
            menu = (MENU / 'source/gameCase.cpp').read_text()
            ending = (MENU / 'source/homeEnding.cpp').read_text()
            try:
                def cut(src, first, after):
                    i = src.index(first)
                    return src[i:src.index(after, i)]
                front = cut(menu, 'bool artHeader(', '// No memory for the staging buffer:')
                inside = cut(menu, 'void closeContents()', '// The case on show')
                steps = cut(menu, 'void contentsStep()', "// The case's ground shadow")
                (base / 'caseMenu.inc').write_text(front + inside + steps)
                (base / 'caseEnding.inc').write_text(cut(ending, 'const char *root()', 'void identity(Game &'))
            except ValueError:
                sys.exit('FAIL locate the case, booklet and closing readers')
        if 'relaunch' in cases:
            source = (ROOT / 'title/arm9/source/main.cpp').read_text()
            try:
                pos = source.index('char sfnBnr[62];')
                block = source.index('if (ms().previousUsedDevice && !bs().b4dsMode && ms().dsiWareToSD && sdFound()) {', pos)
                start = source.index('{', block) + 1
                end = source.index('fatGetAliasPath("sd:/_nds/TWiLightMenu/tempDSiWare.dsi"', start)
            except ValueError:
                sys.exit('FAIL locate the start program’s three save restores')
            (base / 'relaunch.inc').write_text(source[start:end])
        if 'stage' in cases:
            source = (MENU / 'source/main.cpp').read_text()
            copy = (MENU / 'source/fileCopy.cpp').read_text()
            try:
                end = source.index('if (lent != SaveFile::Made::Whole) {')
                start = source.rindex('showProgressIcon = true;', 0, end)
                (base / 'copyProgram.inc').write_text(copy[copy.index('constexpr size_t kCopyBufBytes'):])
            except ValueError:
                sys.exit('FAIL locate DSiWare copy and loan')
            (base / 'stage.inc').write_text(source[start:end])
        if 'cleanup' in cases:
            source = (MENU / 'source/main.cpp').read_text()
            try:
                start = source.index('// Delete previously launched DSiWare')
                end = source.index('// Construct a command line', start)
            except ValueError:
                sys.exit('FAIL locate the menu launch cleanup')
            (base / 'launchCleanup.inc').write_text(source[start:end])
        if 'directory' in cases:
            source = (MENU / 'source/fileBrowse.cpp').read_text()
            start = source.index('static void navReadFolder(')
            stop = source.index('\nvoid getDirectoryContents(', start)
            page = source.index('void updateDirectoryContents(')
            page_end = source.index('\nstatic void navRecentListing(', page)
            (base / 'folderReader.inc').write_text(source[page:page_end] + source[start:stop])
            run('build listing cache', [*common, '-c', MENU / 'source/navListingCache.cpp',
                                        '-o', 'listing.o'], base)
        if 'fat' in needed:
            run('build FatFs', ['clang', '-std=c99', *FLAGS, '-I', FAT, '-c', FAT / 'ff.c',
                                '-o', 'fat.o'], base)
        if 'fat_utf8' in needed:
            # FatFs's UTF-8 API. Only the path encoding changes in this scratch
            # copy. The original FatFs fixture stays as the save checks expect.
            utf = base / 'utf8'
            utf.mkdir()
            for leaf in ('ff.c', 'ff.h', 'diskio.h'):
                shutil.copyfile(FAT / leaf, utf / leaf)
            config = (FAT / 'ffconf.h').read_text()
            key = '#define FF_LFN_UNICODE\t0'
            if config.count(key) != 1:
                sys.exit('FAIL find FatFs filename encoding')
            (utf / 'ffconf.h').write_text(config.replace(key, '#define FF_LFN_UNICODE\t2'))
            run('build UTF-8 FatFs', ['clang', '-std=c99', *FLAGS, '-I', utf, '-c', utf / 'ff.c',
                                       '-o', 'fat_utf8.o'], base)
        if 'stringtool' in needed:
            (base / 'malloc.h').write_text('#include <stdlib.h>\n')
            run('build stringtool', [*common, '-c', UNIVERSAL / 'source/common/stringtool.cpp',
                                     '-o', 'stringtool.o'], base)
        for name in cases:
            dst = base / name
            dst.mkdir()
            objs = [base / (part + '.o') for part in CASES[name]]
            flags = ['-I', base / 'utf8'] if 'fat_utf8' in CASES[name] else []
            for program in (['menu', 'home'] if name in ('folders', 'directory', 'cases', 'pages') else ['check']):
                guest = ['-DHOME_GUEST', '-I', UNIVERSAL / 'home_guest/include'] if program == 'home' else []
                step = name + ' ' + program
                run('build ' + step, [common[0], *flags, *common[1:], *guest, HERE / (name + '.cpp'),
                                      *objs, '-o', program], dst)
                extra = []
                if name == 'folders':
                    extra = [p.resolve() for p in args.returned_row]
                elif name == 'fonts':
                    extra = [ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/font',
                             ROOT / '7zfile/_nds/TWiLightMenu/extras/fonts/Default']
                run('run ' + step, ['./' + program, args.seconds, args.seed, *extra], dst, args.seconds + 120)
    print(f'PASS {len(cases)} card programs in {time.monotonic() - started:.1f}s', flush=True)


if __name__ == '__main__':
    main()
