#include "../CityFairMeterAuto/Measurement.h"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace meter;

static Reading sample(bool bounce, int special = 300) {
  Window window(wind1);
  for (int i = 0; i < Window::samples; i++) {
    window.add(i == 6 ? special : 300, bounce && i == 4 ? solar1 : wind1);
  }
  return window.result(5.15f, 10000, 10000, 250);
}

int main() {
  const Source expected[] = {noSource, solar1, solar2, noSource,
                             wind1, noSource, noSource, noSource};
  for (int mask = 0; mask < 8; ++mask)
    assert(decode(mask & 1, mask & 2, mask & 4) == expected[mask]);

  const Reading s = sample(false);
  assert(s.valid && s.source == wind1);
  assert(std::fabs(s.volts - 3.020528) < 0.00001);
  assert(std::fabs(s.milliamps - 12.082111) < 0.00001);
  assert(std::fabs(s.milliwatts - 36.494) < 0.001);
  assert(sample(true).valid && sample(true).source == noSource);
  assert(!sample(false, 1023).valid);
  assert(sample(false, 1022).valid);
  assert(sample(false, 316).volts > s.volts);

  Window w(noSource);
  assert(!w.result(5, 10000, 10000, 250).valid);
  for (int i = 0; i < Window::samples; ++i) w.add(0, noSource);
  const Reading zero = w.result(5, 10000, 10000, 250);
  assert(zero.valid && zero.source == noSource && zero.milliwatts == 0);
  assert(!w.result(5, 10000, 10000, 0).valid);
  assert(!w.result(5, 10000, 0, 250).valid);
  assert(!w.result(0, 10000, 10000, 250).valid);
  w.add(1, wind1);
  assert(!w.result(5, 10000, 10000, 250).valid);
  std::printf("PASS | Wind 1 | %.2f V | %.2f mA | %.2f mW\n",
              s.volts, s.milliamps, s.milliwatts);
}
