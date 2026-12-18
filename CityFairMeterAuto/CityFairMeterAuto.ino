#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ctype.h>
#include <string.h>
#include "Measurement.h"

using namespace meter;

// Classic Nano: A0 = midpoint of the selected 250-ohm test load divider.
// A4/A5 = OLED SDA/SCL. Relay pins are unused.
// Keep relay coil power disconnected for this test.
const float referenceVolts = 5.15;
const float upperOhms = 10000.0;
const float lowerOhms = 10000.0;
const float loadOhms = 250.0;
const float barMaxMilliwatts = 144.0;
const uint8_t screenHeight = 64;
Adafruit_SSD1306 display(128, screenHeight, &Wire, -1);

enum class MeterMode : uint8_t { Unknown, Measure, Light };
// A0 is installed on this resistor bank. Its branch voltage/current are measurable
// even when the switch sends generator power elsewhere; LED current is separate.
MeterMode mode = MeterMode::Measure;
Reading reading = {};
// Selector feedback: N-COM to Nano GND, N1/N2/N3 to D8/D9/D10. N4 is unused.
// A0 measures the load side of the Wind 1 blocking diode, via the existing divider.
const uint8_t solar1Contact = 8;
const uint8_t solar2Contact = 9;
const uint8_t wind1Contact = 10;


meter::Source readSelector() {
  const bool roof = digitalRead(solar1Contact) == LOW;
  const bool tracker = digitalRead(solar2Contact) == LOW;
  const bool turbine = digitalRead(wind1Contact) == LOW;
  return meter::decode(roof, tracker, turbine);
}

void printSelected(Print &out) {
  switch (reading.source) {
    case solar1: out.print(F("Solar 1")); break;
    case solar2: out.print(F("Solar 2")); break;
    case wind1:  out.print(F("Wind 1")); break;
    default:     out.print(F("N/A")); break;
  }
}
uint8_t oledAddress;
bool ack3C, ack3D, displayReady;
uint32_t lastProbe;
uint32_t framesSent, frameErrors;
char command[20];
uint8_t commandLength;
bool commandOverflow;

bool acknowledge(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

void checkDisplay() {
  lastProbe = millis();
  Wire.clearWireTimeoutFlag();
  ack3C = acknowledge(0x3C);
  ack3D = acknowledge(0x3D);
  uint8_t address = ack3C == ack3D ? 0 : (ack3C ? 0x3C : 0x3D);
  if (!address || Wire.getWireTimeoutFlag()) {
    displayReady = false;
    oledAddress = 0;
    return;
  }
  if (displayReady && address == oledAddress) return;
  oledAddress = address;
  displayReady = display.begin(SSD1306_SWITCHCAPVCC, address, false, false);
  if (displayReady) {
    Wire.beginTransmission(address);
    Wire.write(0x00); // SSD1306 command stream
    Wire.write(0xE3); // NOP: verify a command transaction after initialization.
    displayReady = Wire.endTransmission() == 0;
  }
  if (Wire.getWireTimeoutFlag()) displayReady = false;
  if (displayReady) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
  }
}

void sampleMeter() {
  if (mode != MeterMode::Measure) {
    reading = {false, readSelector(), 0, 0, 0};
    return;
  }
  Window window(readSelector());
  for (uint8_t i = 0; i < Window::samples; ++i) {
    const uint16_t raw = analogRead(A0);
    delay(2);
    window.add(raw, readSelector());
  }
  reading = window.result(referenceVolts, upperOhms, lowerOhms, loadOhms);
}

void printReading(Print &out, bool valid, float value, uint8_t digits) {
  if (valid) out.print(value, digits);
  else out.print(F("N/A"));
}

void printSourceVolts(Print &out, uint8_t source) {
  printReading(out, reading.valid && reading.source == source, reading.volts, 2);
}

void status() {
  Serial.print(F("OLED 0x3C ACK=")); Serial.print(ack3C);
  Serial.print(F(" 0x3D ACK=")); Serial.print(ack3D);
  Serial.print(F(" init="));
  if (displayReady) { Serial.print(F("OK 0x")); Serial.print(oledAddress, HEX); }
  else Serial.print(F("N/A"));
  Serial.print(F(" height=")); Serial.print(screenHeight);
  Serial.print(F(" frames=")); Serial.print(framesSent);
  Serial.print(F(" frame_errors=")); Serial.println(frameErrors);
  Serial.print(F("SOLAR1_V=")); printSourceVolts(Serial, solar1);
  Serial.print(F(" SOLAR2_V=")); printSourceVolts(Serial, solar2);
  Serial.print(F(" WIND1_V=")); printSourceVolts(Serial, wind1);
  Serial.print(F(" LOAD_mA="));
  printReading(Serial, reading.valid, reading.milliamps, 2);
  Serial.print(F(" SELECTED="));
  printSelected(Serial);
  Serial.print(F(" D8=")); Serial.print(digitalRead(solar1Contact) == LOW ? F("LOW") : F("HIGH"));
  Serial.print(F(" D9=")); Serial.print(digitalRead(solar2Contact) == LOW ? F("LOW") : F("HIGH"));
  Serial.print(F(" D10=")); Serial.println(digitalRead(wind1Contact) == LOW ? F("LOW") : F("HIGH"));
  Serial.println(F("Relay pins undriven. Keep coils disconnected."));
}

