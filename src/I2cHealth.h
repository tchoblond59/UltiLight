#pragma once
#include <stdint.h>

// Per-address state. Unsigned elapsed times remain valid across millis() wrap.
struct I2cHealth
{
	uint32_t errors = 0, incidents = 0, attempted = 0, acknowledged = 0;
	uint8_t code = 0, failures = 0;
	uint8_t lastErrorCode = 0;
	uint32_t lastError = 0;
	bool recent(uint32_t now)
	{
		if (uint32_t(now - lastError) >= 60000) lastErrorCode = 0;
		return lastErrorCode != 0;
	}
	bool tested = false, hasAck = false, changed = false, ageSaturated = false;

	uint32_t delayMs() const
	{
		return failures == 0 ? 0 : failures <= 3 ? 1000 : failures <= 10 ? 5000 :
			failures <= 30 ? 15000 : 60000;
	}

	bool ready(uint32_t now) const { return uint32_t(now - attempted) >= delayMs(); }
	bool probeDue(uint32_t now) const
	{
		return !tested || (failures ? ready(now) : uint32_t(now - attempted) >= 15000);
	}

	void record(uint8_t result, uint32_t now)
	{
		changed |= result != code;
		tested = true;
		attempted = now;
		code = result;
		if (result == 0)
		{
			hasAck = true;
			ageSaturated = false;
			acknowledged = now;
			failures = 0;
			return;
		}
		lastErrorCode = result;
		lastError = now;
		if (!failures) ++incidents;
		if (failures < 255) ++failures;
		++errors;
	}

	uint16_t age(uint32_t now)
	{
		if (!hasAck) return 0xffff;
		uint32_t seconds = uint32_t(now - acknowledged) / 1000;
		if (seconds >= 0xfffe) ageSaturated = true;
		return ageSaturated ? 0xfffe : seconds;
	}
};
