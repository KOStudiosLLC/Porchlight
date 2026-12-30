#include "date.h"

#include <ctime>

#include "common/twlmenusettings.h"
#include "common/tonccpy.h"
#include "language.h"

tm iTimeParts;

/**
 * Get the current date formatted for the current language.
 * @return std::string containing the date
 */
std::string getDate(void)
{
	// Asked for in every round of the menu, and written anew only with a new second.
	static time_t written = 0; static char buf[24];
	time_t raw;
	time(&raw);
	if (raw != written || !buf[0]) { written = raw; strftime(buf, sizeof(buf), STR_DATE_FORMAT.c_str(), localtime(&raw)); }
	return std::string(buf);
}

/**
 * Get the current time formatted for the top bar.
 * @return std::string containing the time.
 */
std::string retTime(void)
{
	static time_t written = 0; static bool half = false; static char buf[24];      // as above
	time_t raw;
	time(&raw);
	if (raw != written || half != ms().show12hrClock || !buf[0]) {
		written = raw; half = ms().show12hrClock;
		strftime(buf, sizeof(buf), half ? STR_TIME_FORMAT_12.c_str() : STR_TIME_FORMAT_24.c_str(), localtime(&raw));
	}
	return std::string(buf);
}
