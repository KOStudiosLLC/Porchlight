#!/usr/bin/env python3
"""A key pressed before a question was wholly seen never answers it, on the host.

What is pressed on the picture of Home's page waits on a list and comes when the page is there (hgService.c, interface 2.9 section 6f). A
hurried player presses RIGHT, or X, and then A again and again: the row moves, "Switch games?" or "Close game?" opens, and no A of before
may say yes to it. The real hgService.c, navInput.cpp's own functions (cut out by input_wiring_test.py's glue) and the real NavDialogInput,
the one way into every question, sheet and notice. ASan and UBSan. Controls: the same with the door left open must fail.
Needs a host C and C++ compiler."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, shutil, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.dont_write_bytecode = True
import input_wiring_test as wiring, page_keys_test as keys
MUTANTS = [
    ('the list goes on behind the question', 'navInput.cpp', '    hgServiceKeysForget();', '    (void)0;', 'UNSEEN'),
    ('nothing is forgotten', 'hgService.c', 'if (s_list) {\n\t\ts_list = LIST_NOT;', 'if (0) {\n\t\ts_list = LIST_NOT;', 'UNSEEN'),
    ('the pad stays shut behind it', 'hgService.c', '\t\ts_list = LIST_NOT;\n\t\ts_waitUp = KEYS_OF_THE_GAME;', '\t\ts_list = LIST_KEPT;\n\t\ts_waitUp = KEYS_OF_THE_GAME;', 'FRESH'),
]
def harness(navinput):
    text = wiring.HARNESS.read_text()
    head = text[:text.index('// ---- one run of the browse loop')]; fresh = text[text.index('static void freshState() {'):text.index('// Frames 1..last')]
    for old, new in (('static unsigned sampleKeysForTrace() { return g_pad; }', 'extern "C" unsigned keypadGetState(void);\nstatic unsigned sampleKeysForTrace() { return keypadGetState(); }'),
                     ('static unsigned keysCurrent() { return g_pad; }', 'static unsigned keysCurrent() { return keypadGetState(); }'),
                     ('static void scanKeys() { g_latch = g_pad; ++g_scans; }', 'static void scanKeys() { g_latch = keypadGetState(); ++g_scans; }'),
                     ('// NAVINPUT_GLUE', 'extern "C" void hgServiceKeysForget(void);\n#define HOME_GUEST 1\n' + wiring.glue(navinput) + '\n#undef HOME_GUEST\n')):
        assert head.count(old) == 1, old
        head = head.replace(old, new)
    return head + fresh + 'bool gameWaitQuestion(bool) { return false; }   // whose POWER is while a sheet stands: launch_power_test.py\n#include "homeGuestAbi.h"\n' + (HERE / 'page_question_test.cpp').read_text()
def run(d, navinput, service):
    (d / 't.cpp').write_text(harness(navinput)); (d / 'hgService.c').write_text(service)
    cxx = shutil.which('clang++') or shutil.which('g++')
    subprocess.run(['cc', '-std=gnu11', *keys.FLAGS, *keys.includes(d), '-c', '-o', d / 's.o', d / 'hgService.c'], check=True)
    subprocess.run([cxx, '-std=c++17', *keys.FLAGS, '-Wno-invalid-offsetof', '-I', wiring.SOURCE, '-I', wiring.ROOT / 'universal/include', *keys.includes(d), '-o', d / 't', d / 't.cpp', d / 's.o'], check=True)
    r = subprocess.run([d / 't'], capture_output=True, text=True, timeout=600)
    return r.returncode, (r.stdout + r.stderr[:600]).strip()
def main():
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t); keys.stand_ins(t); (t / 'nds').mkdir(); (t / 'nds/ndstypes.h').write_text('#pragma once\n#include <cstdint>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;\n')
        texts = {'navInput.cpp': wiring.NAVINPUT.read_text(), 'hgService.c': keys.service()}
        code, said = run(t, texts['navInput.cpp'], texts['hgService.c'])
        if code: sys.exit('FAIL page_question_test: ' + said)
        for name, file, old, new, tag in MUTANTS:
            if texts[file].count(old) != 1: sys.exit(f'FAIL page_question_test: the control "{name}" finds its line {texts[file].count(old)} times')
            changed = dict(texts, **{file: texts[file].replace(old, new)})
            code, wrong = run(t, changed['navInput.cpp'], changed['hgService.c'])
            if not code or f'[{tag}]' not in wrong: sys.exit(f'FAIL page_question_test: nobody sees "{name}": ' + wrong)
            print(f'control "{name}": ' + wrong.splitlines()[0])
    print('page question: ok, ' + said.splitlines()[-1] + f'; {len(MUTANTS)} controls seen')
if __name__ == '__main__': main()
