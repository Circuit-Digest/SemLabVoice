# SemLabVoice

An Arduino library for using a **SemLab AI Voice Module** from your own board.

The module listens for its wake words, understands speech, runs an AI assistant and speaks. Your board (an Arduino, ESP32, STM32, RP2040 or any other with a serial port) adds what the module can't know about: its own hardware and its own logic. With this library a sketch can:

- **name its relays, dimmers, switches and sensors as devices of the module**, so that "Blue Chip, turn on the pump" switches a relay on your board;
- **give the assistant tools**, such as `get_location`, that your sketch answers: "Blue Chip, where am I?";
- **make the module speak or listen** when your sketch decides to.

AI apps connected to the module's MCP server get the same devices and tools.

## Install

- **Arduino IDE:** open the Library Manager (Sketch › Include Library › Manage Libraries), search for **SemLabVoice** and install it.
- **Arduino CLI:** `arduino-cli lib install SemLabVoice`
- **By hand:** download the ZIP of a release from [GitHub](https://github.com/Circuit-Digest/SemLabVoice/releases) and add it with Sketch › Include Library › Add .ZIP Library.

It works with any SemLab AI Voice Module running firmware v1.0.0 or later (AT protocol 1.1 or later, which `AT+GMR` reports). The library uses only the Arduino core's `Stream`, so it builds for every architecture: AVR, ESP32, SAMD, STM32, RP2040 and others.

## Wiring

Three wires between the module's host port and a serial port of your board:

| SemLab AI Voice Module Dev-Board | Your board |
| :--- | :--- |
| TXD, GPIO 43 (the module sends) | RX |
| RXD, GPIO 44 (the module receives) | TX |
| GND | GND |

The module's pins use **3.3 V** logic and are not 5 V tolerant. A 5 V board, such as an Arduino UNO or Mega, needs a level shifter, or a resistor divider (for example 1 kΩ and 2 kΩ) on the wire from its TX to the module's RXD. At each restart the module sends a few lines of start-up text on TXD before it answers; the library ignores them.

Switch the port on once: open the module's web page, go to **Settings › Host MCU port**, switch it on and restart the module. The pins and the speed (115200 baud at first) can be changed there.

## A first sketch

```cpp
#include <SemLabVoice.h>

SemLabVoice voice(Serial1);

void onPump(int on) {
  digitalWrite(4, on ? HIGH : LOW);
}

void setup() {
  Serial1.begin(115200);
  pinMode(4, OUTPUT);
  voice.addDevice("Pump", SemLabVoice::SWITCH_OUT, onPump);
  voice.begin();
}

void loop() {
  voice.loop();
}
```

Say "Blue Chip, turn on the pump". The module understands the command and tells your board, which runs `onPump(1)`.

## Devices

`addDevice(name, kind, handler, unit)` names a piece of your board's hardware. The name is what people say.

| Kind | What it is | Your sketch |
| :--- | :--- | :--- |
| `SemLabVoice::SWITCH_OUT` | An on/off output: a relay, a lamp | gets `handler(0)` or `handler(1)` |
| `SemLabVoice::LEVEL_OUT` | An output with a level: a dimmer, a fan | gets `handler(0…100)` |
| `SemLabVoice::SWITCH_IN` | An on/off input: a door switch | calls `publishState(name, true)` |
| `SemLabVoice::VALUE_IN` | A number with a unit: a tank level in % | calls `publish(name, 61.5)` |

- **Outputs.** The handler runs at every change, whoever made it: a voice command, the assistant, an AI app, the module's web page or one of its actions. It also runs once in `begin()` with the state the module remembers, so your hardware matches after your board restarts.
- **Inputs.** A reported value counts for 5 minutes (`publish(name, value, seconds)` sets another time, and 0 means until the next report). After that the module says it has no value, so a board that stopped is never taken for one that still reads. Report regularly, and at once when a switch changes.
- The module keeps the devices in its flash. `begin()` adds a device only when the module does not have it as your sketch defines it, so restarting your board wears nothing.

## Tools

A tool is a function of your sketch that either assistant can call when a question needs it.

```cpp
void onLocation(SemLabArgs& args, SemLabResult& result) {
  if (!gps.location.isValid()) {
    result.error("The GPS has no fix yet");
    return;
  }
  result.set("latitude", gps.location.lat(), 5);
  result.set("longitude", gps.location.lng(), 5);
}

voice.addTool("get_location",
              "Where this device is now, from its GPS. Use it for any question about the current position.",
              "{\"type\":\"object\",\"properties\":{}}", onLocation);
```

- **The description is what the assistant reads** to decide when to call the tool. Say what it gives and when to use it.
- **The schema** is the JSON Schema of the arguments. For a tool with one number: `{"type":"object","properties":{"temperature_c":{"type":"number"}},"required":["temperature_c"]}`.
- **Arguments:** `args.getInt("key")`, `getFloat`, `getBool`, `getString(key, buffer, size)` and `has(key)` read the top-level fields; `args.json()` gives the whole text for a JSON library of your own. Read the arguments before you send anything to the module from the handler.
- **The answer:** `result.set(key, value)` for numbers, `true`/`false` and texts; `result.error(text)` when the tool can't answer. The assistant words the reply from it, so use plain field names.
- **Answer within 5 seconds** (the module's `AT+HOSTCFG` time), or the assistant is told the board did not answer.
- The module holds up to 8 tools. Each one adds to what the assistant reads on every turn, so add the ones you need.

## Speaking and listening

| Call | What happens |
| :--- | :--- |
| `voice.say("The tank is full")` | The module says it, in the first assistant's voice (`say(text, 2)` for the second's) |
| `voice.ask("what is the weather")` | A turn from text, as if it had been said. `ask(text, 1, false)` answers without speaking |
| `voice.listen()` | Opens the microphone, as the first assistant's wake word does: push-to-talk (`listen(2)` for the second's) |
| `voice.cancel()` | Abandons the turn in progress |
| `voice.onWake(fn)`, `onTranscript(fn)`, `onReply(fn)`, `onState(fn)` | Tell your sketch that a turn started, what was heard, what is answered, and the module's state (`"IDLE"`, `"LISTENING"`, `"THINKING"`, `"SPEAKING"`) |
| `voice.command("AT+VOL=60")` | Any AT command of the module; `command(line, reply, size)` also gives the reply's data line |

