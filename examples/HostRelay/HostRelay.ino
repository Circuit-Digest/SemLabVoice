// HostRelay: voice control for a relay and a dimmer on this board.
//
// The sketch names two of its own outputs as devices of the voice module. From then on they work like devices
// wired to the module itself: "Blue Chip, turn on the pump", "Blue Chip, set the lamp to 30 percent", the
// switches in the module's web page, the assistant, AI apps and the module's actions all reach them. The
// module tells this board what to set; this board drives the pins.
//
// Wiring (3.3 V logic on the voice module's pins):
//   voice module TXD (GPIO 43)  ->  this board's Serial1 RX
//   voice module RXD (GPIO 44)  <-  this board's Serial1 TX, and GND to GND
//   RELAY_PIN -> a relay board's input;  LAMP_PIN -> an LED or a MOSFET (a PWM pin)
// On the voice module, switch the host port on first: Settings > Host MCU port in its web page, then restart.
#include <SemLabVoice.h>

const int RELAY_PIN = 4;
const int LAMP_PIN = 5;

SemLabVoice voice(Serial1);

// Called at every change, whoever made it, and once at start with the state the module remembers
void onPump(int on) {
  digitalWrite(RELAY_PIN, on ? HIGH : LOW);
}

// A level of 0 to 100
void onLamp(int percent) {
  analogWrite(LAMP_PIN, map(percent, 0, 100, 0, 255));
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LAMP_PIN, OUTPUT);

  voice.addDevice("Pump", SemLabVoice::SWITCH_OUT, onPump);
  voice.addDevice("Lamp", SemLabVoice::LEVEL_OUT, onLamp);
  if (!voice.begin()) {
    Serial.print("Voice module not ready, error ");
    Serial.println(voice.lastError());
  }
}

void loop() {
  voice.loop();
}
