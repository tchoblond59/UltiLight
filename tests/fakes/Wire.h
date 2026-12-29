#pragma once
#include <Arduino.h>
struct FakeWire {
	int calls = 0, writes = 0, resets = 0;
	uint8_t result[128] = {}, address = 0;
	std::vector<int> bytes;
	void begin() {}
	void end() { ++resets; }
	void setWireTimeout(int, bool) {}
	void clearWireTimeoutFlag() {}
	bool getWireTimeoutFlag() { return false; }
	void beginTransmission(uint8_t addr) { address = addr; bytes.clear(); }
	void write(uint8_t value) { bytes.push_back(value); ++writes; }
	uint8_t endTransmission() { ++calls; return result[address]; }
}; inline FakeWire Wire;
