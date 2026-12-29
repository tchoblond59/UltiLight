#include "Dimmer.h"
#include "I2cBusManager.h"
#include <EEPROM.h>

void Dimmer::init(uint8_t i2c_address, uint8_t channel_0, int eeprom_offset, uint8_t i2c_status_child_id)
{
	m_i2c_address = i2c_address;
	m_channel_0 = channel_0;
	health = I2cHealth{};
	requested = confirmed = immediate = 0;
	m_eeprom_offset = eeprom_offset;
	m_i2c_status_child_id = i2c_status_child_id;
	m_last_i2c_status_report = 0;
	m_reportedCode = 0;
	// Stagger the first signals, then keep the two radioslots apart.
	m_lastHeartbeat = millis() - I2C_HEARTBEAT_MS + (i2c_status_child_id == CHILD_ID_DIMMER1_I2C_STATUS ? 45000UL : 135000UL);
	m_last_level_report = 0;

	for (uint8_t channel = 0; channel < CHANNELS; channel++)
	{
		m_target_value[channel] = 0;
		m_old_value[channel] = 0;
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

static char *hexField(char *out, uint32_t value, uint8_t digits)
{
	for (uint8_t i = digits; i; --i)
	{
		uint8_t digit = value & 15;
		out[i - 1] = digit < 10 ? '0' + digit : 'A' + digit - 10;
		value >>= 4;
	}
	out[digits] = 0;
	return out + digits;
}

// C_REQ/V_TEXT on the light child: echo the request ID and all four settings
// in one packet. No EEPROM or output writes.
void Dimmer::reportSnapshot(const MyMessage &request)
{
	if (request.sensor < m_channel_0 || request.sensor >= m_channel_0 + CHANNELS) return;
	const char *token = request.getString();
	if (!token || token[0] != 'R' || request.getLength() != 13) return;
	char data[22];
	data[0] = 'S';
	for (uint8_t i = 1; i <= 12; ++i)
	{
		char c = token[i];
		if (!(c >= '0' && c <= '9') && !(c >= 'A' && c <= 'F')) return;
		data[i] = c;
	}
	uint8_t channel = request.sensor - m_channel_0;
	char *p = hexField(data + 13, getDimmerDelaySeconds(channel), 2);
	p = hexField(p, m_min_light_value[channel], 2);
	p = hexField(p, m_max_light_value[channel], 2);
	hexField(p, m_enable_dimmer_delay[channel] ? 1 : 0, 2);
	MyMessage response(request.sensor, V_TEXT);
	send(response.set(data));
}

void Dimmer::reportTelemetry()
{
	static_assert(MAX_PAYLOAD_SIZE >= 23, "UltiLight telemetry needs 23 bytes");
	char data[24];
	data[0] = 'D';
	char *p = hexField(data + 1, health.errors, 8);
	p = hexField(p, health.incidents, 8);
	p = hexField(p, health.code, 2);
	hexField(p, health.age(millis()), 4);
	MyMessage msg(m_i2c_status_child_id, V_VAR1);
	send(msg.set(data));

	data[0] = 'U';
	p = hexField(data + 1, dimmerBus.uptime(), 8);
	p = hexField(p, dimmerBus.recoveries, 8);
	hexField(p, resetFlags, 2);
	msg.setType(V_VAR2);
	send(msg.set(data));

	data[0] = 'L';
	p = data + 1;
	for (uint8_t i = 0; i < CHANNELS; ++i)
		p = hexField(p, requested & (1 << i) ? m_target_value[i] : 255, 2);
	for (uint8_t i = 0; i < CHANNELS; ++i)
		p = hexField(p, confirmed & (1 << i) ? m_old_value[i] : 255, 2);
	msg.setType(V_VAR3);
	send(msg.set(data));
}

void Dimmer::reportI2cStatus(bool force, bool allowHeartbeat)
{
	const uint32_t now = millis();
	const uint32_t elapsed = now - m_last_i2c_status_report;
	if (!force && (!health.changed || elapsed < I2C_ERROR_REPORT_COOLDOWN_MS))
	{
		if (allowHeartbeat && !health.changed && elapsed >= I2C_RADIO_QUIET_MS &&
			uint32_t(now - m_lastHeartbeat) >= I2C_HEARTBEAT_MS)
		{
			// A heartbeat contains only the live bus code, never the counter.
			char data[4] = "H";
			hexField(data + 1, health.code, 2);
			MyMessage heartbeat(m_i2c_status_child_id, V_VAR4);
			send(heartbeat.set(data));
			m_lastHeartbeat = now;
		}
		return;
	}

	// Preserve a transient failure that cleared inside the cooldown, then report recovery once.
	uint8_t code = health.code;
	if (!code && !m_reportedCode && health.changed && health.recent(now))
		code = health.lastErrorCode;
	health.changed = code != health.code;
	if (!force && code == m_reportedCode) return;

	char status[24];
	if (code)
		snprintf(status, sizeof(status), "ERR c=%u e=%u", (unsigned)code, (unsigned)(uint16_t)health.errors);
	else
		snprintf(status, sizeof(status), "OK e=%u", (unsigned)(uint16_t)health.errors);

	MyMessage message(m_i2c_status_child_id, V_TEXT);
	send(message.set(status));
	m_last_i2c_status_report = now;
	m_reportedCode = code;
	reportTelemetry();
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

	m_target_value[channel] = level;
	requested |= 1 << channel;
	m_pending_level_report[channel] = false;
	// Defer all I2C traffic to update(), even when receiving during a radio wait.
	if (no_delay || !(confirmed & (1 << channel)) || level == m_old_value[channel])
		immediate |= 1 << channel;
	else
		immediate &= ~(1 << channel);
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
	if (m_target_value[channel] > 0) m_target_value[channel] = clampToChannelRange(channel, m_target_value[channel]);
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
	if (m_target_value[channel] > 0) m_target_value[channel] = clampToChannelRange(channel, m_target_value[channel]);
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
			Serial.print(health.code);
			Serial.print(F(" errors="));
			Serial.println(health.errors);
		}
	}
}

