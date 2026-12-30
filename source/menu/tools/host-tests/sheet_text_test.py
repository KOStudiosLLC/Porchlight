#!/usr/bin/env python3
"""All shipped sheet words through real FontGraphic/NFTR/layout, ASan + UBSan.
Source snippets define prompt/preference/error geometry. Locale data stays data,
so compiling the guard does not optimize thousands of string constructors.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import system_text_layout_test as support
ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
INC = SRC.parent / 'include'
GFX = SRC / 'graphics'
LANGUAGES = ROOT / 'romsel_dsimenutheme/nitrofiles/languages'
DEFAULT = ROOT / '7zfile/_nds/TWiLightMenu/extras/fonts/Default'
FONTS = [DEFAULT / 'small.nftr', DEFAULT / 'large.nftr',
         ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr']
LITERAL = r'"(?:[^"\\]|\\.)*"'

def field(value):
    return str(value).replace('\\', '\\\\').replace('\t', '\\t').replace('\r', '\\r').replace('\n', '\\n')

def tsv(rows):
    return ''.join('\t'.join(map(field, row)) + '\n' for row in rows)

def catalogs():
    defaults = {k: json.loads(s) for k, s in re.findall(r'STRING\((\w+),\s*(' + LITERAL + r')\)', (SRC / 'language.inl').read_text())}
    result = {}
    for ini in sorted(LANGUAGES.glob('*/language.ini')):
        values = dict(defaults)
        lines=ini.read_text().splitlines()
        hint=[line.partition('=')[2].strip() for line in lines if line.partition('=')[0].strip()=='HOME_PREFERENCES_TRANSIENT']
        assert len(hint)==1 and hint[0], 'missing explicit Home lifetime translation: '+ini.parent.name
        assert ini.parent.name=='en' or hint[0]!=defaults['HOME_PREFERENCES_TRANSIENT'], 'English Home hint fallback: '+ini.parent.name
        for line in lines:
            key, sep, value = line.partition('=')
            if sep and key.strip() in defaults and value.strip():
                values[key.strip()] = value.strip()
        result[ini.parent.name] = values
    assert len(result) == 34, 'expected exactly 34 shipped catalogs'
    return defaults, result

def references(defaults):
    refs = {k: [] for k in defaults}
    for folder in (SRC, INC):
        for path in sorted(folder.rglob('*')):
            if path.suffix not in {'.cpp', '.h', '.inl'} or path.name == 'language.inl':
                continue
            for n, line in enumerate(path.read_text(errors='replace').splitlines(), 1):
                keys = re.findall(r'\bSTR_([A-Z0-9_]+)\b|NAV_FILE_WORD\((\w+),', line)
                for a, b in keys:
                    if (a or b) in refs:
                        refs[a or b].append(f'{path.relative_to(SRC.parent)}:{n}')
    return refs

def args(line):
    """Split one print call's top-level arguments, preserving C++ expressions."""
    begin = line.index('(', line.index('print')) + 1
    result, start, depth, quote, escaped = [], begin, 0, False, False
    for i in range(begin, len(line)):
        c = line[i]
        if quote:
            if escaped: escaped = False
            elif c == '\\': escaped = True
            elif c == '"': quote = False
        elif c == '"': quote = True
        elif c == '(': depth += 1
        elif c == ')':
            if depth == 0:
                result.append(line[start:i].strip()); return result
            depth -= 1
        elif c == ',' and depth == 0:
            result.append(line[start:i].strip()); start = i + 1
    raise AssertionError('incomplete print call: ' + line)

