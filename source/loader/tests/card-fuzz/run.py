#!/usr/bin/env python3
"""A stranger's SD card: every reader of the card's files, run on good, cut, wrong and random files (HOW: card.h, driver.cpp).

    run.py                      every test, 2 seconds of random changes each (the standing check, under 5 minutes)
    run.py --seconds 60 texture one test for longer
    run.py --fuzz 3600 texture  with libFuzzer, whose changes follow the code reached; new faults stay in the folder it names,
                                in slices of --slice seconds (900), each a new program with the files found so far

A fault leaves its file beside this script's output; the smallest go to faults/<test>/ and are run every time.
CARD32=<clang++ for 32-bit programs>: long and pointers of 4 bytes, as on the console. Without it this machine's own."""
import argparse, concurrent.futures, os, re, shutil, subprocess, sys, tempfile, threading, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if not os.environ.get('CARD_ON') and (ROOT / 'tools/host-tests/desk_gate.py').exists():
    sys.path.insert(0, str(ROOT / 'tools/host-tests')); sys.dont_write_bytecode = True
    import desk_gate  # one check at a time on a Mac


def tests():
    """Each <name>_test.cpp says in its first lines what it is made of, paths from the top of the tree:
    // sources: files of the program, compiled as they are    // include: more folders    // flags: more compiler words
    // link: more words for the last step ($CARDIO: the card that fails, cardio.h). $LIBNDS in a folder's name: the console's own headers (below).
    // planted: a file of the program | one of faults/<name>/ | words of the file | what stands there instead: a cure taken out again, which the test must see every time."""
    found = {}
    for f in sorted(HERE.glob('*_test.cpp')):
        said = {'sources': [], 'include': [], 'flags': [], 'link': [], 'planted': []}
        for line in f.read_text().splitlines()[:30]:
            if line.startswith('// planted: '):
                said['planted'].append([w[1:] if i else w for i, w in enumerate(line[12:].split(' |'))])
            m = re.match(r'// (sources|include|flags|link): (.*)', line)
            if m:
                said[m[1]] += m[2].split()
        found[f.name[:-len('_test.cpp')]] = said
    return found


TESTS = tests()
FLAGS = ['-g1', '-O1', '-funsigned-char', '-fno-omit-frame-pointer', '-Wno-everything', '-Wno-narrowing', '-DARM9', '-fno-sanitize-recover=all']


CARDIO = ['-Wl,' + ','.join('--wrap=' + c for c in 'fopen fclose fread fgets fgetc fwrite fputc fseek ftell fileno ftruncate stat remove unlink rename mkdir statvfs printf puts putchar'.split())]


def console():
    """The folder "include" of libnds: LIBNDS=, or "libnds" beside the 32-bit compiler."""
    return os.environ.get('LIBNDS') or str(Path(compiler()).parent / 'libnds')


def compiler():
    return os.environ.get('CARD32') or os.environ.get('CXX') or 'clang++'


