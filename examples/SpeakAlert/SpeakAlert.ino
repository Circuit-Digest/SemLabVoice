// SpeakAlert: this board decides when to speak; the voice module is its voice.
//
// The sketch watches a temperature and has the module say a warning when it gets too high, and say so again
// when it is back to normal. Nobody has to ask: the board starts the speech.
//
// Wiring (3.3 V logic on the voice module's pins):
//   voice module TXD (GPIO 43)  ->  this board's Serial1 RX
//   voice module RXD (GPIO 44)  <-  this board's Serial1 TX, and GND to GND
//   SENSOR_PIN <- an analog temperature sensor (the formula below is for a TMP36 on a 3.3 V board)
// On the voice module, switch the host port on first: Settings > Host MCU port in its web page, then restart.
#include <SemLabVoice.h>

const int SENSOR_PIN = A0;
const float TOO_HOT_C = 45.0;
const float NORMAL_C = 40.0;  // Lower than TOO_HOT_C, so a temperature at the limit doesn't warn over and over

SemLabVoice voice(Serial1);
bool hot = false;
unsigned long lastCheck = 0;

float readCelsius() {
  const float volts = analogRead(SENSOR_PIN) * 3.3 / 1023.0;
  return (volts - 0.5) * 100.0;
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200);
  if (!voice.begin()) {
    Serial.print("Voice module not ready, error ");
    Serial.println(voice.lastError());
  }
}

void loop() {
  voice.loop();
  if (millis() - lastCheck < 2000) return;
  lastCheck = millis();

  const float celsius = readCelsius();
  if (!hot && celsius >= TOO_HOT_C) {
    // say() is refused with error 3 while the module is in a turn: hot stays false, so it is tried again
    if (voice.say("Warning. The motor is too hot. Please switch it off.")) hot = true;
  } else if (hot && celsius <= NORMAL_C) {
    if (voice.say("The motor temperature is back to normal.")) hot = false;
  }
}
