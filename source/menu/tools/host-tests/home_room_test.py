#!/usr/bin/env python3
"""Home's one room for the clip's working buffers and the open case's tray (homeRoom.h), with the clip's real code cut out
of gamePreview.cpp: after Details the clip has the same bytes again whatever was allocated in between, the four buffers lie
apart and aligned for the ARM7 and the DMA, neither side writes while the other has it, a library without clips gets the
memory back, and with no memory both are refused without a trace and asked again."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, sys, tempfile
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
text = (SRC / 'gamePreview.cpp').read_text(); i = text.index('constexpr size_t PackRoom'); cut = text[i:text.index('u32 roomAsked', i)]
code = '''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "homeRoom.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define CARDRUN_SECTOR 512
#define PREVIEW_IDX_BYTES (256 * 192)
#define PREVIEW_BYTES (PREVIEW_IDX_BYTES * 2)
#define PREVIEW_PACK_MAX (PREVIEW_IDX_BYTES + 1024)
static bool none = false; static int asked = 0;
void *memalign(size_t a, size_t n) { asked++; void *p = nullptr; return none || posix_memalign(&p, a, n) ? nullptr : p; }
static void navTraceState(const char *) {}
static u16 *scratch; static u8 *idxStage, *packBuf, *packAlloc[2], *packBase[2];
''' + cut + '''
int main() {
	using namespace HomeRoom;
	// no memory: refused, nothing half taken, and asked again
	none = true; assert(!workspace() && !scratch && !idxStage && !packAlloc[0] && holder == Nobody && !take(Case)); none = false;
	// a library without clips: it goes back each time
	assert(take(Case) && holder == Case && !workspace() && !scratch); give(Case); assert(!room);
	assert(workspace()); freeWorkspace(); assert(!room && !scratch && !packBase[1]);
	// with clips
	assert(workspace()); keep(); u16 *const first = scratch; const int before = asked;
	struct { u8 *at; size_t n; } part[4] = {{(u8 *)scratch, PREVIEW_BYTES}, {idxStage, PREVIEW_IDX_BYTES}, {packBase[0], 101 * 512}, {packBase[1], 100 * 512}};
	part[2].n = 100 * 512;   // whole sectors: at most 511 bytes before a frame of 4 + PREVIEW_PACK_MAX
	static_assert((511 + 4 + PREVIEW_PACK_MAX + 511) / 512 == 100);
	for (int i = 0; i < 4; i++) { assert(!((uintptr_t)part[i].at & 31)); memset(part[i].at, i + 1, part[i].n); }
	for (int i = 0; i < 4; i++) for (size_t k = 0; k < part[i].n; k++) assert(part[i].at[k] == i + 1);
	assert(part[3].at + part[3].n <= (u8 *)room + Bytes);
	std::vector<void *> others;
	for (int n = 0; n < 50; n++) {
		assert(!take(Case)); freeWorkspace(); assert(!scratch && room);
		void *const tray = take(Case); assert(tray == first); memset(tray, 0xEE, Bytes); assert(!workspace());
		others.push_back(malloc(4096 * (n + 1)));                // what Details leaves behind
		give(Clip); assert(holder == Case); give(Case); assert(workspace() && scratch == first);
	}
	assert(asked == before); for (void *p : others) free(p); free(room);
	puts("PASS home_room: the clip's room is there after every Details, in one piece; aligned; nothing half taken without memory");
}
'''
with tempfile.TemporaryDirectory() as d:
    p = Path(d); (p / 'malloc.h').write_text('#pragma once\n#include <cstddef>\nvoid *memalign(size_t, size_t);\n'); (p / 't.cpp').write_text(code)
    subprocess.run(['clang++', '-std=c++20', '-DHOME_GUEST', '-Wall', '-Wno-unused-function', '-g', '-fsanitize=address,undefined', '-I', d, '-I', str(SRC), str(p / 't.cpp'), '-o', str(p / 't')], check=True)
    sys.exit(subprocess.run([str(p / 't')]).returncode)
