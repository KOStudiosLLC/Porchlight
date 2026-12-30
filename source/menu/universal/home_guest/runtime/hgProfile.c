// Guest Home: a sampling profiler for rig runs (profiling builds only:
// make guest HG_PROFILE=1). Every other HBlank the interrupted pc (recorded by
// the IRQ entry, irq_handler.32.s) goes into a ring in lent memory; a rig
// savestate taken in Home reads it back (tools read __hg_prof_pc and
// __hg_prof_n by symbol) and symbolises it with the guest ELF. The sampler
// costs about 5% of the CPU; nothing of it is in a normal guest build.
#ifdef HG_PROFILE
#include <calico/types.h>
#include <calico/system/irq.h>
#include <calico/nds/irq.h>
#include <calico/nds/lcd.h>
#include "hgInternal.h"

#define HG_PROF_SAMPLES 32768u

volatile u32 __hg_irq_pc;
u32 __hg_prof_pc[HG_PROF_SAMPLES];
volatile u32 __hg_prof_n;      // samples taken (the first HG_PROF_SAMPLES are kept: about 250 frames)
static u32 s_tick;

static void hgProfileSample(void)
{
	if (++s_tick & 1)
		return;
	if (__hg_prof_n < HG_PROF_SAMPLES)       // the first samples of the session: the start-up
		__hg_prof_pc[__hg_prof_n] = __hg_irq_pc;
	__hg_prof_n++;
}

// Named events with the VBlank count and the scanline (what took the time
// between samples), and the SD sectors read so far: hgProfileNote("path", a, b)
// from the menu's own loaders (b is not kept).
typedef struct HgProfNote { u32 vblank; u16 line, sample; u32 a, sectors; char text[32]; } HgProfNote;
#define HG_PROF_NOTES 256u
HgProfNote __hg_prof_notes[HG_PROF_NOTES];
volatile u32 __hg_prof_notes_n;
extern volatile u32 __hg_vblank_count;
extern u32 __hg_sd_sectors;

void hgProfileNote(const char *text, u32 a, u32 b)
{
	(void)b;
	const u32 k = __hg_prof_notes_n;
	if (k >= HG_PROF_NOTES)
		return;
	HgProfNote *n = &__hg_prof_notes[k];
	n->vblank = __hg_vblank_count;
	n->line = (u16)(REG_VCOUNT & 0x1FF);
	n->sample = (u16)(__hg_prof_n < 0xFFFFu ? __hg_prof_n : 0xFFFFu);   // the samples before this note
	n->a = a;
	n->sectors = __hg_sd_sectors;
	u32 len = 0;
	while (text[len])
		len++;
	const char *from = len > sizeof(n->text) - 1 ? text + len - (sizeof(n->text) - 1) : text;   // the tail: the file name
	u32 i = 0;
	for (; from[i] && i < sizeof(n->text) - 1; i++)
		n->text[i] = from[i];
	n->text[i] = 0;
	__hg_prof_notes_n = k + 1;
}

void hgProfileStart(u32 owned)
{
	if (!(owned & IRQ_HBLANK))
		return;
	irqSet(IRQ_HBLANK, hgProfileSample);
	lcdSetIrqMask(DISPSTAT_IE_HBLANK, DISPSTAT_IE_HBLANK);
	irqEnable(IRQ_HBLANK);
}
#endif
