#!/usr/bin/env python3
"""A stranger's SD card: every reader of the card's files, run on good, cut, wrong and random files (HOW: card.h, driver.cpp).

    run.py                      every test, 2 seconds of random changes each (the standing check, under 5 minutes)
    run.py --seconds 60 texture one test for longer
    run.py --faults texture     only the files in faults/, each by itself: which of them are red (without a cure all of its own)
    run.py --fuzz 3600 texture  with libFuzzer, whose changes follow the code reached; new faults stay in the folder it names

A fault leaves its file beside this script's output; the smallest go to faults/<test>/ and are run every time.
CARD32=<clang++ for 32-bit programs>: long and pointers of 4 bytes, as on the console. Without it this machine's own."""
import argparse, concurrent.futures, os, re, shutil, subprocess, sys, tempfile, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if not os.environ.get('CARD_ON') and (ROOT / 'tools/host-tests/desk_gate.py').exists():
    sys.path.insert(0, str(ROOT / 'tools/host-tests')); sys.dont_write_bytecode = True
    import desk_gate  # one check at a time on a Mac


def tests():
    """Each <name>_test.cpp says in its first lines what it is made of, paths from the top of the tree:
    // sources: files of the program, compiled as they are    // include: more folders    // flags: more compiler words
    // bits: 32   puts addresses into numbers of 32 bits, as the console may: only with CARD32
    // cut: FILE name name   these functions, as they stand in FILE, for #include "cut/<first name>.inc" """
    found = {}
    for f in sorted(HERE.glob('*_test.cpp')):
        said = {'sources': [], 'include': [], 'flags': [], 'cut': [], 'bits': []}
        for line in f.read_text().splitlines()[:30]:
            m = re.match(r'// (sources|include|flags|cut|bits): (.*)', line)
            if m:
                said[m[1]] += [m[2].split()] if m[1] == 'cut' else m[2].split()
        found[f.name[:-len('_test.cpp')]] = said
    return found


TESTS = tests()
FLAGS = ['-g1', '-O1', '-funsigned-char', '-fno-omit-frame-pointer', '-w', '-Wno-narrowing', '-DARM9', '-fno-sanitize-recover=all']


def compiler():
    return os.environ.get('CARD32') or os.environ.get('CXX') or 'clang++'


