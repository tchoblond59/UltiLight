#ifndef RELAY_H
#define RELAY_H

#include <Arduino.h>

#include "MyNodeDefinition.h"
#include <core/MySensorsCore.h>

#define RELAY_ON 1
#define RELAY_OFF 0

class Relay
{
public:
	void receive(const MyMessage &message);
	void init(uint8_t pin, bool state);
	void enable();
	void disable();
	void report();

private:
	uint8_t m_pin;
	bool m_state;
};

#endif
