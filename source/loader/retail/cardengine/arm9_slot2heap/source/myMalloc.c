/*
	Memory for a game out of the Slot-2 RAM expansion: first fit, neighbours joined when a block is given back.
	Written for this project in 2026; it replaces code from a blog that stated no licence.
	Part of a changed nds-bootstrap, under the GNU General Public License, version 3 or later.
*/
#include <nds/ndstypes.h>
#include <stddef.h>

extern u32 memory;
extern u32 memorySize;

// A block's head: the room behind it in bytes, a multiple of 8; the lowest bit is set while it is in use.
// Blocks lie end to end, so the next head is found by adding.
typedef struct Head { u32 room; u32 check; } Head;
#define IN_USE 1u
#define CHECK 0x5A4D4233u

static u8 *begin(void) { return (u8*)((memory + 7) & ~7u); }
static u8 *end(void) { return (u8*)((memory + memorySize) & ~7u); }
static Head *after(Head *h) { return (Head*)((u8*)(h + 1) + (h->room & ~7u)); }
static bool ready = false;

void *MyMalloc(size_t bytes) {
	Head *const last = (Head*)end();
	if (!ready) {
		Head *all = (Head*)begin();
		all->room = (u32)((u8*)last - (u8*)(all + 1));
		all->check = CHECK;
		ready = true;
	}
	if (bytes > memorySize) return NULL;
	const u32 want = bytes ? (bytes + 7) & ~7u : 8;
	for (Head *h = (Head*)begin(); h < last; h = after(h)) {
		if ((h->room & IN_USE) || h->room < want) continue;
		if (h->room >= want + sizeof(Head) + 8) {
			Head *rest = (Head*)((u8*)(h + 1) + want);
			rest->room = h->room - want - sizeof(Head);
			rest->check = CHECK;
			h->room = want;
		}
		h->room |= IN_USE;
		return h + 1;
	}
	return NULL;
}

void MyFree(void *ptr) {
	Head *const last = (Head*)end();
	if (!ready || (u8*)ptr < begin() + sizeof(Head) || (u8*)ptr >= end() || ((u32)(size_t)ptr & 7)) return;
	Head *h = (Head*)ptr - 1;
	if (h->check != CHECK || !(h->room & IN_USE)) return;
	h->room &= ~IN_USE;
	for (h = (Head*)begin(); h < last; ) {
		Head *next = after(h);
		if (next < last && !(h->room & IN_USE) && !(next->room & IN_USE)) {
			h->room += next->room + sizeof(Head);
			next->check = 0;
		} else h = next;
	}
}
