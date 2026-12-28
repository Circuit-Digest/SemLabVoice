// PublishSensor: let the voice module answer questions about this board's sensors.
//
// The sketch reports a tank level (an analog sensor) and a hatch switch to the voice module. Then "Blue Chip,
// what is the tank level?" and "Blue Chip, is the hatch open?" are answered from the last report, the module's web
// page shows both, and the module's actions can wait on them ("run the pump until the tank level is above 90").
//
// A report counts for 5 minutes. After that the module says it has no value, so that a board which stopped
// is never taken for one that still reads. This sketch reports every 30 seconds, and at once when the switch
// changes.
//
// Wiring (3.3 V logic on the voice module's pins):
//   voice module TXD (GPIO 43)  ->  this board's Serial1 RX
//   voice module RXD (GPIO 44)  <-  this board's Serial1 TX, and GND to GND
//   LEVEL_PIN <- the level sensor's analog output;  HATCH_PIN <- a switch to GND
// On the voice module, switch the host port on first: Settings > Host MCU port in its web page, then restart.
#include <SemLabVoice.h>

const int LEVEL_PIN = A0;
const int HATCH_PIN = 7;
const unsigned long REPORT_EVERY_MS = 30000;

SemLabVoice voice(Serial1);
unsigned long lastReport = 0;
int lastHatch = -1;

// The sensor's reading as a percentage. Change the two ends to what your sensor gives when empty and full.
float readLevelPercent() {
  const float empty = 200, full = 850;
  float percent = (analogRead(LEVEL_PIN) - empty) * 100.0 / (full - empty);
  return constrain(percent, 0, 100);
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200);
  pinMode(HATCH_PIN, INPUT_PULLUP);

  voice.addDevice("Tank level", SemLabVoice::VALUE_IN, NULL, "%");
  voice.addDevice("Hatch", SemLabVoice::SWITCH_IN);
  if (!voice.begin()) {
    Serial.print("Voice module not ready, error ");
    Serial.println(voice.lastError());
  }
}

void loop() {
  voice.loop();

  const int hatch = digitalRead(HATCH_PIN) == LOW ? 1 : 0;  // 1 = open
  const bool due = lastReport == 0 || millis() - lastReport >= REPORT_EVERY_MS;
  if (hatch != lastHatch || due) {
    voice.publishState("Hatch", hatch == 1);
    lastHatch = hatch;
  }
  if (due) {
    voice.publish("Tank level", readLevelPercent());
    lastReport = millis();
  }
}
