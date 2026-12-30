#!/usr/bin/env python3
"""Run the actual chunked BIN reader and close path against native files."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
source = Path(sys.argv[1]).read_text() if len(sys.argv) > 1 else (SRC / 'gamePreview.cpp').read_text()
tmp = tempfile.TemporaryDirectory()   # PREVIEW_BIN_TEST_OUT keeps the files
out = Path(os.environ.get('PREVIEW_BIN_TEST_OUT') or tmp.name)
out.mkdir(parents=True, exist_ok=True)

def function(signature):
    start = source.index(signature)
    begin = source.index('{', start)
    depth = 0
    for end in range(begin, len(source)):
        depth += (source[end] == '{') - (source[end] == '}')
        if not depth:
            return source[start:end + 1]
    raise AssertionError(signature)

harness = r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
#include "previewSlotCache.h"
using u8=uint8_t; using u16=uint16_t;
#define BIT(n) (1u<<(n))
constexpr int PREVIEW_PIXELS=256*192, PREVIEW_BYTES=PREVIEW_PIXELS*2;
constexpr int PREVIEW_READ_CHUNK=12288, GAMEPREVIEW_MAX_FRAMES=3;
PreviewFrameSlots previewSlots;
FILE *loadFile=nullptr;
int loadSlot=-1, videoRun=0;
size_t loadOffset=0;
bool loadBroken=false;
int budgets=0;
u16 *slot(int i){return previewSlots.slot(i);}
void videoAsyncDrop(){} void cardRunClose(int*){}
void navTakeCardBudget(){++budgets;}
'''
tests = r'''
void begin(int index, int bytes) {
    loadFile=tmpfile();assert(loadFile);
    for(int i=0;i<bytes/2;++i){u16 p=(i*7+index)&0x7fff;assert(fwrite(&p,2,1,loadFile)==1);}
    rewind(loadFile);loadSlot=index;loadOffset=0;loadBroken=false;
}
int main(){
    // All three full frames become ready only at the final read, despite
    // closeLoad resetting the active file/slot. Repeat after title change.
    for(int cycle=0;cycle<2;++cycle){
        previewSlots.clearReady();
        for(int index=0;index<3;++index){
            assert(previewSlots.ensureStill(index));begin(index,PREVIEW_BYTES);
            for(int chunk=0;chunk<8;++chunk){
                bool done=continueBinLoad();
                assert(done==(chunk==7));
                assert(previewSlots.ready(index)==(chunk==7));
            }
            assert(!loadFile && loadSlot==-1 && !loadBroken);
            for(int i=0;i<PREVIEW_PIXELS;++i)
                assert(slot(index)[i]==(0x8000|((i*7+index)&0x7fff)));
        }
        assert(previewSlots.bytesLive()==3*98304);
    }
    // A short read never publishes a partial frame or its siblings.
    previewSlots.clearReady();begin(1,PREVIEW_READ_CHUNK+128);
    assert(!continueBinLoad());assert(!continueBinLoad());
    assert(loadBroken && !loadFile && loadSlot==-1);
    for(int i=0;i<3;++i)assert(!previewSlots.ready(i));
    // Missing allocation aborts before the first byte, without publication.
    previewSlots.freeSlot(2);begin(2,PREVIEW_BYTES);
    assert(!continueBinLoad() && loadBroken && !loadFile);
    assert(!previewSlots.ready(2));
    previewSlots.freeAll();
    puts("PASS: actual BIN reader publishes completed slots 0/1/2 across reset, exact pixels; short read and absent slot stay unready");
}
'''
body = function('void closeLoad()') + '\n' + function('bool continueBinLoad()')
def run(tag, body, caught=False):
    cpp = out / (tag + '.cpp')
    exe = out / tag
    cpp.write_text(harness + '\n' + body + '\n' + tests)
    subprocess.run(['clang++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-g', '-O1',
                    '-I'+str(SRC), str(cpp), '-o', str(exe)], check=True)
    done = subprocess.run([str(exe)], capture_output=caught, text=True)
    if caught:
        assert done.returncode and 'Assertion failed' in done.stderr, tag + ' was not caught'
        print('PASS: caught:', tag)
    else:
        assert done.returncode == 0, tag
run('test', body)
for tag, old, new in [
        ('slot-asked-after-closing', 'markReady(finishedSlot);', 'markReady(finishedSlot * 0 + loadSlot);'),
        ('short-read-published', 'if (got < want) { closeLoad(); loadBroken = true; return false; }',
         'if (got < want) { const int s = loadSlot; closeLoad(); loadBroken = true; previewSlots.markReady(s); return false; }'),
        ('pixels-left-transparent', 'px[i] |= BIT(15);', 'px[i] |= 0;')]:
    assert body.count(old) == 1, (tag, body.count(old))
    run(tag, body.replace(old, new), True)
