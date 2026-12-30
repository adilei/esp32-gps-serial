#pragma once

#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>

using byte = uint8_t;
constexpr uint32_t SERIAL_8N1 = 0;
constexpr double PI = 3.14159265358979323846;
constexpr double TWO_PI = 2 * PI;
inline uint32_t testNow = 0;
inline uint32_t millis() { return testNow; }
inline void yield() {}
inline double radians(double value) { return value * PI / 180; }
inline double degrees(double value) { return value * 180 / PI; }
inline double sq(double value) { return value * value; }

class HardwareSerial {
 public:
  explicit HardwareSerial(int) {}
  void begin(uint32_t, uint32_t = SERIAL_8N1, int = -1, int = -1) {
    ready = true;
  }
  explicit operator bool() const { return ready; }
  int available() const { return static_cast<int>(input.size()); }
  int read() {
    if (input.empty()) {
      return -1;
    }
    const unsigned char value = input.front();
    input.pop_front();
    return value;
  }
  void printf(const char *format, ...) {
    char buffer[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    output += buffer;
  }

  bool ready = false;
  std::deque<char> input;
  std::string output;
};

inline HardwareSerial Serial(0);