void Dimmer::update()
{
	const uint32_t now = millis();
	if (!health.ready(now)) return;
	bool pending = false;
	for (uint8_t channel = 0; channel < CHANNELS; ++channel)
	{
		const uint8_t bit = 1 << channel;
		if (!(requested & bit)) continue;
		const int16_t target = m_target_value[channel];
		int16_t next = target;
		if ((confirmed & bit) && !(immediate & bit))
		{
			if (target == m_old_value[channel]) continue;
			if (m_enable_dimmer_delay[channel] && m_delay_between_change[channel] > 0)
			{
				pending = true;
				if (uint32_t(now - m_last_change[channel]) < m_delay_between_change[channel]) continue;
				next = m_old_value[channel] + (target > m_old_value[channel] ? 1 : -1);
			}
		}
		if (!set(channel, next)) return;
		immediate &= ~bit;
		m_old_value[channel] = next;
		m_last_change[channel] = millis();
		if (next == target) m_pending_level_report[channel] = true;
	}
	if (!pending && health.probeDue(millis()))
	{
		const uint8_t result = dimmerBus.transfer(m_i2c_address);
		health.record(result, millis());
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

	if (!health.ready(millis())) return false;
	if (!writeLevel(channel, level)) return false;
	confirmed |= 1 << channel;
	return true;
}

bool Dimmer::writeLevel(uint8_t channel, int16_t level)
{
	return writeRawValue(channel, 100 - level);
}

bool Dimmer::writeRawValue(uint8_t channel, uint8_t raw_value)
{
	const uint8_t code = dimmerBus.transfer(m_i2c_address, true, BASE_CH + channel, raw_value);
	health.record(code, millis());
	return code == 0;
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

	send(status_message.set(m_old_value[channel] > 0 ? 1 : 0));
	send(percentage_message.set(m_old_value[channel]));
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
		if (m_target_value[channel] > 0) m_target_value[channel] = clampToChannelRange(channel, m_target_value[channel]);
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
