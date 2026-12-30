// No program of ours has a time zone: nothing sets TZ, and the DSi's clock is
// local time already. newlib still asks for one at every localtime(), mktime()
// and strftime(), and to read a zone it brings a text scanner and the table of
// every wide letter's kind: 22 KB of Home's image that is never used.
// Without TZ newlib's own function (tzset_r.c) writes "GMT", no offset and no
// summer time, which is what these variables hold from the start (tzvars.c,
// gettzinfo.c). So nothing is left to do here. Both functions stand in one
// file in newlib and are both answered, so that file is never linked;
// tools/host-tests/home_time_zone_test.py watches that nothing sets a zone.
#include <reent.h>

void _tzset_unlocked_r(struct _reent *reent)
{
	(void)reent;
}

void _tzset_r(struct _reent *reent)
{
	(void)reent;
}
