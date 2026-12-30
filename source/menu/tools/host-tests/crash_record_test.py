#!/usr/bin/env python3
"""Crash records (lane G6, 2026-09-26): when the menu crashes, keep a record
and let the next boot read it.

    python3 tools/host-tests/crash_record_test.py

1. crash_record_test.cpp against universal/include/common/crashRecord.h (the
   firmware's own header), under ASan/UBSan: the text format, parsing, the seal,
   a record surviving a simulated reset and written exactly once, the 8-file
   rotation, the 3-boot attempt limit, a quiet boot and the stack rule.
2. Wiring, read from the sources: the handler draws the guru screen first,
   then keeps the record, and cannot re-enter; the capture uses no heap, no
   card and no stdio; the boot writes after the file-operation recovery and
   before a hook starts (common/navHooks.h); the debug crash combo is off by
   default; the Home guest keeps nothing.
Negative controls: five broken copies of the headers (rotation off by one, the
CRC not checked, the seal not broken once written, trace bytes unsanitised,
no attempt limit) must each fail the
C++ test, and four broken copies of the wiring must each fail step 2.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
test = Path(__file__).with_suffix('.cpp')
out = Path(os.environ.get('BUILDER2_FIXTURE_ROOT') or tempfile.mkdtemp(prefix='crash-record-')) / 'crash-record'
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)
CXX = os.environ.get('CXX', 'clang++' if shutil.which('clang++') else 'g++')
FLAGS = ['-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']

HDR = root / 'universal/include/common/crashRecord.h'


def run_cpp(tag, uni_inc, arm_inc):
    exe = out / ('crash_record_test_' + tag)
    b = subprocess.run([CXX, *FLAGS, '-I', str(uni_inc), '-I', str(arm_inc), str(test), '-o', str(exe)],
                       capture_output=True, text=True)
    if b.returncode:
        return False, 'build failed: ' + b.stderr[-2000:]
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=300)
    return r.returncode == 0, r.stdout + r.stderr


def broken_tree(tag, header_edits):
    base = out / ('tree_' + tag)
    uni = base / 'universal/include'
    arm = base / 'arm9/include'
    (uni / 'common').mkdir(parents=True)
    shutil.copytree(root / 'romsel_dsimenutheme/arm9/include', arm)
    for path, edits in ((uni / 'common/crashRecord.h', header_edits),):
        src = HDR.read_text()
        for old, new in edits:
            if old not in src:
                raise SystemExit('FAIL crash_record_test: control %s: text not found: %r' % (tag, old))
            src = src.replace(old, new, 1)
        path.write_text(src)
    return uni, arm


ok, text = run_cpp('real', root / 'universal/include', root / 'romsel_dsimenutheme/arm9/include')
sys.stdout.write(text)
if not ok:
    raise SystemExit('FAIL crash_record_test: the real headers')

CONTROLS = {
    'rotation_off_by_one': [('return crashRecordNewest(seqs) + 1u;', 'return crashRecordNewest(seqs);')],
    'crc_not_checked': [('    if (rec->crc != crashRecordCrc32(rec, crashRecordSealedBytes())) return 0;\n', '')],
    'seal_kept_after_write': [('        crashRecordClear(rec);\n        res.newestSeq = seq;', '        res.newestSeq = seq;')],
    'trace_unsanitised': [("crashTextChar_(t, (c >= 0x20 && c < 0x7F) ? c : '?');", 'crashTextChar_(t, c);'),
                           ("        if (c == '\\r' || c == '\\n') continue;\n", '')],
    'no_attempt_limit': [('    if (have && rec->attempts >= CRASH_RECORD_MAX_ATTEMPTS) {', '    if (0) {')],
}
for tag, h in CONTROLS.items():
    uni, arm = broken_tree(tag, h)
    ok, text = run_cpp(tag, uni, arm)
    if ok:
        raise SystemExit('FAIL crash_record_test: negative control %s passed' % tag)
    first = next((ln for ln in text.splitlines() if ln.startswith('FAIL')), text.strip().splitlines()[-1] if text.strip() else '?')
    print('PASS negative control %s caught (%s)' % (tag, first[:110]))


# ---- 2. wiring ----------------------------------------------------------------
def body(src, name):
    m = re.search(r'^[^\n;]*\b' + re.escape(name) + r'\s*\([^;{\n]*\)\s*\{', src, re.M)
    if not m:
        return None
    i = src.index('{', m.start())
    depth, j = 1, i + 1
    while depth:
        depth += (src[j] == '{') - (src[j] == '}')
        j += 1
    return src[i:j]


def wiring(files):
    guru, glue, main_all, mk = (files[k] for k in
                                               ('guru', 'glue', 'main', 'mk'))
    problems = []
    h = body(guru, 'myHandler') or ''
    a, b = h.find('myGuruMeditationDump(ctx)'), h.find('crashRecordCapture(')
    if a < 0 or b < 0 or b < a:
        problems.append('the handler must draw the guru screen, then keep the record')
    if 's_inHandler' not in h.split('myGuruMeditationDump')[0]:
        problems.append('the handler must refuse to re-enter before it draws anything')
    if not re.search(r'__attribute__\(\(weak\)\)\s*int crashRecordCapture', guru):
        problems.append('the handler must carry a weak no-op crashRecordCapture for the other programs')
    cap = body(glue, 'crashRecordCapture') or ''
    if not cap:
        problems.append('navCrashRecord.cpp must define crashRecordCapture')
    for bad in ('malloc', 'new ', 'fopen', 'fwrite', 'printf', 'mkdir', 'stat(', 'navLog(', 'navLogNote', 'ms()'):
        if bad in cap:
            problems.append('the capture must not use %s' % bad.strip())
    if 'crashRecordStackReadable' not in cap or 'DC_FlushRange' not in cap or 'crashRecordSeal' not in cap:
        problems.append('the capture must check the stack, seal the block and clean the cache over it')
    arm = body(glue, 'crashRecordArm') or ''
    if not re.search(r'#if defined\(HOME_GUEST\).*?g_armed = false', arm, re.S):
        problems.append('the Home guest must keep nothing')
    if 'REG_SCFG_EXT >> 14' not in arm or 'isDSiMode()' not in arm:
        problems.append('only a DSi-mode console with 16 MB keeps records')
    if '__builtin_trap' in arm and not re.search(r'#if CRASH_TEST_KEYS\n(?:(?!#endif).)*__builtin_trap', arm, re.S):
        problems.append('the deliberate crash must be inside #if CRASH_TEST_KEYS')
    if not re.search(r'^CRASH_TEST_KEYS \?= 0$', mk, re.M):
        problems.append('CRASH_TEST_KEYS must default to 0')
    i_rec = main_all.find('navFileOpsRecover()')
    i_col = main_all.find('crashRecordBootCollect(')
    i_hook = main_all.find('navHookStart();')
    i_arm = main_all.find('crashRecordArm();')
    i_exc = main_all.find('myExceptionHandler();')
    if not (0 <= i_rec < i_col < i_hook):
        problems.append('the boot writes after the file-operation recovery and before navHookStart()')
    if not (0 <= i_exc < i_arm < i_col):
        problems.append('crashRecordArm() comes right after the handler is installed, before the collect')
    return problems


sources = {
    'guru': root / 'universal/arm9/source/my_gurumeditation.c',
    'glue': root / 'romsel_dsimenutheme/arm9/source/navCrashRecord.cpp',
    'main': root / 'universal/arm9/source/mainAll.cpp',
    'mk': root / 'romsel_dsimenutheme/arm9/Makefile',
}
real = {k: p.read_text() for k, p in sources.items()}
problems = wiring(real)
if problems:
    raise SystemExit('FAIL crash_record_test wiring: ' + '; '.join(problems))
print('PASS wiring: guru screen then record, no re-entry; capture RAM-only; boot writes after recovery, before the hooks; debug combo off; guest keeps nothing')

WIRING_CONTROLS = {
    'record_before_guru': ('guru', '\tmyGuruMeditationDump(ctx);\n\t// RAM only, no card, no heap: the next boot writes the file.\n\tif (crashRecordCapture(ctx, s_kind, s_codeAddress, s_exceptionAddress))\n\t\tiprintf("\\x1b[13;2HCrash record kept.");',
                           '\tif (crashRecordCapture(ctx, s_kind, s_codeAddress, s_exceptionAddress))\n\t\tiprintf("\\x1b[13;2HCrash record kept.");\n\tmyGuruMeditationDump(ctx);'),
    'capture_writes_card': ('glue', '    crashRecordSeal(rec);\n    DC_FlushRange', '    crashRecordSeal(rec);\n    { FILE *f = fopen("sd:/x", "wb"); if (f) fclose(f); }\n    DC_FlushRange'),
    'collect_after_hooks': ('main', '\tnavHookStart();\n', '\tnavHookStart();\n\tcrashRecordBootCollect(0);\n'),
    'combo_on_by_default': ('mk', 'CRASH_TEST_KEYS ?= 0', 'CRASH_TEST_KEYS ?= 1'),
}
for tag, (key, old, new) in WIRING_CONTROLS.items():
    files = dict(real)
    if old not in files[key]:
        raise SystemExit('FAIL crash_record_test: wiring control %s: text not found' % tag)
    files[key] = files[key].replace(old, new, 1)
    if tag == 'collect_after_hooks':      # the real call removed, the late one kept
        files[key] = files[key].replace('\tcrashRecordBootCollect(sys().isRunFromSD() ? 1 : 0);\n', '', 1)
    p = wiring(files)
    if not p:
        raise SystemExit('FAIL crash_record_test: wiring control %s passed' % tag)
    print('PASS wiring control %s caught (%s)' % (tag, p[0]))

print('PASS crash_record_test: format, rotation, reset, attempts, wiring; 5 + 4 negative controls caught')
