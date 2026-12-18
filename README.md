# Hybrid smart city · Solar and wind meter

Which generator is powering the test load right now? A classic Arduino Nano reads three selector contacts, measures one resistor bank and sends the result to a 128 × 64 OLED and the serial port. If the selector moves during sampling, the meter drops the source label for that window.

![Example test vector. Wind 1 is selected and 300 ADC counts correspond to 3.02 V, 12.08 mA and 36.49 mW.](meter.svg)

## Try a measurement without hardware

Download the repository and open [index.html](index.html) locally. The simulator works offline. Open the selector at sample 8 to lose the source label, then clip the same sample to see the entire measurement disappear. Reset restores the example above.

A C++11 compiler is enough to run the [host checks](tests/measurement.cpp). They use the same [measurement code](CityFairMeterAuto/Measurement.h) as the sketch.

```sh
c++ -std=c++11 -Wall -Wextra -pedantic tests/measurement.cpp -o meter-test
./meter-test
```

```text
PASS | Wind 1 | 3.02 V | 12.08 mA | 36.49 mW
```

This example feeds 16 synthetic samples of 300 counts each. The test also exercises all eight contact combinations, a contact bounce, an incomplete window, clipping, zero input and invalid calibration values.

To compare the simulator with the firmware, run the following check with Node.js and a C++11 compiler. It checks all **1,024 ADC codes** against the sketch's measurement header and exercises selector and fault states.

```sh
node tests/simulator.js
```

## How it measures

The [firmware](CityFairMeterAuto/CityFairMeterAuto.ino) uses one ADC input. A separate switch contact identifies the selected branch. The firmware checks the contact before sampling and again after each 2 ms delay. A single full-scale sample invalidates the entire window. An open, ambiguous or changing selector yields an unknown source even when the load reading remains available.

| Quantity | Calculation in the example |
| --- | --- |
| Voltage across the test load | Mean ADC count × 5.15 V ÷ 1023 × 2 |
| Current through the 250 Ω resistor bank | Load voltage × 1000 ÷ 250, in mA |
| Power in the resistor bank | Load voltage × current in mA, in mW |

The current is inferred from resistance. Other branches, including the divider itself, are excluded. Power uses the square of the average voltage, so ripple can bias the estimate. The bar fills at 144 mW and the numerical value continues beyond it.

## Build for a classic Nano

The reference build uses Arduino AVR Boards 1.8.8, Adafruit SSD1306 2.5.18, Adafruit GFX 2.0.0 and Adafruit BusIO 1.17.4.

```sh
arduino-cli core install arduino:avr@1.8.8
arduino-cli lib install "Adafruit BusIO@1.17.4" "Adafruit GFX Library@2.0.0" "Adafruit SSD1306@2.5.18"
arduino-cli compile --fqbn arduino:avr:nano:cpu=atmega328old CityFairMeterAuto
```

The reference build uses **19,676 bytes of flash** and **628 bytes of static RAM**. The 1,024-byte OLED framebuffer is allocated at runtime, leaving limited stack and heap space on the 2 KB Nano. Check that the screen initializes before adding more buffers.

## Bench setup

Begin with the software test. For a physical check, power down before wiring. Use a USB-powered [classic Nano](https://docs.arduino.cc/hardware/nano/) and an isolated, current-limited 0–3 V DC test source with a common ground at the meter. Keep generators, batteries, mains and relay coils disconnected. The firmware provides no electrical protection. Keep A0 within the powered board's input range, including during startup and shutdown. Check polarity and divider voltage with a multimeter before connecting A0.

| Pin | Bench connection |
| --- | --- |
| A0 | Midpoint of two 10 kΩ resistors in series across the 250 Ω test load. The lower resistor returns to ground. |
| D8 / D9 / D10 | Separate, voltage-free contacts for Solar 1 / Solar 2 / Wind 1. Each closes to ground using [internal pull-ups](https://docs.arduino.cc/language-reference/en/variables/constants/inputOutputPullup/). |
| A4 / A5 | SDA / SCL for a 5 V logic-compatible SSD1306 I²C module. The display is optional. |

The example's 5.15 V reference belongs to one setup. Update the constants at the top of the sketch for the measured board reference and actual resistor values. Compare a steady test input against a multimeter. The host checks establish the arithmetic only.

Open a serial monitor at **115200 baud** with newline endings. Each normal row reports V, mA and mW. Send `STATUS` to see the selected source, input states, OLED acknowledgements and frame errors. The display initializes only if exactly one of `0x3C` and `0x3D` responds. With no display, use the serial output.

`LIGHT` and `OFF` hide the test-load measurements. `MEASURE` resumes the readings. These commands leave the physical power path unchanged.
