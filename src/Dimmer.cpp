#include "Dimmer.h"
#include <EEPROM.h>

void Dimmer::init(uint8_t i2c_address, uint8_t channel_0, int eeprom_offset, uint8_t i2c_status_child_id)
{
	m_i2c_address = i2c_address;
	m_channel_0 = channel_0;
	m_i2c_error_count = 0;
	m_last_i2c_recovery = 0;
	m_eeprom_offset = eeprom_offset;
	m_i2c_status_child_id = i2c_status_child_id;
	m_last_i2c_error_code = 0;
	m_last_i2c_error = 0;
	m_last_i2c_status_report = 0;
	m_i2c_backoff_until = 0;
	m_last_level_report = 0;

	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		m_target_value[channel] = 100;
		m_last_reported_target[channel] = -1;
		m_old_value[channel] = 100;
		m_pending_level_report[channel] = false;
		m_delay_between_change[channel] = DIMMER_DELAY / 100;
		m_last_change[channel] = millis();
		m_min_light_value[channel] = 0;
		m_max_light_value[channel] = 100;
		m_enable_dimmer_delay[channel] = true;
	}

	loadConfig();
}

void Dimmer::handleMsg(const MyMessage &message)
{
	if (message.sensor >= m_channel_0 && message.sensor < m_channel_0 + CHANNELS)
	{
		uint8_t channel = message.sensor - m_channel_0;
		if (message.type == V_PERCENTAGE)
		{
			setLevel(channel, message.getInt());
		}
		else if (message.type == V_STATUS)
		{
			if (message.getBool())
			{
				setLevel(channel, 100);
			}
			else
			{
				setLevel(channel, 0, false, true);
			}
		}
		else if (message.type == V_VAR1)
		{
			setDimmerDelay(channel, message.getInt());
		}
		else if (message.type == V_VAR2)
		{
			setMinValue(channel, message.getInt());
		}
		else if (message.type == V_VAR3)
		{
			setMaxValue(channel, message.getInt());
		}
		else if (message.type == V_VAR4)
		{
			if (message.getBool())
			{
				enableDimmerTime(channel);
			}
			else
			{
				disableDimmerTime(channel);
			}
		}
	}
}

bool Dimmer::handleConfigMsg(const MyMessage &message, uint8_t config_channel_0)
{
	const uint8_t config_count = CHANNELS * DIMMER_CONFIG_VALUES;
	if (message.sensor < config_channel_0 || message.sensor >= config_channel_0 + config_count)
	{
		return false;
	}

	const uint8_t offset = message.sensor - config_channel_0;
	const uint8_t channel = offset / DIMMER_CONFIG_VALUES;
	const uint8_t config_index = offset % DIMMER_CONFIG_VALUES;
	const uint8_t expected_type = V_VAR1 + config_index;

	if (message.type != expected_type)
	{
		return true;
	}

	if (expected_type == V_VAR1)
	{
		setDimmerDelay(channel, message.getInt());
	}
	else if (expected_type == V_VAR2)
	{
		setMinValue(channel, message.getInt());
	}
	else if (expected_type == V_VAR3)
	{
		setMaxValue(channel, message.getInt());
	}
	else if (expected_type == V_VAR4)
	{
		if (message.getBool())
		{
			enableDimmerTime(channel);
		}
		else
		{
			disableDimmerTime(channel);
		}
	}
	else
	{
		return true;
	}

	sendConfigValue(message.sensor, channel, expected_type);
	return true;
}

void Dimmer::reportConfig(uint8_t config_channel_0)
{
	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		const uint8_t child_id = config_channel_0 + (channel * DIMMER_CONFIG_VALUES);
		sendConfigValue(child_id, channel, V_VAR1);
		wait(20);
		sendConfigValue(child_id + 1, channel, V_VAR2);
		wait(20);
		sendConfigValue(child_id + 2, channel, V_VAR3);
		wait(20);
		sendConfigValue(child_id + 3, channel, V_VAR4);
		wait(20);
	}
}

