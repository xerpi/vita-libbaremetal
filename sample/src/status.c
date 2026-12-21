/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <stdio.h>
#include <baremetal/syscon.h>
#include "sample_log.h"
#include "status.h"

/* The longest battery description */
#define STATUS_BATTERY_TEXT_SIZE 64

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

static const char *battery_state(const struct syscon_battery *battery)
{
	if (battery->charging)
		return "charging";
	if (battery->external_power)
		return "plugged in";
	return "on battery";
}

/* The battery in a line of text, or why there is none */
static void describe_battery(char *text, size_t size)
{
	struct syscon_battery battery;
	int temperature;

	if (syscon_get_battery(&battery) < 0) {
		snprintf(text, size, "read failed");
	} else if (!battery.present) {
		snprintf(text, size, "none, %s",
			 battery.external_power ? "external power"
						: "no external power");
	} else {
		temperature = battery.temperature;
		if (temperature < 0)
			temperature = -temperature;
		/* Short enough for the screen, volts and tenths of degrees */
		snprintf(text, size,
			 "%u%% %s %u/%u mAh %u.%02u V %d mA %s%d.%d C",
			 battery.percent, battery_state(&battery),
			 battery.remain_mah, battery.full_mah,
			 battery.voltage_mv / 1000,
			 battery.voltage_mv % 1000 / 10, battery.current_ma,
			 battery.temperature < 0 ? "-" : "", temperature / 100,
			 temperature % 100 / 10);
	}
}

void status_log_battery(void)
{
	char text[STATUS_BATTERY_TEXT_SIZE];

	describe_battery(text, sizeof(text));
	LOG("Battery: %s\n", text);
}

void status_draw_battery(struct screen *screen)
{
	char text[STATUS_BATTERY_TEXT_SIZE];

	describe_battery(text, sizeof(text));
	screen_text(screen, LINE_BATTERY, "%s", text);
}
