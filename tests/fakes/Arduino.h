#pragma once
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#define F(x) x
using __FlashStringHelper = char;
struct FakeSerial { template<class T> void print(T){} template<class T> void println(T){} }; inline FakeSerial Serial;
inline uint32_t tick = 0, us = 0;
inline uint32_t millis() { return tick; }
inline uint32_t micros() { return ++us; }
inline void wait(int) {}
inline void delayMicroseconds(int) {}
enum { SDA, SCL, LOW, INPUT_PULLUP, OUTPUT };
inline bool clockHeld = false;
inline void digitalWrite(int, int level) { assert(level == LOW); }
inline void pinMode(int, int) {}
inline bool digitalRead(int pin) { return pin != SCL || !clockHeld; }