void Dimmer::reportI2cStatus(bool force)
{
	const unsigned long now = millis();
	if (!force && now - m_last_i2c_status_report < I2C_STATUS_REPORT_INTERVAL_MS)
	{
		return;
	}

	char status[24];
	if (m_last_i2c_error != 0 && now - m_last_i2c_error < I2C_STATUS_REPORT_INTERVAL_MS)
	{
		snprintf(status, sizeof(status), "ERR c=%u e=%u", m_last_i2c_error_code, m_i2c_error_count);
	}
	else
	{
		snprintf(status, sizeof(status), "OK e=%u", m_i2c_error_count);
	}

	MyMessage message(m_i2c_status_child_id, V_TEXT);
	send(message.set(status));
	m_last_i2c_status_report = now;
}

void Dimmer::reportLevels()
{
	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		sendLevelValue(channel);
		wait(50);
	}
}

void Dimmer::reportPendingLevels(unsigned long min_interval_ms)
{
	if (millis() - m_last_level_report < min_interval_ms)
	{
		return;
	}

	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		if (m_pending_level_report[channel])
		{
			sendLevelValue(channel);
			m_last_level_report = millis();
			return;
		}
	}
}

void Dimmer::setLevel(uint8_t channel, int16_t level, bool no_delay, bool allow_off)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	if (allow_off && level <= 0)
	{
		level = 0;
	}
	else
	{
		level = clampToChannelRange(channel, level);
	}

	if (no_delay)
	{
		if (set(channel, level))
		{
			m_old_value[channel] = level;
		}
	}
	else
	{
		m_target_value[channel] = level;
	}

	if (m_last_reported_target[channel] != m_target_value[channel])
	{
		m_pending_level_report[channel] = true;
	}
}

void Dimmer::enableDimmerTime(uint8_t channel)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	m_enable_dimmer_delay[channel] = true;
	saveConfigValue(channel, V_VAR4);
}

void Dimmer::disableDimmerTime(uint8_t channel)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	m_enable_dimmer_delay[channel] = false;
	saveConfigValue(channel, V_VAR4);
}

void Dimmer::setMinValue(uint8_t channel, int16_t value)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	value = clampPercent(value);
	m_min_light_value[channel] = value;
	if (m_max_light_value[channel] < value)
	{
		m_max_light_value[channel] = value;
		saveConfigValue(channel, V_VAR3);
	}
	m_target_value[channel] = clampToChannelRange(channel, m_target_value[channel]);
	saveConfigValue(channel, V_VAR2);
}

void Dimmer::setMaxValue(uint8_t channel, int16_t value)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	value = clampPercent(value);
	m_max_light_value[channel] = value;
	if (m_min_light_value[channel] > value)
	{
		m_min_light_value[channel] = value;
		saveConfigValue(channel, V_VAR2);
	}
	m_target_value[channel] = clampToChannelRange(channel, m_target_value[channel]);
	saveConfigValue(channel, V_VAR3);
}

void Dimmer::setDimmerDelay(uint8_t channel, int16_t seconds)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	if (seconds < 0)
	{
		seconds = 0;
	}
	if (seconds > 255)
	{
		seconds = 255;
	}
	m_delay_between_change[channel] = static_cast<unsigned long>(seconds) * 10UL;
	saveConfigValue(channel, V_VAR1);
}

void Dimmer::forceAllChannels(uint8_t level)
{
	level = clampPercent(level);
	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		m_target_value[channel] = level;
		if (set(channel, level))
		{
			m_old_value[channel] = level;
			m_last_change[channel] = millis();
		}
	}
}

void Dimmer::debugForceAllChannels(uint8_t level, const __FlashStringHelper *name)
{
	level = clampPercent(level);
	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		const uint8_t raw_value = 100 - level;
		m_target_value[channel] = level;
		Serial.print(F("DEBUG: "));
		Serial.print(name);
		Serial.print(F(" CH"));
		Serial.print(channel + 1);
		Serial.print(F(" level="));
		Serial.print(level);
		Serial.print(F("% raw="));
		Serial.print(raw_value);
		Serial.print(F(": "));
		if (set(channel, level))
		{
			m_old_value[channel] = level;
			m_last_change[channel] = millis();
			Serial.println(F("I2C OK"));
		}
		else
		{
			Serial.print(F("I2C FAIL code="));
			Serial.print(m_last_i2c_error_code);
			Serial.print(F(" errors="));
			Serial.println(m_i2c_error_count);
		}
	}
}

