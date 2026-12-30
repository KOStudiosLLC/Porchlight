#!/usr/bin/env python3
"""one_language_test.py: one line "Language" in Settings for the menu, the games and their names (TWLSettings::languageForGames).

The rule itself (cut from the header and compiled here, for every language the menu has), the places in Settings it hangs on, and the line's
sentence in every language. Planted faults have to be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]; S = ROOT / 'settings/arm9/source'
T = {k: (ROOT / f).read_text(encoding='utf-8') for k, f in dict(head='universal/include/common/twlmenusettings.h', main='universal/include/settings/settingsRows.inc',
     gui='universal/include/settings/settingsControls.inc', page='universal/include/settings/settingspage.h', words='universal/include/settings/language.inl').items()}
T['main'] = re.sub(r'\bSTR_\((\w+)\)', r'STR_\1', T['main'])      # the rows stand in the menu and in Settings: each has its own way to a word
HARNESS = r'''
#include <cstdio>
struct S { %s; %s };
int main() {
    int bad = 0;
    for (int l = -1; l <= 33; ++l) {      // six languages go along; Korean, Chinese and all others leave the games the console's own
        const int want = l >= 0 && l <= 5 ? l : -1, is = S::languageForGames(S::TLanguage(l));
        if (is != want) { ++bad; std::printf("FAIL: the menu's language %%d gives the games %%d, not %%d\n", l, is, want); }
    }
    static_assert(S::ELangGalician == 33 && S::ELangJapanese == 0 && S::ELangSpanish == 5 && S::ELangChineseS == 6 && S::ELangKorean == 7);
    return bad != 0;
}
'''
def rule(head):
    enum = re.search(r'enum TLanguage : int\s*\{[^}]*\}', head); fn = re.search(r'static constexpr TLanguage languageForGames\(.*\}', head)
    if not (enum and fn): return ['FAIL: the rule is not in the header']
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 't.cpp').write_text(HARNESS % (enum.group(0), fn.group(0)))
        c = subprocess.run([shutil.which('clang++') or 'g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', str(d / 't.cpp'), '-o', str(d / 't')], capture_output=True, text=True)
        if c.returncode: sys.exit('FAIL: does not compile\n' + c.stderr[:2000])
        return subprocess.run([str(d / 't')], capture_output=True, text=True).stdout.splitlines()

flat = lambda s: re.sub(r'\s+', ' ', re.sub(r'//[^\n]*', '', s))
def source(t):
    out = []; main, gui, page = flat(t['main']), flat(t['gui']), flat(t['page'])
    def want(ok, what): ok or out.append('FAIL: ' + what)
    a = main.find('const auto languageTaken = +[](int, int now) {'); taken = main[a:main.find('};', a)]
    want(a >= 0 and 'ms().gameLanguage = ms().titleLanguage = TWLSettings::languageForGames(TLanguage(now));' in taken, 'the games or their names do not go along')
    a = main.find('.option(STR_LANGUAGE,'); line = main[a:main.find(';', a)]
    want(0 <= a and 'porchlight ? Option::Int((int *)&ms().guiLanguage, languageTaken) : Option::Int((int *)&ms().guiLanguage)' in line, 'the line does not take the games along, or does so in the old menu too')
    want(line.endswith('.again()'), 'the language that stands there cannot be taken for the games')
    want(all(main.count('.option(%s,' % k) == 1 for k in ('STR_GAMELANGUAGE', 'STR_TITLELANGUAGE')) and 'if (!porchlight) bootstrapPage .option(STR_GAMELANGUAGE,' in main, 'a second line for the games')
    want('if (take && (_choice != before || option.again)) { option.choose(_choice);' in gui, 'taken without A, or not taken again')
    want('SettingsPage &again() { _options.back().again = true; return byList(); }' in page, 'the line changes without its list')
    want('STRING(DESCRIPTION_LANGUAGE_ONE, ' in t['words'], 'the sentence is missing')
    return out
bad = rule(T['head']) + source(T)
langs = sorted((ROOT / 'settings/nitrofiles/languages').iterdir())
for l in langs:
    m = re.findall(r'(?m)^DESCRIPTION_LANGUAGE_ONE=(.*)$', (l / 'language.ini').read_text(encoding='utf-8'))
    if len(m) != 1 or not m[0].strip(): bad.append('FAIL: %s: the sentence is there %d times, or empty' % (l.name, len(m)))
print('\n'.join(bad))
def swap(s, a, b):
    if s.count(a) != 1: sys.exit('FAIL: a planted fault finds no place any more: ' + a)
    return s.replace(a, b)
faults = {'Korean for every game': lambda: rule(swap(T['head'], 'menu <= ELangSpanish', 'menu <= ELangKorean')), 'the games stay behind': lambda: rule(swap(T['head'], '? menu : ELangDefault;', '? ELangDefault : ELangDefault;')),
          'two lines again': lambda: source(dict(T, main=swap(T['main'], 'if (!porchlight) bootstrapPage', 'bootstrapPage'))),
          'the names stay behind': lambda: source(dict(T, main=swap(T['main'], 'ms().gameLanguage = ms().titleLanguage = ', 'ms().gameLanguage = '))),
          'B takes it': lambda: source(dict(T, gui=swap(T['gui'], 'take && (_choice != before || option.again)', '_choice != before || option.again')))}
missed = [n for n, f in faults.items() if not f()]
print('negative controls: %d of %d caught%s' % (len(faults) - len(missed), len(faults), ''.join('\n  MISSED: ' + n for n in missed)))
if bad or missed: sys.exit(1)
print('PASS one_language_test: %d languages' % len(langs))
