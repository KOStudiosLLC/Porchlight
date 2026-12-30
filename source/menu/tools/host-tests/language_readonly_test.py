#!/usr/bin/env python3
"""langInit reads the language file read only (romsel_dsimenutheme/arm9/source/
language.cpp): every string comes out exactly as it did when a missing string's
default was inserted into the file's lines, for every language, on the host.

Inserting the defaults cost most of langInit's 3.6 frames in Home's start-up
(81 of the 279 strings are missing from the English file; home-stage3
STATUS). The file is never saved and no string is looked up twice, so the
inserts changed nothing a caller can see. This compiles the current inifile.cpp
into a harness that expands language.inl twice over each
nitrofiles/languages/*/language.ini: once through CIniFile as before, once
through the read-only subclass language.cpp uses, and compares every string
(before the escape processing, which is the same code either way).
Negative control: a mutant that answers a missing string differently when read
only must be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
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
MENU = ROOT / 'romsel_dsimenutheme'

HARNESS = r'''
#include <cstdio>
#include <string>
#include "common/inifile.h"

// language.cpp's subclass, as written there.
struct ReadOnlyIni : CIniFile {
	explicit ReadOnlyIni(const std::string &path) : CIniFile(path) { m_bReadOnly = true; }
};
int main(int argc, char **argv) {
	long n = 0, missing = 0, bad = 0;
	for (int i = 1; i < argc; i++) {
		CIniFile before(argv[i]);
		ReadOnlyIni now(argv[i]);
		CIniFile probe(argv[i]);
// a function of its own for every string: all in one, the compiler takes minutes over it
#define STRING(what, def) [&]() __attribute__((noinline)) { \
		if (!probe.HasItem("LANGUAGE", #what)) missing++; \
		const std::string a = before.GetString("LANGUAGE", #what, def); \
		const std::string b = now.GetString("LANGUAGE", #what, def); \
		n++; \
		if (a != b && bad++ < 10) printf("FAIL %s: %s is \"%s\", was \"%s\"\n", argv[i], #what, b.c_str(), a.c_str()); }();
#include "language.inl"
#undef STRING
	}
	printf("language read only: %d files, %ld strings, %ld missing from their file, %ld different\n", argc - 1, n, missing, bad);
	return bad ? 1 : 0;
}
'''

MUTANT = ('a missing string answered differently when read only',
          '\t\tSetString(Section, Item, DefaultValue);\n\t\ttemp = DefaultValue;',
          '\t\tSetString(Section, Item, DefaultValue);\n\t\ttemp = m_bReadOnly ? std::string() : DefaultValue;')


def fail(msg):
    print('FAIL language_readonly_test: ' + msg)
    sys.exit(1)


def run(tmp, inifile_cpp, tag, inis):
    d = tmp / tag
    d.mkdir()
    (d / 'shim').mkdir()
    (d / 'shim' / 'malloc.h').write_text('#include <stdlib.h>\n')
    (d / 't.cpp').write_text(HARNESS)
    (d / 'inifile.cpp').write_text(inifile_cpp)
    cxx = os.environ.get('CXX') or shutil.which('c++') or shutil.which('clang++')
    exe = d / 't'
    r = subprocess.run([cxx, '-std=c++17', '-O1', '-funsigned-char', '-Dvasiprintf=vasprintf', '-fsanitize=address,undefined',
                        '-I%s' % (UNI / 'include'), '-I%s' % (MENU / 'arm9' / 'source'), '-isystem', str(d / 'shim'),
                        str(d / 't.cpp'), str(d / 'inifile.cpp'), str(UNI / 'source' / 'common' / 'stringtool.cpp'),
                        '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)] + [str(p) for p in inis], capture_output=True, text=True, timeout=600)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    lang = (MENU / 'arm9' / 'source' / 'language.cpp').read_text()
    if 'm_bReadOnly = true' not in lang or 'ReadOnlyIni' not in lang:
        fail('language.cpp no longer reads the language file through its read-only subclass; update this test')
    inis = sorted((MENU / 'nitrofiles' / 'languages').glob('*/language.ini'))
    if len(inis) < 10:
        fail('only %d language files found' % len(inis))
    src = (UNI / 'source' / 'common' / 'inifile.cpp').read_text()
    with tempfile.TemporaryDirectory(prefix='langro.') as tmp:
        tmp = pathlib.Path(tmp)
        rc, out = run(tmp, src, 'real', inis)
        if rc != 0:
            fail('a string differs:\n' + out)
        print(out.strip().splitlines()[-1])
        name, old, new = MUTANT
        if src.count(old) != 1:
            fail('mutant anchor gone from inifile.cpp; update the control')
        rc, out = run(tmp, src.replace(old, new), 'm0', inis)
        if rc is None:
            fail('mutant did not compile: ' + out)
        if rc == 0:
            fail('negative control not caught: ' + name)
        print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:120]))
    print('PASS language_readonly_test: every string of every language comes out as before; 1 of 1 negative control caught')


if __name__ == '__main__':
    main()