void Dimmer::update()
{
	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		if (m_target_value[channel] != m_old_value[channel])
		{
			if (m_enable_dimmer_delay[channel] && m_delay_between_change[channel] > 0)
			{
				if (millis() - m_last_change[channel] >= m_delay_between_change[channel])
				{
					int16_t next_value = m_old_value[channel];
					if (m_target_value[channel] > next_value)
					{
						next_value++;
					}
					else
					{
						next_value--;
					}

					if (set(channel, next_value))
					{
						m_old_value[channel] = next_value;
						m_last_change[channel] = millis();
					}
				}
			}
			else
			{
				if (set(channel, m_target_value[channel]))
				{
					m_old_value[channel] = m_target_value[channel];
					m_last_change[channel] = millis();
				}
			}
		}
	}
}

bool Dimmer::isValidChannel(uint8_t channel) const
{
	return channel < CHANNELS;
}

int16_t Dimmer::clampPercent(int16_t value) const
{
	if (value < 0)
	{
		return 0;
	}
	if (value > 100)
	{
		return 100;
	}
	return value;
}

int16_t Dimmer::clampToChannelRange(uint8_t channel, int16_t value) const
{
	value = clampPercent(value);
	if (value < m_min_light_value[channel])
	{
		return m_min_light_value[channel];
	}
	if (value > m_max_light_value[channel])
	{
		return m_max_light_value[channel];
	}
	return value;
}

bool Dimmer::set(uint8_t channel, int16_t level)
{
	level = clampPercent(level);

	if (millis() < m_i2c_backoff_until)
	{
		return false;
	}

	for (uint8_t attempt = 0; attempt <= I2C_WRITE_RETRIES; attempt++)
	{
		if (writeLevel(channel, level))
		{
			return true;
		}

		if (m_last_i2c_error_code == 2)
		{
			m_i2c_backoff_until = millis() + I2C_NACK_BACKOFF_MS;
			break;
		}

		delay(2);
	}

	return false;
}

bool Dimmer::writeLevel(uint8_t channel, int16_t level)
{
	return writeRawValue(channel, 100 - level);
}

bool Dimmer::writeRawValue(uint8_t channel, uint8_t raw_value)
{
	Wire.beginTransmission(m_i2c_address);
	Wire.write(BASE_CH + channel);
	Wire.write(raw_value);
	const uint8_t error_code = Wire.endTransmission();

	if (error_code == 0)
	{
		return true;
	}

	handleI2cError(error_code);
	return false;
}

void Dimmer::handleI2cError(uint8_t error_code)
{
	m_i2c_error_count++;
	m_last_i2c_error_code = error_code;
	m_last_i2c_error = millis();

#ifdef MY_DEBUG_SKETCH
	Serial.print(F("I2C error addr=0x"));
	Serial.print(m_i2c_address, HEX);
	Serial.print(F(" code="));
	Serial.println(error_code);
#endif

	if (millis() - m_last_i2c_status_report >= I2C_ERROR_REPORT_COOLDOWN_MS)
	{
		reportI2cStatus(true);
	}

	if (Wire.getWireTimeoutFlag() || error_code == 5)
	{
		Wire.clearWireTimeoutFlag();
		recoverI2cBus();
	}
}

void Dimmer::recoverI2cBus()
{
	const unsigned long now = millis();
	if (now - m_last_i2c_recovery < I2C_RECOVERY_COOLDOWN_MS)
	{
		return;
	}
	m_last_i2c_recovery = now;

#ifdef MY_DEBUG_SKETCH
	Serial.println(F("Recovering I2C bus"));
#endif

	pinMode(SDA, INPUT_PULLUP);
	pinMode(SCL, OUTPUT);
	digitalWrite(SCL, HIGH);
	delayMicroseconds(5);

	for (uint8_t pulse = 0; pulse < 9 && digitalRead(SDA) == LOW; pulse++)
	{
		digitalWrite(SCL, LOW);
		delayMicroseconds(5);
		digitalWrite(SCL, HIGH);
		delayMicroseconds(5);
	}

	Wire.begin();
	Wire.setWireTimeout(I2C_TIMEOUT_US, true);
}

