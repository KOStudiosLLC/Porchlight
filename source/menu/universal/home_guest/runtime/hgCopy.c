// The plain copies a hardware guest uses where the menu's code names a block transfer
// (common/homeGuestVideo.h). The painted guest has the same four in hgVideo.c, which a
// hardware guest does not link; this file is left out of a painted guest's link.
#ifdef HOME_GUEST_HW
#include <string.h>
#include <nds/ndstypes.h>

void hgCopy32(const void *src, void *dst, u32 bytes)
{
	memmove(dst, src, bytes & ~3u);
}

void hgCopy16(const void *src, void *dst, u32 bytes)
{
	memmove(dst, src, bytes & ~1u);
}

void hgFill32(u32 value, void *dst, u32 bytes)
{
	u32 *d = (u32 *)dst;
	for (u32 n = bytes / 4; n; n--)
		*d++ = value;
}

void hgFill16(u16 value, void *dst, u32 bytes)
{
	u16 *d = (u16 *)dst;
	for (u32 n = bytes / 2; n; n--)
		*d++ = value;
}
#endif