def per_game_rows(code):
    # Pair each production label with every value in that switch case. A branch
    # overapproximation is deliberate (e.g. NONE with either save/RAM label).
    block = support.between(code, 'switch (perGameOp[i]) {', 'perGameOpYpos += perGameRowPitch;', 'per-game rows')
    rows = []
    for case in re.split(r'\bcase \d+:', block)[1:]:
        labels, values = [], []
        for line in case.splitlines():
            if 'printCompact(' not in line: continue
            a = args(line)
            keys = re.findall(r'STR_(\w+)', a[3])
            literals = re.findall(LITERAL, a[3])
            items = [(k, ':' if re.search(r'\+\s*":"', a[3]) else '') for k in keys]
            items += [('@' + json.loads(s), '') for s in literals if json.loads(s) != ':']
            if a[3] == 'saveNoDisplay': items = [('@9*', '')]
            if a[3] == 'setAsDonorRom': items = [('SET_AS_DONOR_ROM', ''), ('DONE', '')]
            if a[3] == 'setAsInternetBrowser': items = [('SET_AS_INTERNET_BROWSER', ''), ('DONE', '')]
            if a[1] == '0':
                rows.extend((k, suffix, '', '', 'center') for k, suffix in items)
            elif 'StartXpos' in a[1]: labels += items
            elif 'EndXpos' in a[1]: values += items
        rows.extend((k, suffix, v, vs, 'pair') for k, suffix in labels for v, vs in values)
    assert rows
    # Every row is in the compact font: a line left in another one would be missed above.
    assert 'printSmall(' not in block and 'printLarge(' not in block, 'a per-game row in another font'
    for token in ('perGameOpYpos = (ms().theme==5 ? 110 : 94)', 'int perGameRowPitch = 15, perGameVisibleRows = 4;', 'perGameOpYpos += perGameRowPitch', 'int botRowY = (ms().theme==5 ? 172 : 153)', 'perGameOpStartXpos = ms().rtl() ? 256 - 30 : 30', 'perGameOpEndXpos = ms().rtl() ? 20 : 256 - 20',
                  'sheetRowsNeedMoreRoom(94, 153)) {\n\t\t\tperGameRowPitch = 30;\n\t\t\tperGameVisibleRows = 2;', 'const int x = 23 - std::abs(dy);'):
        assert token in code, 'per-game geometry changed: ' + token
    return sorted(set(rows))

