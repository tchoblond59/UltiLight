#pragma once
#include <stdint.h>

class I2cBusManager
{
public:
	void begin();
	uint8_t transfer(uint8_t address, bool write = false, uint8_t reg = 0, uint8_t value = 0);
	uint32_t recoveries = 0;
	uint32_t uptime();
private:
	void recover();
	bool attempted = false;
	uint32_t lastRecovery = 0, previousMillis = 0, seconds = 0;
};

extern I2cBusManager dimmerBus;
extern uint8_t resetFlags;