def sh(cmd, **k):
    r = subprocess.run([str(c) for c in cmd], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', **k)
    return r.returncode, r.stdout


MADE, LOCK = {}, threading.Lock()  # tests made of the same files with the same words share them: compiled once


def compiled(cmd, src, folder):
    """The object of a source and '', or None and what the compiler said."""
    key = ' '.join(str(c) for c in cmd)
    with LOCK:
        first = key not in MADE
        if first:
            MADE[key] = concurrent.futures.Future()
            obj = folder / f'{len(MADE)}.o'
    if first:
        code, text = sh([*cmd, '-o', obj])
        MADE[key].set_result((None if code else obj, f'{src.name} does not compile:\n{text[-3000:]}'))
    return MADE[key].result()


def build(name, out, fuzz, first=()):
    said = TESTS[name]
    sources = said['sources']
    cxx = compiler()
    san = '-fsanitize=address,undefined' + (',fuzzer' if fuzz else '')
    base = [san, *FLAGS, *(['-DLIBFUZZER'] if fuzz else []), *said['flags'], *[a for i in [*first, HERE / 'shim', HERE, *[ROOT / i for i in said['include'] if '$LIBNDS' not in i]] for a in ('-I', i)],
            *[a for i in said['include'] if '$LIBNDS' in i for a in ('-idirafter', i.replace('$LIBNDS', console()))]]
    objs = []
    jobs = [(ROOT / s, True) for s in sources] + [(HERE / f'{name}_test.cpp', False), (HERE / 'driver.cpp', False), (HERE / 'console.cpp', False)]
    folder = out.parent / 'objects'
    folder.mkdir(exist_ok=True)
    for src, ours in jobs:
        c = src.suffix == '.c'
        tool = [re.sub(r'(clang|g)\+\+', lambda m: {'clang': 'clang', 'g': 'gcc'}[m[1]], cxx).replace('cxx32', 'cc32'), '-std=gnu11'] if c else [cxx, '-std=gnu++20', '-fno-rtti', '-fno-exceptions']
        obj, text = compiled([*tool, *base, *(['-include', HERE / 'memory.h'] if ours else []), '-c', src], src, folder)
        if not obj:
            return text
        objs.append(obj)
    code, text = sh([cxx, san, *objs, *[w for l in said['link'] for w in (CARDIO if l == '$CARDIO' else [l])], '-o', out / 'test'])
    return f'link:\n{text[-3000:]}' if code else None


def planted(name, out, env, before):
    """The test with each cure taken out again: what is said if it does not see that."""
    for n, (source, fault, words, instead) in enumerate(TESTS[name]['planted']):
        text = (ROOT / source).read_text()
        if words not in text:
            return f'planted {n + 1}: "{words}" is no longer in {source}'
        there = out / f'planted{n + 1}'
        there.mkdir()
        (there / Path(source).name).write_text(text.replace(words, instead))
        problem = build(name, there, False, [there])
        if problem:
            return f'planted {n + 1}: {problem}'
        code, text = sh([*before, there / 'test', '--file', HERE / 'faults' / name / fault], cwd=out / 'card', env=env)
        if code == 0 or 'FAULT' not in text:
            return f'planted {n + 1}: without "{words}" in {source} the test still passes'


def test(name, seconds, fuzz, slice_, keep):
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
    problem = planted(name, out, env, personality)
    if problem:
        return name, False, problem, time.time() - start
    if fuzz:
        corpus = out / 'corpus'
        corpus.mkdir()
        plain = keep / (name + '-plain')
        plain.mkdir()
        problem = build(name, plain, False)
        if problem:
            return name, False, problem, time.time() - start
        sh([*personality, plain / 'test', '--seeds', corpus], cwd=work, env=env)
        end, code, runs, text = time.time() + fuzz, 0, [], ''
        while not code and (not runs or end - time.time() >= 1):   # in slices, each a new program: on the console every start is one too, and what a start leaves behind adds up here
            part = max(1, min(slice_, round(end - time.time())))
            cmd = [out / 'test', corpus, *([faults] if faults.is_dir() else []), f'-max_total_time={part}', '-timeout=60', '-rss_limit_mb=1500', '-max_len=200000',
                   f'-artifact_prefix={out}/', '-print_final_stats=1', '-verbosity=1']   # (60: the longest good file takes 25 on a busy machine; how much is read is counted)
            code, text = sh([*personality, *cmd], cwd=work, env=env)
            runs.append(int((re.findall(r'number_of_executed_units: *(\d+)', text) or [0])[-1]))
    else:
        code, text = sh([*personality, out / 'test', seconds, out / 'fault.bin', *([faults] if faults.is_dir() else [])], cwd=work, env=env)
    (out / 'log.txt').write_text(text)
    if code == 0 and fuzz:
        text = f'PASS {sum(runs)} random files in {len(runs)} slices'
    elif code == 0:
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
    p.add_argument('--slice', type=int, default=900)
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
    red = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for f in concurrent.futures.as_completed([pool.submit(test, n, a.seconds, a.fuzz, a.slice, keep) for n in names]):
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
        shutil.rmtree(keep)
    print(f'all {len(names)} pass')


if __name__ == '__main__':
    main()