def fixture(defaults, baseline=None):
    browse = (SRC / 'fileBrowse.cpp').read_text()
    library = (SRC / 'navLibrary.cpp').read_text()
    handler = (GFX / 'fontHandler.cpp').read_text()
    out = ['struct CIniFile { std::string value; std::string GetString(const char *,const std::string &,const std::string &) { return value; } };']
    out += [support.function((SRC / 'language.cpp').read_text(), 'std::string getString(', 'translation escapes'),
            'static std::string languageText(const std::string &s) { if(s.empty()) return {}; CIniFile ini{s}; return getString(ini,"fixture",s); }']
    out += ['static std::list<TextEntry> &getTextQueue(bool) { return text; }',
            'void printCompact(bool,int,int,std::u16string_view,Alignment,FontPalette,bool=false);', 'void printCompact(bool,int,int,std::string_view,Alignment,FontPalette,bool=false);']
    for sig in ('void printCompact(bool top, int x, int y, std::u16string_view', 'void printCompact(bool top, int x, int y, std::string_view', 'int calcCompactSheetFontWidth(', 'int compactSheetFontHeight(', 'void printSheetBody(bool top, int x, int y, int bottom, std::u16string_view', 'void printSheetBody(bool top, int x, int y, int bottom, std::string_view'):
        out.append(support.function(handler, sig, sig))
    prompt_source = browse
    if baseline:
        prompt_source = subprocess.check_output(['git','show',baseline+':romsel_dsimenutheme/arm9/source/fileBrowse.cpp'],cwd=ROOT,text=True)
        old = subprocess.check_output(['git','show',baseline+':romsel_dsimenutheme/arm9/source/graphics/navSheetQueue.h'],cwd=ROOT,text=True)
        out += [old.replace('#pragma once','').replace('navLayoutSheetText(', 'navLayoutBefore(')]
        out += ['static constexpr bool baselineLayout=true;']
    else:
        out += ['static constexpr bool baselineLayout=false;', 'static void navLayoutBefore(std::list<TextEntry>&,FontGraphic*,FontGraphic*,FontGraphic*,bool,bool) {}']
    a = prompt_source.index('const auto text = NavSheet::wrap' if baseline else 'printSheetBody(false, 18, 32,', prompt_source.index('static int navFileOpsQuestion('))
    b = prompt_source.index('updateText(false);', a)
    # The way on of a sheet that only says something: in the strip, or at the page's foot in a look that has none.
    way = '' if baseline else re.search(r'if \(!close\) close = u"[^"]*";', prompt_source).group(0)
    out += ['static unsigned vblankCount=0; static bool footerThere=true; static bool navFooterEnabled() { return footerThere; }',
            'static void filePrompt(const std::u16string &message,const std::vector<std::string> &choices,int selected,const std::string &detail={},const char16_t *close=nullptr) { const int count=choices.size(); const unsigned detailStart=0;', way, prompt_source[a:b].replace('FontGraphic::utf8to16(message)','message'), '}']
    formatter = (re.search(r'snprintf\(question,.*;',prompt_source).group(0) if baseline else re.search(r'const std::string question = replaceAll\(.*;',prompt_source).group(0))
    out += ['static std::string deleteFolderQuestion(const std::string &title) { struct Entry {bool isDirectory;} e{true}; auto *entry=&e; (void)entry; struct Label {std::string title;} label{title};', 'char question[768];' if baseline else '', formatter, 'return question; }']
    # A game's own sheet has two screens (navHideDeletePrompt): its name with Hide and Delete..., then what a delete does over
    # the bar that A held fills. The words and their places are the source's; the DSi skin's sheet, whose hint is in the strip.
    sheet = support.function(browse, 'static int navHideDeletePrompt(', 'the hide/delete sheet')
    assert 'const int TextX = ms().theme == TWLSettings::ETheme3DS ? 28 : 18, BarX = TextX' in sheet and 'BarY = 136' in sheet
    words = support.between(sheet, 'std::u16string sure = ', '\tbool holding = false;', 'the question that names the game')
    body = support.between(sheet, 'if (holding) printSheetBody(', '\t\tif (!strip)', 'the sheet body')
    choices = support.between(sheet, 'for (int i = 0; i < count; ++i)', '\t\t\tupdateText(false);', 'the choices')
    held = support.between(sheet, 'printSmall(false, BarX, 116,', '\n', 'the words over the bar')
    out += ['static std::u16string hideDeleteSure;',
            'static void hideDeleteSheet(const std::string &title,const std::string &detail,const std::string &hideWord,bool offerDelete,int selected,bool holding) { const unsigned shownAt=0; constexpr int TextX=18, BarX=TextX;',
            'std::vector<std::string> rows{hideWord}; if (offerDelete) rows.push_back(STR_FO_DELETE_MORE); const int count=int(rows.size());',
            words, 'hideDeleteSure=sure;', body, 'if (!holding) {', choices, '} else {', held, 'printSmall(false, BarX, 136, ""); /* the bar */ } }']
    # Real full-screen error builder (it bypasses showdialogbox).
    error = (SRC / 'errorScreen.cpp').read_text()
    out += ['static void errorScreen(bool showNonExtendedImage) {', support.between(error, '\tif (showNonExtendedImage) {\n\t\tprintLarge', '\n\tfitDialogText();', 'error screen'), '}']
    assert 'fitDialogText();' in error and 'navLayoutSheetText(bottomText' in handler
    # Warning bodies, with the y expression taken from each print call. The
    # warning functions use yPos=96 (donor) or 102 (line-centred RAM notices).
    out += ['static void warningScenes(const std::string &locale) {']
    seen = set()
    for n, line in enumerate(browse.splitlines(), 1):
        if 'printSmall(false, 0,' not in line or 'STR_' not in line or 'FontPalette::dialog' not in line: continue
        a = args(line)
        if a[4] != 'Alignment::center': continue
        y = a[2]
        if y == 'arrowYpos' or y == '160' or ' ? 64 : 160)' in y: continue
        if 'yPos' in y:
            y = y.replace('yPos', '96' if 'DONOR_ROM' in a[3] and 'calcSmallFontHeight' not in y else '102')
        elif not (re.fullmatch(r'[0-9 +*-]+', y) or 'EThemeSaturn' in y):
            raise AssertionError('unclassified warning geometry: ' + line)
        for key in re.findall(r'STR_(\w+)', a[3]):
            if (key, y) in seen: continue
            seen.add((key, y))
            # Conditional text shares a call; the height must use this variant.
            y_for_key = re.sub(r'STR_\w+', 'STR_' + key, y)
            out += [f'warning(locale,"{key}",{y_for_key},"fileBrowse.cpp:{n}");']
    # Indirect warning pointer: the printed expression is *str, with the
    # candidates assigned in the same function.
    indirect = support.between(browse, 'bool cannotLaunchMsg(', '\n\tupdateText(false);\n\tint pressed', 'cannot launch warning')
    for key in sorted(set(re.findall(r'&STR_(\w+)', indirect))):
        out += [f'warning(locale,"{key}",102-((calcSmallFontHeight(STR_{key})-smallFontHeight())/2),"fileBrowse.cpp:cannotLaunchMsg");']
    out += ['}']
    # All localized footer words at the production one-row bottom position;
    # the legacy hide/delete footer is also assembled in the C++ test.
    footer_keys = set()
    for path in (SRC / 'fileBrowse.cpp', SRC / 'perGameSettings.cpp', SRC / 'cheat.cpp'):
        if not path.exists(): continue
        for line in path.read_text().splitlines():
            if 'printSmall(' in line and 'STR_' in line and any(s in line for s in (', 160,', ', botRowY,', ', footerY,', 'arrowYpos', '? 64 : 160')):
                footer_keys.update(re.findall(r'STR_(\w+)', args(line)[3]))
    # The scenes "dialog footer" and "cheat note" stand for these lines of the cheat list.
    cheat = (SRC / 'cheat.cpp').read_text()
    for token in ('256 - 15 : 15), 60+(i*12), "x"', 'else printSmall(false, (ms().rtl() ? 256 - 21 : 21)', 'printCompact(false, 0, strip ? 60 + _visibleRows * 12 : footerY, *_footNote'):
        assert token in cheat, 'cheat list wiring moved: ' + token
    out += ['static const char *footerKeys[] = {' + ','.join(json.dumps(k) for k in sorted(footer_keys)) + '};']
    # Fixed English words have the same runtime value in every locale.
    for name, start in [('recentQuestion', '    printLarge(false, 0, 26, "Remove from Recent?"'), ('recentFailure', '            printLarge(false, 0, 26, "Couldn\'t remove it"')]:
        a = library.index(start); b = library.index('updateText(false);', a)
        out += [f'static void {name}() {{', library[a:b], '}']
    arrays = support.between(library, '    const char *starts[]', '    int preview =', 'preferences words')
    # The rows of the menu and of Home alike; the count is read from the source.
    setup = re.search(r'    const int count = \d;', library).group(0)
    out += ['static int preferencesCount() {', setup, 'return count; }', 'static bool artAsMade = false; namespace NavArtwork { static bool originals() { return artAsMade; } }']
    previews = re.search(r'const char \*previews\[\].*;', library).group(0) + '\n    const bool games = row != BrowseWhat;   // both words\n' + re.search(r'const auto valueOf = .*;', library).group(0)
    a = library.index('        printLarge(false, 0, 22, "Preferences"'); b = library.index('        updateText(false);', a)
    hint = '    const bool kept = !homeGuest;   // a Home whose loader takes no notes says so\n' + re.search(r'    std::string hint = kept.*;', library).group(0)
    setup = re.search(r'    enum \{ StartOn.*;', library).group(0) + '\n' + setup
    out += ['static void preferences(int row,int start,int preview,bool homeGuest=false) {', setup, hint, arrays, previews, library[a:b], '}']
    notices = re.findall(r'navOrderNotice\(\s*(' + LITERAL + r'),\s*(' + LITERAL + r')\)', browse)
    assert len(notices) == 3   # the order could not be saved (a drop; Replace); the settings could not be saved
    assert browse.count('navOrderNotice(') == 4, 'a notice with other words than its own two is not measured'   # those and the function itself
    out += ['static const char *noticeText[][2] = {' + ','.join('{' + a + ',' + b + '}' for a, b in notices) + '};']
    per_game = (SRC / 'perGameSettings.cpp').read_text()
    out += [re.search(r'std::string keyText\[12\].*;',per_game).group(0)]
    assert 'perGameOpYpos = (ms().theme==5 ? 80 : 68)' in per_game
    # These words are English in every catalog; the separate production bar
    # harness verifies all their actual footer states, including carry.
    for key in ('NAV_OPEN','NAV_PLAY','PAGER_PREV','PAGER_NEXT'):
        assert all(values[key] == defaults[key] for values in catalogs()[1].values()), 'extend footer locale replay for '+key
    return '\n'.join(out)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline-layout', help='compare source layout from this Git ref; does not edit a checkout')
    parser.add_argument('--home-preferences-only', action='store_true', help='only the actual transient legacy Preferences pages')
    parser.add_argument('--fonts-root', type=Path, help='captured stock/Persona fonts; used with the focused Home pages')
    parser.add_argument('--capture', help='write selected real-font host rasters (PGM) here')
    options = parser.parse_args()
    defaults, locales = catalogs()
    refs = references(defaults)
    rows = per_game_rows((SRC / 'perGameSettings.cpp').read_text())
    with tempfile.TemporaryDirectory(prefix='sheet-text-') as directory:
        tmp = Path(directory); (tmp / 'shim/common').mkdir(parents=True)
        for name, data in [('nds.h', support.SHIM_NDS), ('common/logging.h', support.SHIM_LOG), ('common/tonccpy.h', support.SHIM_TONC)]:
            (tmp / 'shim' / name).write_text(data)
        (tmp / 'sheet_fixture.inc').write_text(fixture(defaults, options.baseline_layout))
        (tmp / 'localized.tsv').write_text(tsv((locale, key, '; '.join(refs[key]) or 'language.inl', value) for locale, values in locales.items() for key, value in sorted(values.items())))
        (tmp / 'per-game.tsv').write_text(tsv(rows))
        generic = sorted(set(defaults.values()).union(*(set(v.values()) for v in locales.values())))
        (tmp / 'generic.tsv').write_text(tsv((s,) for s in generic))
        binary = tmp / 'test'
        cmd = ['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-fno-omit-frame-pointer']
        cmd += ['-I' + str(p) for p in (tmp, tmp / 'shim', GFX, SRC, INC, ROOT / 'universal/include')]
        cmd += [str(Path(__file__).with_suffix('.cpp')), str(GFX / 'FontGraphic.cpp'), str(GFX / 'TextEntry.cpp'), '-o', str(binary)]
        subprocess.run(cmd, check=True)
        assert all(p.is_file() for p in FONTS), 'missing shipped runtime font'
        env = dict(os.environ)
        if options.capture:
            capture = Path(options.capture).resolve(); capture.mkdir(parents=True,exist_ok=True)
            env['SHEET_TEXT_CAPTURE'] = str(capture)
        font_sets=[FONTS]
        if options.fonts_root:
            assert options.home_preferences_only, 'extra fonts are for the focused Home matrix'
            font_sets += [[options.fonts_root/k/small,options.fonts_root/k/large,FONTS[2]] for k,small,large in [('sd-default','small.nftr','large.nftr'),('persona','small-dsi.nftr','large-dsi.nftr')]]
        if options.home_preferences_only:env['HOME_PREFERENCES_ONLY']='1'
        for fonts in font_sets:
            print('FONTS',*fonts,flush=True)
            result = subprocess.run([str(binary), *map(str, fonts), str(tmp / 'localized.tsv'), str(tmp / 'per-game.tsv'), str(tmp / 'generic.tsv')], env=env)
            if result.returncode:raise SystemExit(result.returncode)
        raise SystemExit(0)

if __name__ == '__main__': main()
