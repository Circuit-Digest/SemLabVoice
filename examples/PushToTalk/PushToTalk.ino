// PushToTalk: a button in place of the wake word, and a light that shows what the module is doing.
//
// Press the button and speak: the voice module listens as if "Blue Chip" had been said. The LED is on while the
// module listens, thinks or speaks. The sketch also prints what was heard and what was answered.
//
// Wiring (3.3 V logic on the voice module's pins):
//   voice module TXD (GPIO 43)  ->  this board's Serial1 RX
//   voice module RXD (GPIO 44)  <-  this board's Serial1 TX, and GND to GND
//   BUTTON_PIN <- a push button to GND
// On the voice module, switch the host port on first: Settings > Host MCU port in its web page, then restart.
#include <SemLabVoice.h>

// The board's own LED. Some boards, such as the generic ESP32 Dev Module, don't name one: use the pin of yours.
#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

const int BUTTON_PIN = 7;
const int LED_PIN = LED_BUILTIN;
const int PIPELINE = 1;  // The assistant that listens: 1 = "Blue Chip", 2 = "Jarvis" (needs a service key of yours first)

SemLabVoice voice(Serial1);
bool wasPressed = false;

void onState(const char* state) {
  digitalWrite(LED_PIN, strcmp(state, "IDLE") == 0 ? LOW : HIGH);
}

void onHeard(int pipeline, const char* text) {
  (void)pipeline;
  Serial.print("Heard: ");
  Serial.println(text);
}

void onReply(int pipeline, const char* text) {
  (void)pipeline;
  Serial.print("Answer: ");
  Serial.println(text);
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);

  voice.onState(onState);
  voice.onTranscript(onHeard);
  voice.onReply(onReply);
  if (!voice.begin()) {
    Serial.print("Voice module not ready, error ");
    Serial.println(voice.lastError());
  }
}

void loop() {
  voice.loop();

  const bool pressed = digitalRead(BUTTON_PIN) == LOW;
  if (pressed && !wasPressed) {
    // Error 3 means the module is busy with a turn already; error 4 that it has no Wi-Fi
    if (!voice.listen(PIPELINE)) {
      Serial.print("Could not listen, error ");
      Serial.println(voice.lastError());
    }
    delay(30);  // The button's bounce
  }
  wasPressed = pressed;
}
