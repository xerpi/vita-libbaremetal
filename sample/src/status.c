/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <baremetal/syscon.h>
#include "status.h"

void status_draw_clock(struct screen *screen)
{
	struct syscon_rtc_date date;
	uint64_t time_us;
	uint32_t count;

	if (syscon_rtc_get_time(&time_us) < 0 ||
	    time_us < SYSCON_RTC_UNIX_EPOCH_US ||
	    syscon_rtc_get_count(&count) < 0) {
		screen_text(screen, LINE_CLOCK, "not set");
		return;
	}

	syscon_rtc_to_date(time_us, &date);
	screen_text(screen, LINE_CLOCK,
		    "%04u-%02u-%02u %02u:%02u:%02u UTC  counter %" PRIu32,
		    date.year, date.month, date.day, date.hour, date.minute,
		    date.second, count);
}
