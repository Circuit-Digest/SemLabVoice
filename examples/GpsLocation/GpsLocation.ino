// GpsLocation: ask the assistant where you are.
//
// A GPS module is wired to this board. The sketch gives the assistant a tool, get_location, that reads it.
// Say "Blue Chip, where am I?" and the assistant calls the tool and words the answer. An AI app connected to the
// module's MCP server can call the same tool.
//
// Wiring (3.3 V logic on the voice module's pins):
//   voice module TXD (GPIO 43)  ->  this board's Serial1 RX
//   voice module RXD (GPIO 44)  <-  this board's Serial1 TX
//   GPS module TX              ->  this board's Serial2 RX
//   GND of all three joined
// On the voice module, switch the host port on first: Settings > Host MCU port in its web page, then restart.
//
// Needs the TinyGPSPlus library (Library Manager: "TinyGPSPlus" by Mikal Hart), and a board with two spare
// serial ports, such as an ESP32, an Arduino Mega or an STM32.
#include <SemLabVoice.h>
#include <TinyGPSPlus.h>

SemLabVoice voice(Serial1);
TinyGPSPlus gps;

// The tool. It answers with what the GPS knows now, or says why it can't.
void onLocation(SemLabArgs& args, SemLabResult& result) {
  (void)args;  // This tool takes no arguments
  if (!gps.location.isValid() || gps.location.age() > 10000) {
    result.error("The GPS has no fix yet. It needs a view of the sky.");
    return;
  }
  result.set("latitude", gps.location.lat(), 5);
  result.set("longitude", gps.location.lng(), 5);
  result.set("satellites", (int)gps.satellites.value());
  if (gps.speed.isValid()) result.set("speed_kmh", gps.speed.kmph(), 1);
  if (gps.altitude.isValid()) result.set("altitude_m", gps.altitude.meters(), 0);
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200);  // The voice module
  Serial2.begin(9600);    // Most GPS modules

  voice.addTool("get_location",
                "Where this device is now, from its GPS: latitude, longitude, satellites, speed and altitude. "
                "Use it for any question about the current position or speed.",
                "{\"type\":\"object\",\"properties\":{}}", onLocation);
  if (voice.begin()) {
    Serial.println("Voice module ready. Say: Blue Chip, where am I?");
  } else {
    Serial.print("Voice module not ready, error ");
    Serial.println(voice.lastError());
  }
}

void loop() {
  while (Serial2.available()) gps.encode((char)Serial2.read());
  voice.loop();
}
