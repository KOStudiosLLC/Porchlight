// Guest Home: the console clock's registers as a time_t (ABI 2.2 section 3b).
//
// The ARM7 service hands the guest the RTC's own date and time registers (BCD,
// as the chip holds them) and its status register 1. The menu shows the time
// through time()/localtime() with no time zone, exactly as the menu's own
// Calico ARM7 publishes it outside Home: the clock's local date and time
// counted as seconds since 1970-01-01 00:00. Plain arithmetic, no hardware:
// tools/host-tests/home_guest_clock_test.py compiles this on the host.
#ifndef HG_CLOCK_H
#define HG_CLOCK_H

#include <stdint.h>

static inline int hgClockBcd(uint8_t v, int *ok)
{
	if ((v & 0x0F) > 9 || (v >> 4) > 9)
		*ok = 0;
	return (v >> 4) * 10 + (v & 0x0F);
}

// Days from 1970-01-01 to y-m-d (proleptic Gregorian; H. Hinnant's days_from_civil).
static inline int64_t hgClockDays(int y, int m, int d)
{
	y -= m <= 2;
	const int64_t era = (y >= 0 ? y : y - 399) / 400;
	const int64_t yoe = y - era * 400;
	const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

// rtc: year (20yy), month, day, weekday, hour (bit 6 PM), minute, second, BCD.
// status1 bit 1: the clock counts hours 0-23; else in twelves with bit 6 PM
// (0-11 on the S-35180; a 12 is read as 0 too). Returns 0 for registers no
// clock would hold.
static inline int64_t hgClockFromRtc(const uint8_t rtc[7], uint8_t status1)
{
	int ok = 1;
	const int year = 2000 + hgClockBcd(rtc[0], &ok);
	const int month = hgClockBcd(rtc[1] & 0x1F, &ok);
	const int day = hgClockBcd(rtc[2] & 0x3F, &ok);
	int hour = hgClockBcd(rtc[4] & 0x3F, &ok);
	const int minute = hgClockBcd(rtc[5] & 0x7F, &ok);
	const int second = hgClockBcd(rtc[6] & 0x7F, &ok);
	if (!(status1 & 0x02)) {
		if (hour > 12)
			ok = 0;
		hour = (hour % 12) + ((rtc[4] & 0x40) ? 12 : 0);
	}
	if (!ok || month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59)
		return 0;
	return hgClockDays(year, month, day) * 86400 + hour * 3600 + minute * 60 + second;
}

#endif
