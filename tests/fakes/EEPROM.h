#pragma once
inline struct {
	template<class T> void get(int, T &config) { config = {}; }
	template<class T> void put(int, T&) {}
	void update(int, int) {}
} EEPROM;
