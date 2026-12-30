#!/usr/bin/env python3
"""A line that explains itself has no sentence: its words are "". The reader of the words must stand that, in every program:
a language of its own may have an empty line, and tomorrow's English too.
getString() of each program is built from its source and run under the address checker: empty stays empty, "\\n" at the very end
becomes a new line, a blank line is the English one where the program says so, and the old loop (length() - 1) is caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
STUB = r'''
#include <cstdio>
#include <string>
typedef unsigned int uint;
struct CIniFile { std::string v; bool has; std::string GetString(const std::string &, const std::string &, const std::string &d) { return has ? v : d; } };
%s
int main() {
    CIniFile none{"", false}, blank{"", true}, words{"One\\nTwo\\n", true}; bool ok = true;
    ok &= getString(none, "X", "") == ""; ok &= getString(blank, "X", "") == ""; const std::string b = getString(blank, "X", "D"); ok &= b == (FALLS_BACK ? "D" : "");
    ok &= getString(words, "X", "") == "One\nTwo\n"; ok &= getString(none, "X", "a") == "a";
    puts(ok ? "ok" : "wrong"); return !ok;
}
'''
def body(text):
    a = text.index('std::string getString('); b = text.index('\n}\n', a) + 3
    return text[a:b]
def run(code, tmp):
    src = tmp / 'w.cpp'; src.write_text('#define FALLS_BACK %d\n' % ('out = defaultValue' in code) + STUB % code); exe = tmp / 'w'
    subprocess.run(['c++', '-std=c++17', '-g', '-fsanitize=address', '-Wno-everything', str(src), '-o', str(exe)], check=True)
    return subprocess.run([str(exe)], capture_output=True, text=True).returncode == 0
def main():
    seen = 0
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        for cpp in sorted(ROOT.glob('*/arm9/source/language.cpp')):
            if 'std::string getString(' not in cpp.read_text(): continue      # the two old themes read their words in another way
            code = body(cpp.read_text()); seen += 1
            assert run(code, tmp), f'{cpp.parts[-4]}: an empty sentence breaks the reader of the words'
            old = re.sub(r'i \+ 1 < out\.length\(\)', 'i < out.length() - 1', code); assert old != code, 'loop moved'
            assert not run(old, tmp), 'control not caught: the old loop'
            print('PASS', cpp.parts[-4], '(control caught)')
    assert seen >= 6, 'programs missing'
    print(f'PASS empty words: {seen} program(s)')
main()