void runCommand() {
  if (!strcmp(command, "STATUS")) checkDisplay();
  else if (!strcmp(command, "MEASURE")) mode = MeterMode::Measure;
  else if (!strcmp(command, "LIGHT")) mode = MeterMode::Light;
  else if (!strcmp(command, "OFF")) mode = MeterMode::Unknown;
  else {
    Serial.println(F("Commands: STATUS, MEASURE, LIGHT, OFF (with newline)"));
    return;
  }
  sampleMeter();
  status();
}

void readCommands() {
  while (Serial.available()) {
    char ch = char(Serial.read());
    if (ch == '\n' || ch == '\r') {
      if (commandOverflow) Serial.println(F("Command too long"));
      else if (commandLength) {
        command[commandLength] = '\0';
        runCommand();
      }
      commandLength = 0;
      commandOverflow = false;
    } else if (commandLength < sizeof(command) - 1) {
      command[commandLength++] = toupper(static_cast<unsigned char>(ch));
    } else {
      commandOverflow = true;
    }
  }
}

void drawDashboard() {
  display.setCursor(0,0); display.print(F("Solar 1 V  "));
  printSourceVolts(display, solar1);
  display.setCursor(0,8); display.print(F("Solar 2 V  "));
  printSourceVolts(display, solar2);
  display.setCursor(0,16); display.print(F("Wind 1 V   "));
  printSourceVolts(display, wind1);
  display.setCursor(0,32);
  display.print(mode == MeterMode::Measure ? F("Test load ") : F("Load "));
  printReading(display, reading.valid, reading.milliamps, 2);
  if (mode == MeterMode::Measure) display.print(F(" mA"));
  display.setCursor(0,40);
  display.print(F("Selected   "));
  printSelected(display);
  display.setCursor(0,48);
  if (reading.valid) {
    display.print(reading.volts,2); display.print(F(" V   ")); display.print(reading.milliwatts,2); display.print(F(" mW"));
    display.drawRect(0,57,128,7,SSD1306_WHITE);
    int width = round(126.0 * reading.milliwatts / barMaxMilliwatts);
    width = constrain(width,0,126);
    if (width > 0) display.fillRect(1,58,width,5,SSD1306_WHITE);
  } else {
    display.print(mode == MeterMode::Measure ? F("Check A0 / clipping") : F("Readout paused"));
    display.setCursor(0,56);
    display.print(F("No relay control"));
  }
}

void setup() {
  pinMode(solar1Contact, INPUT_PULLUP);
  pinMode(solar2Contact, INPUT_PULLUP);
  pinMode(wind1Contact, INPUT_PULLUP);
  Serial.begin(115200);
  Wire.begin();
  Wire.setWireTimeout(25000, true);
  checkDisplay();
  sampleMeter();
  status();
  Serial.println(F("Use physical MEASURE for live volts. 1=Solar 1, 2=Solar 2, 3=Wind 1, 4=unused."));
  Serial.println(F("LIGHT or OFF masks the A0 test-load readings. V, mA, mW:"));
}

void loop() {
  readCommands();
  if (millis() - lastProbe >= 2000) checkDisplay();
  sampleMeter();
  const bool valid = reading.valid;
  printReading(Serial, valid, reading.volts, 2); Serial.print(F(", "));
  printReading(Serial, valid, reading.milliamps, 2); Serial.print(F(", "));
  printReading(Serial, valid, reading.milliwatts, 2); Serial.println();
  if (displayReady) {
    display.clearDisplay(); display.setCursor(0,0);
    drawDashboard();
    // The library does not expose I2C ACKs for framebuffer writes. Send the
    // SSD1306 window and each chunk explicitly so STATUS can report real transfers.
    Wire.beginTransmission(oledAddress);
    const uint8_t window[] = {0x00, 0x21, 0, 127, 0x22, 0, screenHeight / 8 - 1};
    Wire.write(window, sizeof(window));
    bool ok = Wire.endTransmission() == 0;
    const uint16_t length = 128 * (screenHeight / 8);
    for (uint16_t offset = 0; ok && offset < length; offset += 16) {
      Wire.beginTransmission(oledAddress);
      Wire.write(0x40);
      Wire.write(display.getBuffer() + offset, 16);
      ok = Wire.endTransmission() == 0;
    }
    if (ok && !Wire.getWireTimeoutFlag()) ++framesSent;
    else { ++frameErrors; displayReady = false; }
  }
  delay(250); // The AVR uploader also needs an idle interval on the serial line.
}
