#pragma once

#include <stdint.h>

namespace meter {

enum Source : uint8_t { noSource, solar1, solar2, wind1 };

inline Source decode(bool roof, bool tracker, bool turbine) {
  if (roof + tracker + turbine != 1) return noSource;
  return roof ? solar1 : (tracker ? solar2 : wind1);
}

// A 16-sample window can be electrically valid even if the source label is unknown.
struct Reading {
  bool valid;
  Source source;
  float volts, milliamps, milliwatts;
};

class Window {
 public:
  static constexpr uint8_t samples = 16;

  explicit Window(Source initial) : source(initial), sum(0), count(0), clipped(false) {}

  void add(uint16_t raw, Source contact) {
    if (contact != source) source = noSource;
    if (raw >= 1023 || count >= samples) {
      clipped = true;
      return;
    }
    sum += raw;
    ++count;
  }

  Reading result(float reference, float upper, float lower, float load) const {
    if (clipped || count != samples || !(reference > 0 && upper > 0 && lower > 0 && load > 0))
      return {false, source, 0, 0, 0};
    const float pinVolts = (float(sum) / samples) * reference / 1023.0f;
    const float volts = pinVolts * (upper + lower) / lower;
    const float milliamps = 1000.0f * volts / load;
    return {true, source, volts, milliamps, volts * milliamps};
  }

 private:
  Source source;
  uint32_t sum;
  uint8_t count;
  bool clipped;
};
}  // namespace meter
