#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>

#include "MyNodeDefinition.h"
#include <MySensors.h>

#include "Dimmer.h"
#include "I2cBusManager.h"
#include "Relay.h"

static uint32_t lastCommand = 0;
Dimmer dimmer1;
Dimmer dimmer2;
Relay array_relay[RELAY_COUNT];

void initI2cAndDimmers()
{
	dimmerBus.begin();

	dimmer1.init(0x3E, CHILD_ID_DIMMER1, DIMMER1_EEPROM_OFFSET, CHILD_ID_DIMMER1_I2C_STATUS);
	dimmer2.init(0x3F, CHILD_ID_DIMMER2, DIMMER2_EEPROM_OFFSET, CHILD_ID_DIMMER2_I2C_STATUS);
}

#ifdef DEBUG_FORCE_DIMMERS_FULL_ON_BOOT
void before()
{
	Serial.begin(MY_BAUD_RATE);
	initI2cAndDimmers();

	Serial.println(F("DEBUG: forcing all dimmer channels to 50% before MySensors init"));
	dimmer1.debugForceAllChannels(50, F("Dimmer 1"));
	dimmer2.debugForceAllChannels(50, F("Dimmer 2"));
	Serial.println(F("DEBUG: send any serial character to continue MySensors startup"));

	while (Serial.available() == 0)
	{
	}

	while (Serial.available() > 0)
	{
		Serial.read();
	}
	Serial.println(F("DEBUG: continuing startup"));
}
#endif

void presentDimmerController(uint8_t first_child_id, const char *name_prefix)
{
	for (uint8_t channel = 0; channel < DIMMER_CHANNELS; channel++)
	{
		char description[24];
		snprintf(description, sizeof(description), "%s CH%u", name_prefix, channel + 1);
		present(first_child_id + channel, S_DIMMER, description);
		wait(50);
	}
}

void presentDimmerConfig(uint8_t first_child_id, const char *name_prefix)
{
	const char *config_names[DIMMER_CONFIG_VALUES] = {"Fade", "Min", "Max", "Fade enabled"};

	for (uint8_t channel = 0; channel < DIMMER_CHANNELS; channel++)
	{
		for (uint8_t config = 0; config < DIMMER_CONFIG_VALUES; config++)
		{
			char description[32];
			snprintf(description, sizeof(description), "%s CH%u %s", name_prefix, channel + 1, config_names[config]);
			present(first_child_id + (channel * DIMMER_CONFIG_VALUES) + config, S_CUSTOM, description);
			wait(75);
		}
	}
}

void presentation()
{
	sendSketchInfo(NODE_NAME, RELEASE);

	presentDimmerController(CHILD_ID_DIMMER1, "Dimmer 1");
	presentDimmerController(CHILD_ID_DIMMER2, "Dimmer 2");
	presentDimmerConfig(CHILD_ID_DIMMER1_CONFIG, "Dimmer 1");
	presentDimmerConfig(CHILD_ID_DIMMER2_CONFIG, "Dimmer 2");
	present(CHILD_ID_DIMMER1_I2C_STATUS, S_INFO, "Dimmer 1 I2C");
	wait(50);
	present(CHILD_ID_DIMMER2_I2C_STATUS, S_INFO, "Dimmer 2 I2C");
	wait(50);

	for (uint8_t relay = 0; relay < RELAY_COUNT; relay++)
	{
		const uint8_t relay_pin = RELAY_FIRST_PIN + relay;
		char description[16];
		snprintf(description, sizeof(description), "Relay %u", relay + 1);
		present(relay_pin, S_BINARY, description);
		wait(50);
	}
}

void setup()
{
	Serial.begin(MY_BAUD_RATE);
#ifndef DEBUG_FORCE_DIMMERS_FULL_ON_BOOT
	initI2cAndDimmers();
#endif

	pinMode(LED_BUILTIN, OUTPUT);

	for (size_t i = 0; i < RELAY_COUNT; i++)
	{
		Relay my_relay;
		my_relay.init(RELAY_FIRST_PIN + i, RELAY_OFF);
		array_relay[i] = my_relay;
	}

	Serial.println("Running");
	Serial.println(A0);
}

void loop()
{
	static bool initial_values_sent = false;
	static unsigned long last_battery_report = 0;
	static unsigned long last = 0;
	if (millis() - last > 500)
	{
		digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
		last = millis();
	}

	if (!initial_values_sent)
	{
		dimmer1.update();
		dimmer2.update();
		dimmer1.reportConfig(CHILD_ID_DIMMER1_CONFIG);
		dimmer2.reportConfig(CHILD_ID_DIMMER2_CONFIG);
		dimmer1.reportI2cStatus(true);
		dimmer2.reportI2cStatus(true);
		for (size_t i = 0; i < RELAY_COUNT; i++)
		{
			array_relay[i].report();
			wait(50);
		}
		sendBatteryLevel(MAINS_POWERED_BATTERY_LEVEL);
		last_battery_report = millis();
		initial_values_sent = true;
	}
	else
	{
		const bool quiet = uint32_t(millis() - lastCommand) >= I2C_RADIO_QUIET_MS;
		dimmer1.reportI2cStatus(false, quiet);
		dimmer2.reportI2cStatus(false, quiet);
		if (millis() - last_battery_report >= BATTERY_REPORT_INTERVAL_MS)
		{
			sendBatteryLevel(MAINS_POWERED_BATTERY_LEVEL);
			last_battery_report = millis();
		}
	}

	dimmer1.update();
	dimmer1.reportPendingLevels(75);
	wait(10);
	dimmer2.update();
	dimmer2.reportPendingLevels(75);
	wait(10);
}

void receive(const MyMessage &message)
{
	if (message.isEcho()) return;
	lastCommand = millis();
	if (message.getCommand() == C_REQ && message.type == V_TEXT)
	{
		dimmer1.reportSnapshot(message);
		dimmer2.reportSnapshot(message);
		return;
	}
	if (message.getCommand() != C_SET) return;
	if (dimmer1.handleConfigMsg(message, CHILD_ID_DIMMER1_CONFIG))
	{
		return;
	}
	if (dimmer2.handleConfigMsg(message, CHILD_ID_DIMMER2_CONFIG))
	{
		return;
	}

	dimmer1.handleMsg(message);
	dimmer2.handleMsg(message);

	for (size_t i = 0; i < RELAY_COUNT; i++)
	{
		array_relay[i].receive(message);
	}
}
