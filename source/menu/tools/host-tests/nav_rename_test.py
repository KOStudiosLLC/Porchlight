#!/usr/bin/env python3
"""Shipping suggestions-first rename: real model, planner and card adapter."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import tempfile
import re

root=Path(__file__).resolve().parents[2]
arm=root/'romsel_dsimenutheme/arm9'
with tempfile.TemporaryDirectory(prefix='nav-rename-') as scratch:
    tmp=Path(scratch)
    subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all',
        '-I'+str(tmp),'-I'+str(root/'tools/host-tests'),'-I'+str(arm/'source/graphics'),
        '-I'+str(arm/'include'),'-I'+str(arm/'source'),'-I'+str(root/'universal/include'),str(arm/'source/navFileOpsCard.cpp'),
        str(Path(__file__).with_suffix('.cpp')),'-o',str(tmp/'probe')],check=True)
    (tmp/'card').mkdir()
    subprocess.run([str(tmp/'probe'),str(tmp/'card')],check=True)
    owner=(arm/'source/navFileOpsMenu.cpp').read_text()
    start=owner.index('bool settingsFollowApplied=')
    gates=owner[start:owner.index('\n}',start)]
    follow=owner[owner.index('FILES_COLD static bool follow() {'):owner.index('// Called only after TWLSettings')]
    owner_code='#define FILES_COLD\n#define FILES_GATE\nstruct ColdFiles { explicit constexpr operator bool() const { return true; } };\n'+gates+'\n'+follow      # the doors of coldFiles.h, as the menu has them
    build_owner=['c++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all',
        '-I'+str(tmp),'-I'+str(arm/'include'),'-I'+str(arm/'source'),'-I'+str(root/'universal/include'),str(arm/'source/navFileOpsCard.cpp'),
        str(root/'tools/host-tests/nav_rename_settings_test.cpp'),'-o',str(tmp/'owner')]
    for broken in (False,True):
        assert owner_code.count('settingsRecoveryPending &&')==1
        (tmp/'rename_settings_owner.inc').write_text(owner_code.replace('settingsRecoveryPending &&','') if broken else owner_code)
        subprocess.run(build_owner,check=True)
        result=subprocess.run([str(tmp/'owner')],text=True,capture_output=True)
        if broken:
            assert result.returncode and 'recovery mapping reapplied' in result.stdout, 'repeated recovery must be detected'
            print('PASS settings owner negative control: repeated recovery mapping rejected')
        else:
            assert result.returncode==0,(result.stdout,result.stderr)
            print(result.stdout,end='')
    default='#include "common/navRenameConfig.h"\nstatic_assert(NAV_RENAME_PROTOTYPE==1);\n'
    config=['c++','-std=c++17','-x','c++','-fsyntax-only','-I'+str(root/'universal/include')]
    subprocess.run([*config,'-'],input=default,text=True,check=True)
    assert re.search(r'^NAV_RENAME_PROTOTYPE\s*\?=\s*1\s*$',(arm/'Makefile').read_text(),re.M)
    invalid=subprocess.run([*config,'-DNAV_RENAME_PROTOTYPE=2','-'],
        input='#include "common/navRenameConfig.h"\n',text=True,capture_output=True)
    assert invalid.returncode and 'must be 0 or 1' in invalid.stderr, 'removed picker mode must be rejected'
    for mode in (0,1):
        source='#include "common/navRenameConfig.h"\nstatic_assert(NAV_RENAME_PROTOTYPE=='+str(mode)+');\n'
        subprocess.run(['c++','-std=c++17','-x','c++','-fsyntax-only','-I'+str(root/'universal/include'),
            '-DNAV_RENAME_PROTOTYPE='+str(mode),'-'],input=source,text=True,check=True)
    source=(arm/'source/navRenamePrototype.cpp').read_text()
    assert '|| !info.dir' in source and 'navPresentText();' in source
    assert 'NavDialogInput input(NavArb::CtxDialog)' in source and 'input.shown()' in source
    assert 'NavFileMenu::Planner()' in source and '.rename(parent,folder,editor.field.text)' in source
    assert not any(x in source for x in ('fopen(','.queue(','.create(','.remove(', 'navModalButtons', 'navRenameTextInput'))
    disabled=subprocess.check_output(['c++','-x','c++','-E','-P','-DNAV_RENAME_PROTOTYPE=0','-I'+str(arm/'include'),
        '-I'+str(root/'universal/include'),str(arm/'source/navRenamePrototype.cpp')],text=True)
    assert not disabled.strip(), 'off switch must compile no rename UI'
    subprocess.run(['c++','-std=c++17','-O1','-Wall','-Wextra','-Werror',
        '-DNAV_RENAME_PROTOTYPE=1','-I'+str(root/'universal/include/common'),
        str(root/'tools/host-tests/input_arbitration_test.cpp'),'-o',str(tmp/'arbiter')],check=True)
    subprocess.run([str(tmp/'arbiter')],check=True)
print('PASS rename shipping editor: default ON, enabled/disabled builds, removed picker mode rejected, planner-only writes, folders-only gate, registry modal ownership, no debug mailbox, shared sheet publication')
