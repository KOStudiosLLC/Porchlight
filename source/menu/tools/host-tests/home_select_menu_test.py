#!/usr/bin/env python3
"""Home SELECT capability list and real arbiter rows, plus integration tripwires.
No ROM/emulator claim: compile real headers, then reject source mutations.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
FILES = ['navSelectMenuItems.h', 'fileBrowse.cpp', 'navLibrary.cpp', 'navSelectSheetView.cpp']

def integration(files):
    fb, prefs, view = (files[k] for k in FILES[1:])
    faults = []
    checks = {
        'physical': 'if (navSelectMenuRequested) {' in fb,
        'touch': 'if (pressed == KEY_SELECT) {\n\t\t\t\t\tif (sheetMenu()) return "null";' in fb,
        # Sort may choose another game: what was found out for the start of the last one goes, whichever way the sheet was opened.
        'one way in': fb.count('selectMenu(scrn, dirContents)') == 1 and 'const bool leaves = selectMenu(scrn, dirContents);\n\t\t\tif (row != navPageGeneration) {\n\t\t\t\tdsiBinariesChecked = apChecked = ' in fb,
        # While a game waits Home has the short list; once it is closed, and Home may write, the whole one.
        'guest identity': 'console.homeGuest = HG_WRITE_VALUE(false, true);' in fb and '\tif (!console.homeStayed) console.homeGuest = true;' in fb,
        'loader gate': '#ifdef HOME_GUEST   // nothing can be started beside a paused game; what is offered here asks above, and an exit that was refused stays in the list\n            snd().playWrong(); continue;\n#else\n' in fb,
        'write gate': '(pressed == NavArb::ActNewFolder) && (!console.homeGuest || console.homeWrites) &&' in fb,
        # While a game is held the row that would change that game itself is read only; a Home that may not write changes nothing until the game is closed (home_then.h).
        'readonly rows': 'uint32_t cond = homeMenuStayed() || HG_WRITE_VALUE(!homeMenuPausedSelection(), false) ? 0 : NavArb::FReadOnly;' in fb,
        'stayed asks': all('homeThenAsk(HOME_THEN_%s' % w in fb for w in ('X)', 'ROW + assignedOp', 'PREFERENCES)', 'NEW_FOLDER)', 'DEFAULT)', 'START)')),
        'asks only when closed': '\nbool homeThenAsk(unsigned what) {\n    if (!homeMenuStayed()) return false;' in fb,
        # the owner, 26 Dec: nothing in the menu forgets a hand-made order any more. Sort leaves it and finds it again.
        'a hand-made order stays': 'navOrderStore.reset(' not in fb + prefs and 'eset folder order' not in fb + prefs,
        'save gate': 'HG_IF_WRITES(navDeferPreferencesSave());' in prefs,
        'fallback save gate': 'HG_IF_WRITES(navLibrarySave(); ms().saveSettings());' in prefs,
        'cue follows admission': 'navSelectViewEnabled()' in view and 'it.action==NavArb::ActSelectMenu' in view,
    }
    return [k for k, ok in checks.items() if not ok]

CPP = r"""
#include <cassert>
#include <cstdio>
#include "navSelectMenuItems.h"
#include "navArbiterWiring.h"
int main() {
    using namespace NavSelectMenu;
    unsigned cases=0;
    for (unsigned bits=0; bits<128; ++bits) {
        Console c;
        c.kiosk=bits&1; c.dsiFeatures=bits&2; c.bothSdAndFlashcard=bits&4;
        c.flashcardFound=bits&8; c.regularDs=bits&16; c.slotGbaFlashcard=bits&32;
        c.gbar2=bits&64;
        for (bool one : {false,true}) for (bool sort : {false,true}) {
            c.oneScreen=one; c.sorts=sort; c.homeGuest=false; c.homeStayed=false;
            const auto normal=items(c);
            assert(normal.count>=1 && normal.count<=MaxItems);
            assert((normal.valueRow()>=0)==sort);
            for(int i=0;i<normal.count;++i)
                assert((normal.op[i]>=SystemMenu && normal.op[i]<=Manual) || (sort && normal.op[i]==Sort));
            c.homeGuest=true;
            for (bool closed : {false,true}) {
                c.homeStayed=closed;
                const auto home=items(c);
                assert(home.count==normal.count && home.iconY==normal.iconY);
                for(int i=0;i<MaxItems;++i) assert(home.op[i]==normal.op[i]);
                ++cases;
            }
        }
        for(bool sorts:{false,true}){   // Theme over Sort, every other line where it was; Home never has it
            c.homeGuest=c.homeStayed=c.oneScreen=false; c.sorts=false; const auto normal=items(c); const int n=normal.count;
            c.sorts=sorts; auto was=items(c); c.themes=true; auto with=items(c);
            assert(with.count==was.count+1 && with.count<=MaxItems && with.op[n]==Theme && with.themeRow()==n && was.themeRow()==-1);
            for(int i=0;i<n;++i) assert(with.op[i]==was.op[i]);
            assert(sorts ? with.op[n+1]==Sort && with.valueRow()==n+1 : with.valueRow()==-1);
            c.themes=c.sorts=false;
        }
    }
    // Check live registry rows, then exercise real arbiter delivery for X/Y.
    for (bool readonly : {false,true}) for(bool kiosk : {false,true}) {
        bool folder=false,prefs=false;
        for(const auto &r:NavArb::kShortcuts) {
            const auto cond=NavArb::FLibrary|NavArb::FPromptShown|
                (readonly?NavArb::FReadOnly:0)|(kiosk?NavArb::FKiosk:0);
            if(!(r.contexts&NavArb::ctxBit(NavArb::CtxSelectMenu)) ||
               (cond&r.needs)!=r.needs || (cond&r.unless)) continue;
            folder |= r.action==NavArb::ActNewFolder;
            prefs |= r.action==NavArb::ActPreferences;
        }
        assert(folder==(!readonly&&!kiosk)); assert(prefs==!kiosk);
        for (unsigned key : {NavArb::KX,NavArb::KY}) {
            NavArbiterWiring w; w.init(0,0);w.own(NavArb::CtxSelectMenu,0,1);
            w.conditions(NavArb::FLibrary|NavArb::FPromptShown|
                (readonly?NavArb::FReadOnly:0)|(kiosk?NavArb::FKiosk:0),1);
            w.step(key,0,2,[](unsigned){return false;});
            NavArb::Intent it; bool acted=false;
            while(w.arb.take(it)) acted|=it.action==(key==NavArb::KX?NavArb::ActNewFolder:NavArb::ActPreferences);
            assert(acted==(key==NavArb::KX?folder:prefs));
        }
        ++cases;
    }
    printf("PASS %u real Home/normal item and registry cases\n",cases);
}
"""

def main():
    assert 'NAV_SELECT_SHEET ?= 1' in (SRC.parent/'Makefile').read_text(), 'Glide must remain the selected default'
    files={k:(SRC/k).read_text() for k in FILES}
    assert not integration(files), integration(files)
    mutants=[('physical','fileBrowse.cpp','if (navSelectMenuRequested) {','if (false) {'),
      ('touch','fileBrowse.cpp','if (pressed == KEY_SELECT) {','if (false) {'),
      ('one way in','fileBrowse.cpp','if (sheetMenu()) return "null";','if (selectMenu(scrn, dirContents)) return "null";'),
      ('one way in','fileBrowse.cpp','if (row != navPageGeneration) {','if (false) {'),
      ('guest identity','fileBrowse.cpp','console.homeGuest = HG_WRITE_VALUE(false, true);','console.homeGuest = false;'),
      ('guest identity','fileBrowse.cpp','\tif (!console.homeStayed) console.homeGuest = true;',''),
      ('loader gate','fileBrowse.cpp','stays in the list\n            snd().playWrong(); continue;\n','stays in the list\n'),
      ('write gate','fileBrowse.cpp','(pressed == NavArb::ActNewFolder) && (!console.homeGuest || console.homeWrites) &&','(pressed == NavArb::ActNewFolder) &&'),
      ('readonly rows','fileBrowse.cpp','homeMenuStayed() || HG_WRITE_VALUE(!homeMenuPausedSelection(), false) ? 0 : NavArb::FReadOnly','0'),
      ('asks only when closed','fileBrowse.cpp','    if (!homeMenuStayed()) return false;\n    const int at','    const int at'),
      ('a hand-made order stays','fileBrowse.cpp','\t\t\tnavLibraryPreferences();\n','\t\t\tnavLibraryPreferences(); navOrderStore.reset(path);\n'),
      ('save gate','navLibrary.cpp','HG_IF_WRITES(navDeferPreferencesSave());','navDeferPreferencesSave();')]
    for tag, name, old, new in mutants:
        assert old in files[name], (tag,'target missing')
        bad=dict(files);bad[name]=bad[name].replace(old,new)
        assert tag in integration(bad), ('negative accepted',tag)
        print('REJECTED',tag,flush=True)
    with tempfile.TemporaryDirectory(prefix='home-select-') as td:
        t=Path(td); (t/'test.cpp').write_text(CPP)
        cmd=[os.environ.get('CXX','clang++'),'-std=c++17','-O1','-fsanitize=address,undefined',
             '-fno-sanitize-recover=all','-I'+str(SRC),'-I'+str(ROOT/'universal/include'),'-I'+str(SRC.parent/'include'),str(t/'test.cpp'),'-o',str(t/'test')]
        subprocess.run(cmd,check=True);subprocess.run([str(t/'test')],check=True)
        # Compiled negatives must fail assertions, not merely fail to build.
        for tag, name, needle, replacement in [
            ('paused list missing rows', 'navSelectMenuItems.h', '    Items it;', '    Items it; if (c.homeGuest && !c.homeStayed) return it;'),
            ('readonly exposes New Folder', 'common/navShortcutTable.h', 'NAVARB_CITE("fileBrowse.cpp selectMenu: New folder"), FLibrary | FPromptShown, FKiosk | FReadOnly)', 'NAVARB_CITE("fileBrowse.cpp selectMenu: New folder"), FLibrary | FPromptShown, FKiosk)')]:
            original=(SRC/name if name=='navSelectMenuItems.h' else ROOT/'universal/include'/name).read_text()
            assert original.count(needle)==1,tag
            target=t/name;target.parent.mkdir(exist_ok=True);target.write_text(original.replace(needle,replacement))
            # Header uses a relative include; provide the real arbiter beside it.
            if name.startswith('common/'):
                (t/'common/navInputArbiter.h').write_text((ROOT/'universal/include/common/navInputArbiter.h').read_text())
                # Wiring searches its own directory for common; compile a local
                # copy so quoted include resolution chooses the mutant table.
                (t/'navArbiterWiring.h').write_text((SRC/'navArbiterWiring.h').read_text())
            subprocess.run([*cmd[:1],'-I'+str(t),*cmd[1:]],check=True)
            result=subprocess.run([str(t/'test')],capture_output=True,text=True)
            assert result.returncode!=0 and 'Assertion failed' in result.stderr,(tag,result)
            print('REJECTED compiled',tag,flush=True)
            target.unlink()

    with tempfile.TemporaryDirectory(prefix='home-select-flow-') as td:
        t=Path(td)
        def function(text, start, stop):
            a=text.index(start);return text[a:text.index(stop,a)]
        functions=function(files['fileBrowse.cpp'],'static NavSelectMenu::Console selectMenuConsole() {','// The tile\'s title at once, after a sheet')
        functions=function(files['fileBrowse.cpp'],'static bool navOrderIsAside(const char *folder)','// SELECT, as the input arbiter decided it')+functions
        functions+=function(files['fileBrowse.cpp'],'// "Sort" (navOrder.h): the next order, kept at once.','static bool navFolderTiles')
        functions+="#if HOME_GUEST == 2\n"+function(files['fileBrowse.cpp'],'static void homePageLeave(unsigned what, bool redesigned) {','\n}\n#' )+"\n}\n#endif\n"
        functions+="#if HOME_GUEST == 2\n"+function(files['fileBrowse.cpp'],'static bool homePageOpens(int op, bool redesigned) {','\n}\n#')+"\n}\n#endif\n"
        functions+=function(files['navLibrary.cpp'],'void navLibraryPreferences() {','\n}',)+"\n}\n"
        functions=re.sub(r'^#ifdef HOME_GUEST\b', '#if HOME_GUEST', functions, flags=re.M)
        functions=re.sub(r'^#ifndef HOME_GUEST\b', '#if !HOME_GUEST', functions, flags=re.M)   # 0 is the menu here
        strings=''.join('const std::string '+name+'="'+name+'";\n' for name in sorted(set(re.findall(r'STR_[A-Z0-9_]+',functions))))
        strings+='static constexpr bool ClipsHere = HOME_GUEST != 1;\n'   # 0: the menu, 1: the painted Home, 2: Home on a console
        assert re.search(r'#if defined\(HOME_GUEST\) && !defined\(HOME_GUEST_HW\)\nstatic constexpr bool ClipsHere = false;\n#else\nstatic constexpr bool ClipsHere = true;',files['navLibrary.cpp'])
        strings='#define LIST_COLD\n#define LIST_GATE\n'+strings   # coldPages.h: a loaded piece in Home alone
        (t/'menu_functions.inc').write_text(strings+functions)
        for home in (0,1,2):
            for style in (0,1,2):
                cmd=[os.environ.get('CXX','clang++'),'-std=c++17','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all',
                    '-DHOME_GUEST='+str(home),'-DNAV_SELECT_SHEET='+str(style),'-I'+str(t),'-I'+str(SRC),'-I'+str(ROOT/'universal/include'),'-I'+str(SRC.parent/'include'),
                    str(ROOT/'tools/host-tests/select_sheet/menu_integration.cpp'),'-o',str(t/'flow')]
                subprocess.run(cmd,check=True);subprocess.run([str(t/'flow')],check=True)
        for tag,old,new in [
          ('guest gameplay setter', 'ClipsHere && preview == 0', 'true'),
          ('guest gameplay admission', '(preview == 0 && !ClipsHere) || ', ''),
          ('console Home says Cover while clips run', 'ClipsHere && ms().gamePreview ? 0', 'false ? 0'),
          ('console Home cannot choose Gameplay again', '(preview == 0 && !ClipsHere)', '(preview == 0 && HOME_GUEST)'),
          ('English transient hint', 'kept ? "" : STR_HOME_PREFERENCES_TRANSIENT', 'kept ? "" : "Until Home closes"'),
          ('missing legacy transient hint', 'if (!hint.empty()) printSmall(false, 0, 42, hint, Alignment::center, FontPalette::dialog);', ''),
          ('noted without a change', 'if (!notes || !kept || !memcmp(&now, &onCard, sizeof(now)) || ', 'if (!notes || !kept || '),
          ('a note that failed is asked for again', '        onCard = now;\n', '')]:
            assert functions.count(old)==1,tag
            (t/'menu_functions.inc').write_text(strings+functions.replace(old,new))
            style=0 if tag=='missing legacy transient hint' else 1
            cmd=[os.environ.get('CXX','clang++'),'-std=c++17','-O1','-DHOME_GUEST='+('2' if tag.startswith('console') else '1'),'-DNAV_SELECT_SHEET='+str(style),
                 '-I'+str(t),'-I'+str(SRC),'-I'+str(ROOT/'universal/include'),'-I'+str(SRC.parent/'include'),str(ROOT/'tools/host-tests/select_sheet/menu_integration.cpp'),'-o',str(t/'negative')]
            subprocess.run(cmd,check=True)
            bad=subprocess.run([str(t/'negative')],capture_output=True,text=True)
            assert bad.returncode!=0 and 'assert' in bad.stderr.lower() and 'fail' in bad.stderr.lower(),(tag,bad.returncode,bad.stderr)
            print('REJECTED production flow',tag,flush=True)
    print('PASS Home SELECT source/capability guard; emulator acceptance pending',flush=True)
if __name__=='__main__':main()
