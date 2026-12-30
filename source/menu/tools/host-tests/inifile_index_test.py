#!/usr/bin/env python3
"""CIniFile's lookup index and bulk load (universal/source/common/inifile.cpp)
return exactly what the previous implementation returned, on the host.

The previous implementation read a file one byte per fread and answered every
lookup by copying every line of the file into a std::string until it found the
item: most of the menu's start-up (the settings, theme.ini and the language
file; measured with the guest's sampling profiler, home-stage3 STATUS). The new
one reads the file in 4 KiB reads and answers lookups from an index kept exact
through inserts and replacements.

This compiles the current inifile.cpp as CIniFile and the previous one (its
last committed version before the index, INIFILE_BASE below, renamed
CIniFileOld) into one program with -funsigned-char (char on the DS), under
ASan/UBSan, and compares every call on the same texts:
  - every *.ini file in the repository (outside archived/), each with 120 random
    calls the menu makes (gets with defaults, which insert; sets of existing and
    new items and sections; string vectors; a subclass erasing a line);
  - 1500 random texts built from the corner cases (duplicate sections and
    items, "[x]=1" lines, "[a" and "[]", keys with '=' in the value, empty keys,
    comments, blanks, \\r, \\r\\n, a BOM, a NUL byte, no final newline);
  - a fresh file taking 600 defaults (the settings pattern);
after every call the two containers must hold the same lines, every lookup of
every name (and near misses) must agree, and SaveIniFile must write the same
bytes. Negative controls: seven mutants of the new code must each be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
UNI = ROOT / 'universal'
# The last commit of inifile.cpp before the index (the implementation to match).
INIFILE_BASE = 'def78ecda'

MUTANTS = [
    ('every section block indexed, not only the first',
     'first.insert(std::make_pair(strline.substr(1, rBracketPos - 1), ii));',
     'first[strline.substr(1, rBracketPos - 1)] = ii;'),
    ("a section's block not ended at the next '[' line",
     """			} else if ('[' == strline[0]) {
				break;
			}
		}
		m_IndexEnds.insert(std::make_pair(it->first, ii));""",
     """			}
		}
		m_IndexEnds.insert(std::make_pair(it->first, ii));"""),
    ('lines after an insertion not moved down',
     """		if (it->second >= line)
			++it->second;
	m_IndexLines = m_FileContainer.size();""",
     """		(void)it;
	m_IndexLines = m_FileContainer.size();"""),
    ('a renamed line kept in the index',
     'if (had != has || before != after || \'[\' == str[0] || \'[\' == m_FileContainer[line][0])',
     "if (had != has || '[' == str[0] || '[' == m_FileContainer[line][0])"),
    ('a new item put at the section header, not its block end',
     'InsertItemLine(end->second, Item + (gbar2Fix ? "=" : " = ") + Value, Section, Item);',
     'InsertItemLine(end->second > 0 ? end->second - 1 : 0, Item + (gbar2Fix ? "=" : " = ") + Value, Section, Item);'),
    ('the BOM kept',
     'at = 3;',
     'at = 0;'),
    ("lines split at '\\n' only",
     "while (stop < end && bytes[stop] != '\\n' && bytes[stop] != '\\r')",
     "while (stop < end && bytes[stop] != '\\n')"),
]


def fail(msg):
    print('FAIL inifile_index_test: ' + msg)
    sys.exit(1)


def old_sources(tmp):
    def show(path):
        # That commit is not in every copy of the source: the two files lie beside this test.
        return (HERE / 'before' / pathlib.Path(path).name).read_text()
    h = show('universal/include/common/inifile.h')
    c = show('universal/source/common/inifile.cpp')
    h = h.replace('_INIFILE_H_', '_INIFILE_OLD_H_').replace('CIniFile', 'CIniFileOld').replace('extern bool gbar2Fix;', 'extern bool gbar2Fix;')
    c = c.replace('#include "common/inifile.h"', '#include "inifile_old.h"').replace('CIniFile', 'CIniFileOld')
    c = c.replace('bool gbar2Fix = false;', '')
    c = re.sub(r'\bfreadLine\b', 'freadLineOld', c)
    c = re.sub(r'\btrimString\b', 'trimStringOld', c)
    c = re.sub(r'\bwriteIniLines\b', 'writeIniLinesOld', c)
    c = re.sub(r'\bcloseWritten\b', 'closeWrittenOld', c)
    (tmp / 'inifile_old.h').write_text(h)
    (tmp / 'inifile_old.cpp').write_text(c)


def build_and_run(tmp, new_cpp, tag, inis, fuzz):
    cxx = os.environ.get('CXX') or shutil.which('c++') or shutil.which('clang++') or shutil.which('g++')
    exe = tmp / ('idx_' + tag)
    (tmp / 'shim').mkdir(exist_ok=True)
    (tmp / 'shim' / 'malloc.h').write_text('#include <stdlib.h>\n')   # stringtool.cpp's newlib header
    flags = ['-std=c++17', '-O1', '-g', '-funsigned-char', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
             '-Dvasiprintf=vasprintf', '-I%s' % (UNI / 'include'), '-I%s' % tmp, '-isystem', str(tmp / 'shim')]
    srcs = [str(HERE / 'inifile_index_test.cpp'), str(new_cpp), str(tmp / 'inifile_old.cpp'),
            str(UNI / 'source' / 'common' / 'stringtool.cpp')]
    r = subprocess.run([cxx] + flags + srcs + ['-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-2000:]
    here = tmp / ('run_' + tag)   # it writes files where it stands
    here.mkdir()
    r = subprocess.run([str(exe), str(fuzz)] + [str(p) for p in inis], capture_output=True, text=True, cwd=here,
                       timeout=1200)
    return r.returncode, (r.stdout + r.stderr)[-2000:]


def main():
    inis = sorted(p for p in ROOT.rglob('*.ini') if 'archived' not in p.parts and '.git' not in p.parts)
    if len(inis) < 50:
        fail('only %d ini files found' % len(inis))
    new_cpp = UNI / 'source' / 'common' / 'inifile.cpp'
    with tempfile.TemporaryDirectory(prefix='ini-idx.') as tmp:
        tmp = pathlib.Path(tmp)
        old_sources(tmp)
        src = new_cpp.read_text()
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from inifile.cpp; update the control' % name)
        (tmp / 'shim').mkdir(); jobs = concurrent.futures.ThreadPoolExecutor(3)   # the source and its mutants side by side
        real = jobs.submit(build_and_run, tmp, new_cpp, 'real', inis, 1500)
        runs = []
        for i, (name, old, new) in enumerate(MUTANTS):
            m = tmp / ('inifile_m%d.cpp' % i)
            m.write_text(src.replace(old, new))
            runs.append(jobs.submit(build_and_run, tmp, m, 'm%d' % i, inis[:40], 400))
        rc, out = real.result()
        if rc != 0:
            fail('the index differs from the previous implementation:\n' + out)
        print(out.strip().splitlines()[-1])
        caught = 0
        for name, old, new in MUTANTS:
            rc, out = runs[caught].result()
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            first = next((l for l in out.splitlines() if l.startswith('FAIL')), out.strip().splitlines()[-1])
            print('negative control caught: %s (%s)' % (name, first[:140]))
            caught += 1
    print('PASS inifile_index_test: the index and the bulk load answer exactly as the line scan did; '
          '%d of %d negative controls caught' % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
