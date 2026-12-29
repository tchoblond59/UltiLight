#include "Relay.h"

void Relay::receive(const MyMessage &message)
{
	if (message.sensor == m_pin)
	{
		if (message.type == V_STATUS)
		{
			if (message.getBool())
			{
				enable();
			}
			else
			{
				disable();
			}
			report();
		}
	}
}

void Relay::init(uint8_t pin, bool state)
{
	m_pin = pin;
	pinMode(m_pin, OUTPUT);
	m_state = state;
	if (m_state)
	{
		enable();
	}
	else
	{
		disable();
	}
}

void Relay::enable()
{
	m_state = RELAY_ON;
	digitalWrite(m_pin, m_state);
}

void Relay::disable()
{
	m_state = RELAY_OFF;
	digitalWrite(m_pin, m_state);
}

void Relay::report()
{
	MyMessage message(m_pin, V_STATUS);
	send(message.set(m_state ? 1 : 0));
}
