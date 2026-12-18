# SemLab AI Voice Module: using it with your own board

The module is built to be extended. This guide is for people who want it to do more than switch what is wired to its headers: to read a GPS, drive a robot, watch a machine, or be the voice of a product of their own.

For small additions that need no hardware of your own, a [script](SCRIPTING.md) on the module itself may be enough; this guide is about adding a board.

The idea is the one behind the Arduino UNO R4 WiFi, with the roles the other way round. There, your sketch runs on one chip and a second chip does the Wi-Fi. Here, **your code runs on your own board (the host MCU), and the module does the listening, the AI and the speaking.** The two are joined by a serial port.

```
  your board (Arduino, ESP32, STM32, RP2040, …)              SemLab AI Voice Module
  ┌────────────────────────────────────────┐   3 wires    ┌──────────────────────────────┐
  │ your sketch + the SemLabVoice library  │◄────────────►│ wake words, speech, AI, voice │
  │ your relays, sensors, GPS, motors      │  AT commands │ Wi-Fi, web page, MCP server   │
  └────────────────────────────────────────┘              └──────────────────────────────┘
```

## What your board can add

| You want | Use | Then |
| :--- | :--- | :--- |
| Voice control for hardware on your board | A **host device**: `addDevice("Pump", SemLabVoice::SWITCH_OUT, onPump)` | "Blue Chip, turn on the pump" calls `onPump(1)`. The module's web page, the assistant, AI apps and actions switch it too |
| Questions about your board's sensors | A host device you report: `publish("Tank level", 61.5)` | "Blue Chip, what is the tank level?" is answered from your last report |
| The assistant to use something only your board knows or can do | A **host tool**: `addTool("get_location", …, onLocation)` | "Blue Chip, where am I?" calls `onLocation`, and the assistant words the answer |
| A voice command of your own | An **action** on the module, named as you would say it, whose step sets a host device | "Blue Chip, take a photo" runs the action "Take a Photo", which sets your device "Camera", and your handler runs |
| Your board to start the talking | `say("The tank is full")`, `ask(…)`, `listen()` | The module speaks, answers or opens its microphone |
| To decide everything yourself | Pipeline mode `HOST` (`AT+PIPEMODE`) | The assistant gets only your board's tools, so nothing on the module is switched unless your board does it; `AT+LISTEN=<pipe>,STT` gives you just the words |

Devices and tools your board adds are also offered to AI apps through the module's [MCP server](MCP_SERVER.md), with nothing more to do.

## Setting up

1. **Wire three lines.** On the SemLab AI Voice Module Dev-Board, the pin marked **TXD** (GPIO 43, the module sends) to your board's RX, the one marked **RXD** (GPIO 44, the module receives) to your board's TX, and GND to GND. The module's pins are 3.3 V and not 5 V tolerant: a 5 V board needs a level shifter or a resistor divider on the wire from its TX. At each restart the module sends a few lines of start-up text on TXD (the chip's own, at 115200 baud) before it answers: the library ignores them, and so should your own code.
2. **Switch the host port on.** In the module's web page: Settings › Host MCU port. Or send `AT+HOSTPORT=1` over USB. Then restart the module. Other pins and speeds can be chosen there: TXD and RXD serve the host port only, and any other two pins of the module's free GPIOs can't be used for devices while the port is on.
3. **Install the library**, **SemLabVoice**, from the Arduino IDE's Library Manager (or `arduino-cli lib install SemLabVoice`); it is published as [Circuit-Digest/SemLabVoice](https://github.com/Circuit-Digest/SemLabVoice). Its [README](../README.md) describes every call, and its examples open from the Arduino IDE's File › Examples menu.
4. **Start from an example:** `HostRelay` for outputs, `PublishSensor` for inputs, `GpsLocation` for a tool.

The same port works from a PC: connect a USB-serial adapter in place of your board, or use the module's own USB port, and send AT commands from a terminal. Everything the library does is an AT command from [AT_COMMANDS.md](AT_COMMANDS.md); a board the library does not suit can send them itself.

## How it fits together

- **The module keeps the names; your board keeps the hardware.** A host device is stored on the module like any other device. It has no pin there: when it changes, the module tells your board (`+EVT:DEV`), and when your board reads something, it tells the module (`AT+DEVPUB`).
- **Nothing is made up.** A value your board stopped reporting reads as "no value" after 5 minutes, and a tool your board does not answer within 5 seconds is reported as failed. The assistant then says so; it does not guess.
- **The module can't see whether your board acted.** A change is sent once. If your board restarts, the library reads the states back from the module and sets its outputs to match.
- **An emergency stop reaches your board too.** "Blue Chip, emergency stop" sets every host output to 0. If your board drives something that can hurt, obey it. Your board can make one too, with `AT+ESTOP`, for a fault it sees first.
- **Timers and blinks** on the module's outputs (and on yours) come from `AT+DEVCONTROL`, with the same arguments as the assistant's `control_device`: `AT+DEVCONTROL={"device_name":"Pump","action":"on","for_seconds":60}` runs the pump for a minute without your board counting the time.
- **Your board's flash and the module's are not worn** by restarts: the library adds a tool or a device only when the module does not already have it as the sketch defines it.

## Limits

| Limit | Value |
| :--- | :--- |
| Devices, host and module pins together | 16 |
| Host tools | 8, each with up to 300 characters of description and 1024 of schema |
| A tool's answer | 900 characters, within 5 s (`AT+HOSTCFG` raises it to 30 s) |
| A command line | 1024 characters |
| Host port speed | 9600 to 921600 baud, 8N1, no flow control |

## Checking your setup

| Check | How |
| :--- | :--- |
| The port answers | Send `AT` from your board or a USB-serial adapter: the module answers `OK` |
| The module sees your devices and tools | `AT+DEV?` and `AT+TOOL?`, or the Devices page of the module's web page, where host devices read "On the host MCU" |
| A device reaches your board | Switch it in the web page: your handler runs |
| A tool is called | Ask the assistant, or call it from an AI app connected to the MCP server |


