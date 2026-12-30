#!/usr/bin/env python3
"""Named menu beats: real-glue coverage plus deliberately broken controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os, subprocess, tempfile, shutil
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'romsel_dsimenutheme/arm9/source'

def wiring(root):
    s=(root/'romsel_dsimenutheme/arm9/source/navTransition.cpp').read_text()
    play=s.split('bool navTransitionPlay(unsigned arrows, unsigned ends, int slot) {',1)[1].split('void navTransitionFinish()',1)[0]
    assert play.index('if (phase != Holding) return true;') < play.index('phase = Playing') < play.index('navFxRowTurn(vertical, direction)') < play.index('navFxLiftReady()'), 'row beat must follow admission and precede playback'
    assert s.count('navFxRowTurn(')==1, 'one visible row-play edge'
    launch=(root/'romsel_dsimenutheme/arm9/source/gameLaunch.cpp').read_text()
    assert launch.index('navFxLaunchBegin();') < launch.index('navCancelInputBegin();')
    assert launch.index('navFxLaunchEnd(!play);') < launch.index('return play;')
    browser=(root/'romsel_dsimenutheme/arm9/source/fileBrowse.cpp').read_text()
    publish=browser.index('navFileOpsDidFinish(p.op, p.to.c_str());')
    assert browser.rfind('bgOperations(true); // the final 3D row reaches scanout one frame later',0,publish)>browser.rfind('while (NavFileOpsRowMotion::state.busy())',0,publish)>0
    assert 'if (!whiteScreen && screenFadedIn() && !navTransitionActive()) navFxListingReady();' in browser
    sound=(root/'romsel_dsimenutheme/arm9/source/sound.cpp').read_text()
    assert 'SoundControl::playWrong(u8 panning)   { HOME_CUE(1); navFxNo();' in sound, 'all theme wrong replies share no'
    fx=(root/'romsel_dsimenutheme/arm9/source/navFx.cpp').read_text()
    assert 'updateFrame' not in fx and 'glSprite' not in fx, 'FX cannot request GL'

wiring(ROOT)
with tempfile.TemporaryDirectory(prefix='fx-beats-') as td:
    root=Path(td)
    shutil.copytree(SRC,root/'romsel_dsimenutheme/arm9/source')
    shutil.copytree(SRC.parent/'include',root/'romsel_dsimenutheme/arm9/include')
    shutil.copytree(ROOT/'universal/include',root/'universal/include')
    test=root/'tools/host-tests';test.mkdir(parents=True)
    for name in ('nav_fx_platform_test.py','desk_gate.py'):shutil.copy(ROOT/'tools/host-tests'/name,test)
    mutations=[
        ('fresh-result-killed-by-close-edge','navFx.cpp','if (dialogOwner) { scene.cancel(); returnPending = false; dialogOwner = false; }','/* old owner survives into next VBlank */'),
        ('stuck-launch-on-resume','navFx.cpp','suspended = launchOwned = false;','suspended = false;'),
        ('silent-refusal','navFx.h','add(DialogCross,x,y,delay); add(DialogArcs,x,y,delay+1); sound(No,delay);','add(DialogCross,x,y,delay); add(DialogArcs,x,y,delay+1);'),
        ('no-refusal-throttle','navFx.h','now - lastAnswer >= 18','now - lastAnswer >= 0'),
        ('wrong-answer-ignores-lid','navFx.cpp','if (unavailable || !showdialogbox) answerRequested = false;','/* retain stale answer */'),
        ('celebrate-delete-folder','navFxFileOps.cpp',' || op == NavFileOps::Op::DeleteFolder',''),
        ('noise-for-what-goes-by-itself','navFxFileOps.cpp','    if (NavUndo::quietly() || navBurstSaid()) return;\n',''),
        ('celebrate-deletion','navFx.cpp','removed ? NavFx::Beat::Depart : NavFx::Beat::Saved','removed ? NavFx::Beat::Saved : NavFx::Beat::Saved'),
        ('publish-before-row','navFx.cpp','listingOutcome = removed ? 2 : 1;','listingOutcome = removed ? 2 : 1; scene.fire(NavFx::Beat::Saved);'),
        ('stale-outcome-after-lid','navFx.cpp','if (unavailable || showdialogbox) listingOutcome = 0;','if (showdialogbox) listingOutcome = 0;'),
        ('outcome-dropped-by-closing-sheet','navFx.cpp','if (unavailable || showdialogbox) listingOutcome = 0;','listingOutcome = 0;'),
        ('lost-unhide-outcome','navFx.cpp','if (!showdialogbox && dboxInFrame) { navFxQueuePublished(removed); return; }','/* drop a result before its outgoing sheet clears */'),
        ('panel-return-too-soon','navFx.cpp','const bool dialog = showdialogbox || dboxInFrame;','const bool dialog = showdialogbox;'),
        ('launch-leaks-fx','navFx.cpp','launchOwned = true; scene.cancel();','launchOwned = false; scene.cancel();'),
        ('lost-return-mark','navFx.cpp','if (returnPending && !dialog) {','if (false) {'),
        ('lifted-anchor-on-row','navFx.cpp','128, 230, -direction, 1','128, 148, -direction, 1'),
        ('row-mark-before-scanout','navFx.cpp','128, 230, -direction, 1','128, 230, -direction, 0'),
        ('quiet-view-sound','navFx.h','case Beat::QuietMove: add(right ? StepRight : StepLeft,x,y,delay); break;', 'case Beat::QuietMove: add(right ? StepRight : StepLeft,x,y,delay); sound(Air,delay); break;'),
        ('lost-page-mark','navFx.cpp','navFxFire(vertical ? NavFx::Beat::QuietMove : NavFx::Beat::Page,','navFxFire(vertical ? NavFx::Beat::QuietMove : NavFx::Beat::QuietMove,'),
        ('stale-row-mark','navFx.cpp','navFxCancel(); // an interrupted row','/* removed */; // an interrupted row'),
        ('lost-row-cue-service','navTransition.cpp','navFxLiftReady();','/* missing service */'),
        ('lost-row-hook','navTransition.cpp','navFxRowTurn(vertical, direction);','/* removed row hook */'),
    ]
    for name,file,old,new in mutations:
        p=root/'romsel_dsimenutheme/arm9/source'/file
        original=p.read_text();assert old in original,name;p.write_text(original.replace(old,new,1))
        if file=='navTransition.cpp':
            caught=False
            try:wiring(root)
            except (AssertionError,ValueError):caught=True
            assert caught,name
        else:
            r=subprocess.run(['python3',str(test/'nav_fx_platform_test.py')],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,env={**os.environ,'NAV_FX_NEGATIVE':'1'})
            assert r.returncode!=0 and b'Assertion' in r.stdout,(name,r.stdout.decode()[-1500:])
        p.write_text(original)
        print('PASS negative control:',name,flush=True)
print('PASS nav_fx_beats: named beat wiring; actual platform rejected',len(mutations),'broken controls')
