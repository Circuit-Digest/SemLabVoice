// UnoSoftwareSerial: voice control of a relay from a board with one serial port, such as an Arduino UNO R3.
//
// The UNO's only hardware serial port is taken by uploading and the Serial Monitor, so the module is wired to
// two other pins and read with SoftwareSerial, at 9600 baud. "Blue Chip, turn on the pump" switches the relay.
//
// Wiring (the module's pins use 3.3 V logic and are not 5 V tolerant):
//   voice module TXD (GPIO 43)  ->  UNO pin 10 (SoftwareSerial RX)
//   voice module RXD (GPIO 44)  <-  UNO pin 11 (SoftwareSerial TX) through a divider: 1 kOhm from pin 11 to
//                                   the module's RXD, 2 kOhm from the module's RXD to GND
//   GND to GND;  RELAY_PIN -> a relay board's input
// On the voice module, switch the host port on and set its speed to 9600 baud first: Settings > Host MCU port
// in its web page, then restart.
#include <SoftwareSerial.h>
#include <SemLabVoice.h>

const int RELAY_PIN = 4;

SoftwareSerial moduleSerial(10, 11);  // RX, TX
SemLabVoice voice(moduleSerial);

// Called at every change, whoever made it, and once at start with the state the module remembers
void onPump(int on) {
  digitalWrite(RELAY_PIN, on ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);
  moduleSerial.begin(9600);
  pinMode(RELAY_PIN, OUTPUT);

  voice.addDevice("Pump", SemLabVoice::SWITCH_OUT, onPump);
  if (!voice.begin()) {
    Serial.print("Voice module not ready, error ");
    Serial.println(voice.lastError());
  }
}

void loop() {
  // Call it often: SoftwareSerial keeps only 64 characters, and what arrives during a long delay() is lost
  voice.loop();
}
