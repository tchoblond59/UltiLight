#pragma once
#include <Arduino.h>
enum mysensors_data_t { V_STATUS=2, V_PERCENTAGE, V_VAR1=24, V_VAR2, V_VAR3, V_VAR4, V_TEXT=47 };
constexpr int MAX_PAYLOAD_SIZE = 25;
struct MyMessage {
	uint8_t sensor, type;
	std::string data;
	MyMessage(uint8_t child, mysensors_data_t t):sensor(child),type(t){}
	void setType(uint8_t t) { type=t; }
	MyMessage &set(int v) { data=std::to_string(v); return *this; }
	MyMessage &set(const char *v) { data=v; return *this; }
	const char *getString() const { return data.c_str(); }
	uint8_t getLength() const { return data.size(); }
	int getInt() const { return std::stoi(data); }
	bool getBool() const { return getInt()!=0; }
};
inline std::vector<MyMessage> sent;
inline void send(const MyMessage &m) { assert(m.data.size()<=MAX_PAYLOAD_SIZE); sent.push_back(m); }