void Dimmer::sendConfigValue(uint8_t child_id, uint8_t channel, uint8_t type)
{
	MyMessage message(child_id, static_cast<mysensors_data_t>(type));

	if (type == V_VAR1)
	{
		send(message.set(getDimmerDelaySeconds(channel)));
	}
	else if (type == V_VAR2)
	{
		send(message.set(m_min_light_value[channel]));
	}
	else if (type == V_VAR3)
	{
		send(message.set(m_max_light_value[channel]));
	}
	else if (type == V_VAR4)
	{
		send(message.set(m_enable_dimmer_delay[channel] ? 1 : 0));
	}
}

void Dimmer::sendLevelValue(uint8_t channel)
{
	MyMessage status_message(m_channel_0 + channel, V_STATUS);
	MyMessage percentage_message(m_channel_0 + channel, V_PERCENTAGE);

	send(status_message.set(m_target_value[channel] > 0 ? 1 : 0));
	send(percentage_message.set(m_target_value[channel]));
	m_last_reported_target[channel] = m_target_value[channel];
	m_pending_level_report[channel] = false;
}

uint16_t Dimmer::getDimmerDelaySeconds(uint8_t channel) const
{
	return static_cast<uint16_t>(m_delay_between_change[channel] / 10UL);
}

void Dimmer::loadConfig()
{
	DimmerStoredConfig config;
	EEPROM.get(m_eeprom_offset, config);

	if (config.magic != DIMMER_EEPROM_MAGIC || config.version != DIMMER_EEPROM_VERSION)
	{
		config.magic = DIMMER_EEPROM_MAGIC;
		config.version = DIMMER_EEPROM_VERSION;
		for (uint8_t channel = 0; channel < CHANNELS; channel++)
		{
			config.delay_seconds[channel] = getDimmerDelaySeconds(channel);
			config.min_value[channel] = m_min_light_value[channel];
			config.max_value[channel] = m_max_light_value[channel];
			config.delay_enabled[channel] = m_enable_dimmer_delay[channel] ? 1 : 0;
		}
		EEPROM.put(m_eeprom_offset, config);
		return;
	}

	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		m_min_light_value[channel] = clampPercent(config.min_value[channel]);
		m_max_light_value[channel] = clampPercent(config.max_value[channel]);
		if (m_min_light_value[channel] > m_max_light_value[channel])
		{
			m_min_light_value[channel] = m_max_light_value[channel];
		}

		m_delay_between_change[channel] = static_cast<unsigned long>(config.delay_seconds[channel]) * 10UL;
		m_enable_dimmer_delay[channel] = config.delay_enabled[channel] != 0;
		m_target_value[channel] = clampToChannelRange(channel, m_target_value[channel]);
		m_old_value[channel] = clampToChannelRange(channel, m_old_value[channel]);
	}
}

void Dimmer::saveConfigValue(uint8_t channel, uint8_t type)
{
	if (!isValidChannel(channel))
	{
		return;
	}

	if (type == V_VAR1)
	{
		EEPROM.update(m_eeprom_offset + 3 + channel, clampConfigByte(getDimmerDelaySeconds(channel)));
	}
	else if (type == V_VAR2)
	{
		EEPROM.update(m_eeprom_offset + 3 + CHANNELS + channel, clampConfigByte(m_min_light_value[channel]));
	}
	else if (type == V_VAR3)
	{
		EEPROM.update(m_eeprom_offset + 3 + (CHANNELS * 2) + channel, clampConfigByte(m_max_light_value[channel]));
	}
	else if (type == V_VAR4)
	{
		EEPROM.update(m_eeprom_offset + 3 + (CHANNELS * 3) + channel, m_enable_dimmer_delay[channel] ? 1 : 0);
	}
}

uint8_t Dimmer::clampConfigByte(int16_t value) const
{
	if (value < 0)
	{
		return 0;
	}
	if (value > 255)
	{
		return 255;
	}
	return static_cast<uint8_t>(value);
}