def sh(cmd, **k):
    r = subprocess.run([str(c) for c in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', **k)
    return r.returncode, r.stdout


def cut(path, names):
    """Whole functions of a file too large to stand alone: from the line that opens them to the first brace at its own indent."""
    lines, text = (ROOT / path).read_text().splitlines(), []
    for n in names:
        at = [i for i, l in enumerate(lines) if re.match(rf'[^\s/#}}].*?(?<![\w:]){re.escape(n)}\(', l) and re.search(r'[{;]', ' '.join(lines[i:i + 20]) + ';')[0] == '{']
        if not at:
            raise SystemExit(f'{path}: no function {n}')
        for i in at:
            end = i if lines[i].rstrip().endswith('}') else next(k for k in range(i, len(lines)) if lines[k].startswith('}'))
            text += [f'#line {i + 1} "{ROOT / path}"', *lines[i:end + 1]]
    return '\n'.join(text) + '\n'


def build(name, out, fuzz):
    said = TESTS[name]
    (out / 'cut').mkdir()
    for path, *names in said['cut']:
        (out / 'cut' / (re.sub(r'\W', '', names[0].split('::')[-1]) + '.inc')).write_text(cut(path, names))
    sources = said['sources']
    cxx = compiler()
    san = '-fsanitize=address,undefined' + (',fuzzer' if fuzz else '')
    base = [san, *FLAGS, *(['-DLIBFUZZER'] if fuzz else []), *said['flags'], *[a for i in [HERE / 'shim', HERE, out, *[ROOT / i for i in said['include']]] for a in ('-I', i)]]
    objs = []
    jobs = [(ROOT / s, True) for s in sources] + [(HERE / f'{name}_test.cpp', False), (HERE / 'driver.cpp', False), (HERE / 'console.cpp', False)]
    for i, (src, ours) in enumerate(jobs):
        obj = out / f'{i}.o'
        c = src.suffix == '.c'
        tool = [re.sub(r'(clang|g)\+\+', lambda m: {'clang': 'clang', 'g': 'gcc'}[m[1]], cxx).replace('cxx32', 'cc32'), '-std=gnu11'] if c else [cxx, '-std=gnu++20', '-fno-rtti', '-fno-exceptions']
        code, text = sh([*tool, *base, *(['-include', HERE / 'memory.h'] if ours else []), '-c', src, '-o', obj])
        if code:
            return f'{src.name} does not compile:\n{text[-3000:]}'
        objs.append(obj)
    code, text = sh([cxx, san, *objs, '-o', out / 'test'])
    return f'link:\n{text[-3000:]}' if code else None


def test(name, seconds, fuzz, keep, single=False):
    out = keep / name
    out.mkdir(parents=True)
    start = time.time()
    problem = build(name, out, fuzz)
    if problem:
        return name, False, problem, time.time() - start
    work = out / 'card'
    work.mkdir()
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0:quarantine_size_mb=16:allocator_may_return_null=1:detect_stack_use_after_return=0',
               UBSAN_OPTIONS='print_stacktrace=1')
    personality = ['setarch', '-R'] if sys.platform == 'linux' and shutil.which('setarch') else []
    faults = HERE / 'faults' / name
    if single:
        red = []
        for f in sorted(faults.iterdir()) if faults.is_dir() else []:
            code, text = sh([*personality, out / 'test', '--file', f], cwd=work, env=env)
            if code:
                red.append(f.name + ': ' + next((l for l in text.splitlines() if re.search(r'FAULT:|ERROR|runtime error', l)), '?')[:150])
        return name, not red, '\n    '.join(red) or 'every file in faults/ passes', time.time() - start
    if fuzz:
        corpus = out / 'corpus'
        corpus.mkdir()
        plain = keep / (name + '-plain')
        plain.mkdir()
        problem = build(name, plain, False)
        if problem:
            return name, False, problem, time.time() - start
        sh([*personality, plain / 'test', '--seeds', corpus], cwd=work, env=env)
        cmd = [out / 'test', corpus, *([faults] if faults.is_dir() else []), f'-max_total_time={fuzz}', '-timeout=5', '-rss_limit_mb=1500', '-max_len=200000',
               f'-artifact_prefix={out}/', '-print_final_stats=1', '-verbosity=1']
        code, text = sh([*personality, *cmd], cwd=work, env=env)
    else:
        code, text = sh([*personality, out / 'test', seconds, out / 'fault.bin', *([faults] if faults.is_dir() else [])], cwd=work, env=env)
    (out / 'log.txt').write_text(text)
    if code == 0:
        text = ' '.join(l for l in text.splitlines() if re.search(r'PASS|executed_units|Done|new_units', l))
    else:
        lines = [l for l in text.splitlines() if re.search(r'FAULT|ERROR|runtime error|^\s+#[0-9] .*(source|include|card-fuzz)|SUMMARY', l)]
        text = '\n    '.join(lines[:12] or text.splitlines()[-15:])
    return name, code == 0, text, time.time() - start


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('tests', nargs='*')
    p.add_argument('--seconds', type=float, default=2)
    p.add_argument('--fuzz', type=int, default=0)
    p.add_argument('--faults', action='store_true')
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--keep', type=Path)
    a = p.parse_args()
    names = a.tests or list(TESTS)
    if set(names) - set(TESTS):
        p.error('no such test: ' + ' '.join(set(names) - set(TESTS)))
    os.nice(15)
    fast = '/dev/shm' if os.path.isdir('/dev/shm') and not a.keep else None
    keep = a.keep or Path(tempfile.mkdtemp(prefix='card-', dir=fast))
    keep = keep.resolve()
    if not os.environ.get('CARD32'):
        for n in [n for n in names if TESTS[n]['bits']]:
            names.remove(n)
            print(f'NOT RUN {n} (wants CARD32, a compiler for 32-bit programs)', flush=True)
    red = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for f in concurrent.futures.as_completed([pool.submit(test, n, a.seconds, a.fuzz, keep, a.faults) for n in names]):
            name, good, text, took = f.result()
            red += not good
            print(f"{'PASS' if good else 'RED '} {name} ({took:.0f} s) {text}", flush=True)
            if good and not a.keep:
                for d in (keep / name, keep / (name + '-plain')):
                    if d.is_dir():
                        shutil.rmtree(d)
    if red:
        sys.exit(f'{red} of {len(names)} red; files in {keep}')
    if not a.keep:
        keep.rmdir()
    print(f'all {len(names)} pass')


if __name__ == '__main__':
    main()
