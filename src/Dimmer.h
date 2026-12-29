#ifndef DIMMER_H
#define DIMMER_H

#include <Arduino.h>
#include <Wire.h>

#include "MyNodeDefinition.h"
#include <core/MySensorsCore.h>

#define BASE_CH 0x80
#define CHANNELS DIMMER_CHANNELS
#define DIMMER_DELAY 3000
#define DIMMER_EEPROM_CHANNEL_SIZE 4

struct DimmerStoredConfig
{
	uint16_t magic;
	uint8_t version;
	uint8_t delay_seconds[CHANNELS];
	uint8_t min_value[CHANNELS];
	uint8_t max_value[CHANNELS];
	uint8_t delay_enabled[CHANNELS];
};

class Dimmer
{
public:
	void init(uint8_t i2c_address, uint8_t channel_0, int eeprom_offset, uint8_t i2c_status_child_id);
	void handleMsg(const MyMessage &message);
	bool handleConfigMsg(const MyMessage &message, uint8_t config_channel_0);
	void reportConfig(uint8_t config_channel_0);
	void reportI2cStatus(bool force = false);
	void reportLevels();
	void reportPendingLevels(unsigned long min_interval_ms);
	void setLevel(uint8_t channel, int16_t level, bool no_delay = false, bool allow_off = false);
	void enableDimmerTime(uint8_t channel);
	void disableDimmerTime(uint8_t channel);
	void setMinValue(uint8_t channel, int16_t value);
	void setMaxValue(uint8_t channel, int16_t value);
	void setDimmerDelay(uint8_t channel, int16_t seconds);
	void forceAllChannels(uint8_t level);
	void debugForceAllChannels(uint8_t level, const __FlashStringHelper *name);
	void update();

private:
	bool isValidChannel(uint8_t channel) const;
	int16_t clampPercent(int16_t value) const;
	int16_t clampToChannelRange(uint8_t channel, int16_t value) const;
	bool set(uint8_t channel, int16_t level);
	bool writeLevel(uint8_t channel, int16_t level);
	bool writeRawValue(uint8_t channel, uint8_t raw_value);
	void handleI2cError(uint8_t error_code);
	void recoverI2cBus();
	void sendConfigValue(uint8_t child_id, uint8_t channel, uint8_t type);
	void sendLevelValue(uint8_t channel);
	uint16_t getDimmerDelaySeconds(uint8_t channel) const;
	void loadConfig();
	void saveConfigValue(uint8_t channel, uint8_t type);
	uint8_t clampConfigByte(int16_t value) const;

	unsigned long m_delay_between_change[CHANNELS];
	unsigned long m_last_change[CHANNELS];
	int16_t m_target_value[CHANNELS];
	int16_t m_last_reported_target[CHANNELS];
	int16_t m_old_value[CHANNELS];
	int16_t m_min_light_value[CHANNELS];
	int16_t m_max_light_value[CHANNELS];
	bool m_enable_dimmer_delay[CHANNELS];
	bool m_pending_level_report[CHANNELS];
	uint8_t m_i2c_address;
	uint8_t m_channel_0;
	uint16_t m_i2c_error_count;
	unsigned long m_last_i2c_recovery;
	int m_eeprom_offset;
	uint8_t m_i2c_status_child_id;
	uint8_t m_last_i2c_error_code;
	unsigned long m_last_i2c_error;
	unsigned long m_last_i2c_status_report;
	unsigned long m_i2c_backoff_until;
	unsigned long m_last_level_report;
};

#endif