The module has two assistants: 1 and 2, "Blue Chip" and "Jarvis" on a new module. `say()`, `ask()` and `listen()` use the first one unless you name the other. On a new module the first one works with the included OpenRouter credit, and the second one needs a service key of your own first: without it these calls return `false`, with error 5.

Every call that sends something returns `true` when the module accepted it. Otherwise `voice.lastError()` gives the module's error code, such as 3 (busy with a turn), 4 (no Wi-Fi) or 7 (no such device), or `SemLabVoice::kTimeout` when the module did not answer.

## Small boards

The library uses no heap. Its buffers have fixed sizes, set by macros you can define before including the header, or with a compiler flag:

| Macro | 8-bit AVR | Other boards | Meaning |
| :--- | :--- | :--- | :--- |
| `SEMLAB_LINE_SIZE` | 160 | 1100 | The longest line read from the module. Longer tool arguments are cut (`args.truncated()`) |
| `SEMLAB_RESULT_SIZE` | 128 | 512 | The longest tool answer |
| `SEMLAB_MAX_TOOLS` | 4 | 8 | Tools the sketch can add |
| `SEMLAB_MAX_DEVICES` | 6 | 16 | Devices the sketch can add |

- **A board with one serial port**, such as an Arduino UNO R3, needs that port for uploading. Use `SoftwareSerial` for the module at a low speed, and set the module to the same: 9600 baud in Settings › Host MCU port. The `UnoSoftwareSerial` example shows how.
- **Call `voice.loop()` often.** A small board's serial buffer holds 64 characters, and what arrives while the sketch is in a long `delay()` is lost.
- The library asks the module only for the events the sketch uses, so a small board is not sent the long lines it can't hold.
- Names and texts you pass in are kept as pointers: use string literals or global variables.

## Examples

| Example | Shows |
| :--- | :--- |
| `HostRelay` | A relay and a dimmer on your board, switched by voice |
| `PublishSensor` | A tank level and a hatch switch that the module can answer questions about |
| `GpsLocation` | A tool: "Blue Chip, where am I?" answered from a GPS on your board |
| `PushToTalk` | A button in place of the wake word, and a status LED |
| `SpeakAlert` | Your sketch decides when the module speaks |
| `UnoSoftwareSerial` | A relay switched by voice from an Arduino UNO, with `SoftwareSerial` |

The examples use `Serial1`, so they need a board with a second hardware serial port (Mega, ESP32, SAMD, STM32, RP2040), except `UnoSoftwareSerial`.

## Versions

| Version | What changed |
| :--- | :--- |
| 1.0.2 | Shorter, clearer guides. The code and the examples are those of 1.0.1 |
| 1.0.1 | `say()`, `ask()` and `listen()` use assistant 1 when you name none, so they work on a new module without a key of your own. Version 1.0.0 used assistant 2: a sketch that relies on it now has to say so, as in `say(text, 2)` or `listen(2)`. The examples use assistant 1 too |
| 1.0.0 | First release |

## More

- [docs/HOST_MCU_GUIDE.md](docs/HOST_MCU_GUIDE.md): what your board can add to the module, and the wiring in detail.
- [docs/AT_COMMANDS.md](docs/AT_COMMANDS.md): the module's AT commands, which this library sends for you.
- [docs/SCRIPTING.md](docs/SCRIPTING.md): Lua scripts that run on the module itself.
- [docs/REST_API.md](docs/REST_API.md): the module's HTTP API, for an app of your own on the same network.
- [docs/MCP_SERVER.md](docs/MCP_SERVER.md): the module's tools for AI apps.
- [docs/DIY_GUIDE.md](docs/DIY_GUIDE.md): unlocking the Dev-Board for your own firmware. This library doesn't need that.
- Questions and problems: [GitHub issues](https://github.com/Circuit-Digest/SemLabVoice/issues).

## License

MIT: see [LICENSE](LICENSE).
