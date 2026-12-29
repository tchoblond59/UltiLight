#include <Arduino.h>
#include <Wire.h>
#include "MyNodeDefinition.h"
#include "I2cBusManager.h"

I2cBusManager dimmerBus;

// A bootloader may already have cleared MCUSR. Zero means unknown.
#ifdef __AVR__
uint8_t resetFlags __attribute__((section(".noinit")));
void captureReset() __attribute__((naked, used, section(".init3")));
void captureReset()
{
	resetFlags = MCUSR;
}
#else
uint8_t resetFlags = 0;
#endif

uint32_t I2cBusManager::uptime()
{
	const uint32_t elapsed = uint32_t(millis() - previousMillis) / 1000;
	previousMillis += elapsed * 1000;
	seconds += elapsed;
	return seconds;
}

void I2cBusManager::begin()
{
	Wire.begin();
	Wire.setWireTimeout(I2C_TIMEOUT_US, true);
	Wire.clearWireTimeoutFlag();
}

uint8_t I2cBusManager::transfer(uint8_t address, bool write, uint8_t reg, uint8_t value)
{
	Wire.clearWireTimeoutFlag();
	Wire.beginTransmission(address);
	if (write)
	{
		Wire.write(reg);
		Wire.write(value);
	}
	uint8_t code = Wire.endTransmission();
	if (Wire.getWireTimeoutFlag()) code = 5;
	if (code == 5) recover();
	return code;
}

static void low(uint8_t pin)
{
	digitalWrite(pin, LOW);
	pinMode(pin, OUTPUT);
	delayMicroseconds(5);
}

static bool releaseClock()
{
	pinMode(SCL, INPUT_PULLUP);
	const uint32_t start = micros();
	while (!digitalRead(SCL))
		if (uint32_t(micros() - start) >= 1000) return false;
	delayMicroseconds(5);
	return true;
}

void I2cBusManager::recover()
{
	const uint32_t now = millis();
	if (attempted && uint32_t(now - lastRecovery) < I2C_RECOVERY_COOLDOWN_MS) return;
	attempted = true;
	lastRecovery = now;
	Wire.end();
	pinMode(SDA, INPUT_PULLUP);
	bool clock = releaseClock();
	for (uint8_t n = 0; clock && n < 9 && !digitalRead(SDA); ++n)
	{
		low(SCL);
		clock = releaseClock();
	}
	if (clock && digitalRead(SDA))
	{
		// STOP. Never drive either line high against a device holding it low.
		low(SCL);
		low(SDA);
		clock = releaseClock();
		pinMode(SDA, INPUT_PULLUP);
		delayMicroseconds(5);
		if (clock && digitalRead(SDA) && digitalRead(SCL)) ++recoveries;
	}
	begin();
}
