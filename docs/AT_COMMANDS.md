# SemLab AI Voice Module — AT Command Reference

The module takes AT commands from a host on two links:

| Link | Use | Notes |
| :--- | :--- | :--- |
| **USB-C** | PC tools, provisioning, factory test | Development firmware: the chip's USB Serial/JTAG port. Release firmware: about a second after power-up, a USB serial port (CDC-ACM, USB ID 303A:8444: Espressif's vendor ID with SemLab's own product ID) whose serial number is the module's MAC address, such as `84:C7:BB:56:FE:10`, so it may get a different COM port number. Shared with the log: lines look like `I (1234) TAG: ...` (release firmware keeps only `W` and `E` lines). Skip them. |
| **Host port** (a UART, off until switched on) | A host MCU: an Arduino, ESP32, STM32 or any board with a serial port | AT traffic only, never logs. Switch it on in the portal (Settings › Host MCU port) or with `AT+HOSTPORT=1` on the USB link, then restart. By default the module sends on the pin marked TXD (GPIO 43) and receives on RXD (GPIO 44) at 115200 8N1; at each restart the chip sends a few lines of start-up text on TXD before the firmware answers, which a host ignores. Both pins and the speed can be changed: TXD and RXD serve the host port only, and devices can't use any other two pins while the port is on. |

**Wiring a host board.** Three wires: the module's TX pin to the host's RX, the module's RX pin to the host's TX, and GND to GND. The module's pins use 3.3 V logic and are not 5 V tolerant: a 5 V board, such as an Arduino UNO, needs a level shifter or a resistor divider on the wire from its TX. On the host port, errors are codes without text (`AT+CMEE=1`), and a small host should name the events it wants with `AT+EVENTS=1,"<names>"` as its first command. [HOST_MCU_GUIDE.md](HOST_MCU_GUIDE.md) explains how to extend the module with a board of your own, and the Arduino library in [host/arduino/SemLabVoice](../README.md) sends these commands for you.

**Open the USB port with RTS off.** On the USB link, the serial port's DTR and RTS lines are the chip's reset and boot controls: RTS on with DTR off resets the module, and DTR on with RTS off arms download mode. A terminal that opens or closes the port with RTS on can therefore reset the module into its ROM bootloader. It then stops answering, logging and listening for wake words until the reset button is pressed or the power is cycled. Firmware cannot block this on the ESP32-S3. This is development firmware's USB port. Release firmware's has no reset behind DTR and RTS, so no tool can reset a running module into download mode through it; loading firmware onto it needs BOOT held through a press of RESET. Open the port with both lines off (pyserial: set `dtr = False` and `rts = False` before `open()`; VS Code Serial Monitor: keep its RTS toggle off), or use the UART link. To check a silent module: `python -m esptool --chip esp32s3 -p <port> --before no-reset --after watchdog-reset chip-id` connects only when the module is in the bootloader, and its watchdog reset restarts the firmware.

`AT+CMD?` lists every command with its syntax, and `AT+<cmd>=?` shows one command's syntax. That list comes from the firmware's own command table, so it always matches the firmware. Release firmware, which every unit runs, leaves out the debug commands.

## Line format

- **Commands.** A command ends with CR, LF or CRLF and is at most **1024 characters**. Command names are case-insensitive. A longer line is discarded and answered with `+CME ERROR:12`.
- **Forms:**

  | Form | Meaning |
  | :--- | :--- |
  | `AT+X` | execute |
  | `AT+X?` | query |
  | `AT+X=<params>` | set |
  | `AT+X=?` | syntax |

  A form a command does not have gives `+CME ERROR:13`.
- **Parameters** are separated by commas. A parameter can be:
  - a number or keyword: `50`, `HOST`, `TOGGLE`
  - a quoted string, with `\"` and `\\` as escapes: `"Living room \"main\""`
  - a JSON object or array, written as-is: `{"type":"object"}`

  Parameters are checked strictly. A wrong type, an out-of-range value, a string that does not fit or an extra parameter is an error and changes nothing. Nothing is silently truncated or set to 0.
- **Replies.** Each reply is zero or more data lines `+X:<values>`, then **exactly one** final result:
  - `OK`
  - `+CME ERROR:<code>,"<text>"`. `AT+CMEE=1` drops the text, and `AT+CMEE=0` makes every error a plain `ERROR`. The default is 2 on USB and 1 on the UART.
- **Value formats.**
  - Strings in replies are quoted and escaped the same way as parameters.
  - Values never include units. Units are given in this reference: for example, `+BAT:3950,82` means mV and %.
  - Flags are `1`/`0`.
- **Echo.** `ATE1` turns echo on and `ATE0` turns it off. Echo is off by default.
- **One command at a time.** A command sent while another one is still running gets `+CME ERROR:3` (BUSY) at once. The module is ready for the next command as soon as it has sent the final result (`OK`, `ERROR` or `+CME ERROR`), so a host can send it immediately.
  - The exceptions are `AT+TOOLRESULT` and `AT+CANCEL`, and the deprecated `AT+REPLY`. These are accepted at any time, because they answer a voice turn that is waiting for the host. `AT+DEVPUB` is accepted at any time too, so a host can report its inputs on its own schedule.
  - Commands that start voice activity (`ASK`, `SAY`, `LISTEN`, `NLU`, calibration, tone) also get BUSY while a voice turn is in progress.
- **Boot.** After a reset, wait for `+EVT:READY` before sending commands. Before that point the speech library prints its model banner on the USB link.

### Versions

The AT interface has its own protocol version, `1.3` today. `AT+GMR` reports it (`"proto 1.3"`, the last field of its first line) and so does `+EVT:READY`, so a host can check it at every start. The rules:
- **The major number changes only when a reply's format changes or a command is removed.** A host written for 1.x works with every 1.y.
- **Replies and events only gain fields at the end.** Parse the fields you know, by position, and ignore the rest.
- **Hosts ignore fields and events they don't know,** so new ones can be added in a minor version.
- **A deprecated command keeps working for at least 2 minor versions,** and goes only with the next major version. This reference marks it "Deprecated, removed in protocol 2.0".
- **Release notes have a "Breaking changes" heading,** empty when there are none.

| Version | Firmware from | Changes |
| :--- | :--- | :--- |
| 1.0 | Before 2026-12-05 | The interface as it was, with no version reported |
| 1.1 | 2026-12-05 | The version in `AT+GMR` and `+EVT:READY`, with the firmware and the reset reason. Tool calls carry the module's own ids (`t1`, `t2`), not the LLM provider's. `AT+REPLY`, `BOTH` mode and `AT+HOSTCFG`'s first value deprecated. `AT+CREDS=WIT` refuses a URL. `AT+SCRIPT?` ends with the events the script missed. `AT+ESTOP`, the emergency stop. **Breaking:** a host that sent a URL with `AT+CREDS=WIT` now gets error 2 (the URL was never used) |
| 1.2 | 2026-12-05 | `AT+DEVCONTROL`: a timer, a time limit or a blink on an output, with the assistants' `control_device` arguments. A blink no longer ends with a second `+EVT:DEV` "off" for a device its last step had already switched off. **Breaking:** none |
| 1.3 | 2026-12-05 | `AT+SECURITY?`, the chip's protection, and `AT+UNLOCK`, the owner's unlock, in two steps with a one-time code. **Breaking:** none |
| 1.4 | 2026-12-09 | `AT+SECURITY?` reads every field: the first line gains the first field that is wrong, and one `+SECFIELD` line follows per field. `LOCKED` now also needs the station's eFuses, both keys and the factory data, so a board locked by hand reads `WRONG`. `AT+SELFTEST`, `AT+MICSTAT`, `AT+PINGET` and `AT+PINADC`, and `AT+CPU` in release builds. **Breaking:** none |
| 1.5 | 2026-12-09 | `AT+DEVID?`, the unit's identity. `AT+UNLOCK` takes the unit's serial typed back as well as its MAC. **Breaking:** none |
| 1.6 | 2026-12-09 | `AT+TRIAL`, the OpenRouter trial. A pipeline that has no OpenRouter key of its own on a trial unit fails with what the trial needs ("accept the trial's terms", "the trial runs the first assistant only", "the trial has ended"). `+EVT:TRIAL` when the trial's state changes, its warning at 20% left. The trial's end is said in pipeline 1's voice, from a clip made while the trial runs (`AT+TRIAL?`'s last field). **Breaking:** none |
| 1.7 | 2026-12-10 |  `AT+SELFTEST`'s mic parts pass at 10 dB over the room (20 before), and a mic that fails says how far over the room it heard the tone and what it needed. **Breaking:** none |
| 1.8 | 2026-12-10 | The OpenRouter trial runs from the unit's first start, with nothing to accept, on every pipeline set to OpenRouter (it ran pipeline 1 only, once accepted). `AT+TRIAL?` no longer reports `OFFERED`, and its second field is 1 wherever there is a trial. `AT+TRIAL=ACCEPT` and `DECLINE` are deprecated, removed in 2.0: `ACCEPT` does nothing, `DECLINE` is refused (error 9), since your own OpenRouter key replaces the trial. **Breaking:** none for a host that never declined |
| 1.9 | 2026-12-11 | `AT+OTA`: firmware updates over the air, only when asked, never by itself: `AT+OTA=CHECK` reads SemLab's update repository, `AT+OTA=INSTALL[,CONFIRM]` installs the release it found, and `AT+OTA?` and `+EVT:OTA` report the check, the download (or a file uploaded on the portal's Update page), the restart and the new firmware's first start (kept, or rolled back). `OTA` is a name `AT+EVENTS` takes. **Breaking:** none |
| 1.10 | 2026-12-13 | Release builds print the firmware's own warnings and errors on the USB console as a code and their values (`W (4126) #5C0E19A2: 201\|Semicon ACT`), never their words, and `AT+DIAGLOG?` and the portal's support report carry them the same way: SemLab's support reads them with the release's table. ESP-IDF's own lines, the journal's other entries and development builds are as before. A heartbeat in words once a minute (state, battery, Wi-Fi, memory) on the USB console in every build, release too, as `I` lines that `AT+LOG=ERROR` hides. The host port defaults to the pins marked TXD and RXD (GPIO 43 and 44), so GPIO 17 and 18 stay for devices; a module that saved its port keeps its pins. **Breaking:** none: every reply's fields are as before |

### Error codes

Codes are stable, and new ones are only ever added.

| Code | Meaning | | Code | Meaning |
| :-- | :-- | :-- | :-- | :-- |
| 1 | Syntax error or unknown command | | 8 | Saving to flash failed |
| 2 | Parameter out of range | | 9 | Not allowed in the current state |
| 3 | Busy (command or voice turn in progress) | | 10 | Timeout |
| 4 | Wi-Fi not connected | | 11 | Hardware not available |
| 5 | Provider credentials missing | | 12 | Line or parameter too long |
| 6 | Cloud provider request failed | | 13 | Command form not supported |
| 7 | Not found (device, tool, waiting turn) | | | |

## Events (unsolicited)

Event lines start with `+EVT:` and can arrive at any time, including between a command's data lines and its `OK`. `AT+EVENTS=0` turns them off for the link the command is sent on, and `AT+EVENTS=1,"<names>"` limits that link to the events named, for a host too small to take them all (`+EVT:NLU` can pass 1000 characters).

| Event | When |
| :--- | :--- |
| `+EVT:READY,<proto>,"<fw>",<reason>` | Startup complete. `<proto>` is the AT protocol version ([Versions](#versions)), `<fw>` the firmware version (as `AT+GMR`) and `<reason>` why the module started, as `AT+SYSINFO?` names it (`POWERON`, `SOFTWARE`, `PANIC`, `TASK_WDT`, `USB` and others). Protocol 1.0 sent `+EVT:READY` alone |
| `+EVT:OVERFLOW,<n>` | The module dropped `<n>` events because its queue of 24 was full: the link was too slow, or the host read too slowly. Sent once the queue has room again, to every link with events on, whatever its filter (`AT+EVENTS`) |
| `+EVT:WAKE,<pipe>` | A voice turn started (wake word or `AT+LISTEN`). While the module speaks, a wake word stops the reply first (`AT+BARGEIN`). |
| `+EVT:FOLLOWUP,<pipe>` | The reply wants an answer, so the module is listening again without a wake word (see `AT+FOLLOWUP`). `LISTENING` follows, not `IDLE`. |
| `+EVT:STATE,"<state>"` | Device state changed: `STARTING`, `WIFI_CONFIGURING`, `IDLE`, `LISTENING`, `THINKING`, `SPEAKING`, `ERROR`. `CONNECTING` appears only after the debug command `AT+STATE=CONNECTING`. |
| `+EVT:STT,<pipe>,"<transcript>"` | Speech recognized |
| `+EVT:NLU,<json>` | The LLM's reply and tool calls, not executed, for a turn started with `AT+LISTEN=<pipe>,NLU`. See [NLU JSON](#nlu-json). |
| `+EVT:TOOLCALL,"<id>","<name>",<args json>` | The LLM called a host-defined tool. Answer with `AT+TOOLRESULT`. `<id>` is the module's own: `t1`, `t2` and on for the pipelines' LLMs (never reused within 99999 calls), `mcp_1` and on for AI apps, at most 9 characters. |
| `+EVT:REPLY,<pipe>,"<text>"` | The reply the turn speaks |
| `+EVT:DONE,<ASK\|SAY>,<1 ok\|0 failed>` | An `AT+ASK` or `AT+SAY` finished |
| `+EVT:DEV,"<name>",<value>` | A user device changed, by any route: voice, LLM tool, timer, action, AT or web portal. Digital outputs report 0/1 and PWM outputs report the duty in %. For a [device on the host](#devices-on-the-host-mcu) this event is the instruction: the host switches its hardware to the value. |
| `+EVT:WIFI,<CONNECTED,"<ip>"\|CONNECTING\|FAILED\|SOFTAP>` | Wi-Fi state changed |
| `+EVT:ROUTINE,"<name>",<START\|DONE>` | One of the user's [actions](#actions) started or finished, whatever started it: voice, LLM tool, input, AT or web portal. In a chain each action reports its own. |
| `+EVT:ROUTINE,"<name>",STOPPED,<reason>[,"<detail>"]` | An action stopped before its end, and why: `USER` (a stop by voice, tool, AT or portal), `SENSOR` (its stop input), `TIMEOUT` (an input it waited for didn't change in time), `REPLACED` (an action that drives one of the same outputs started), `EMERGENCY` (an emergency stop) or `BROKEN` (it couldn't go on or start: a device it names is missing or of the wrong kind, or its input changed while it couldn't start, for example with 4 actions running). The detail says it in words: `"Limit did not become 1 within 30 s"`. |
| `+EVT:TRIAL,<state>,<credit $>,<left $>` | The OpenRouter trial's state changed, with the fields of `AT+TRIAL?` (`-1` while OpenRouter hasn't said the credit): `LOW` is the warning at 20% left, `ENDED` the end (a turn then fails with the trial's own outcome), `PAUSED` SemLab's budget spent. Also once after each start, right after `+EVT:READY`, with the state as it is then (the credit `-1` until OpenRouter has said it). Units without a trial never send it |
| `+EVT:OTA,<state>,"<release>"[,<percent>]` | Firmware updates, with the states of `AT+OTA?`. A check's end: `AVAILABLE` (a newer release: its version), `UP_TO_DATE`, `OLDER` (the newest release is older than the firmware running), `WRONG_MODEL`, `TOO_OLD` (a release in between first) or `FAILED` (`AT+OTA?` says why). An install, whether `AT+OTA=INSTALL`, the portal's Update page or a file uploaded there started it: `DOWNLOADING` with the percent every 10%, then `INSTALLED` (the module restarts into it) or `FAILED` (it restarts into the firmware it had). After an install, right after `+EVT:READY`: `CONFIRMING` while the new firmware is on trial, then `CONFIRMED` once its first-start checks pass (the speech engine working, memory, a connection that works), or `FAILED` and a restart back into the old one, which then sends `ROLLED_BACK` with the version that failed, once |

## Using the module as a voice/NLU engine

The module has two wake-word pipelines, and since 2026-11-19 both work the same way: speech-to-text, then an LLM with tool calling (OpenRouter, Sarvam or OpenAI), then text-to-speech. Each has its own providers, models, voice, personality (`AT+PROMPT`) and conversation. The LLM controls the devices through tools; nothing in the module decides a command from fixed rules any more. Pipeline 1 used Wit.ai's words and fixed rules until then, and reported intents and slots.

`AT+PIPEMODE` decides which tools each pipeline's LLM gets:

| Mode | The LLM gets |
| :--- | :--- |
| `LOCAL` (default) | The built-in tools (devices, LED, volume, battery, sensors, actions), the host-defined tools and the user's script's tools |
| `HOST` | **Only** the host-defined tools and the script's. Nothing on the module is switched unless one of those does it |
| `BOTH` | The same as `LOCAL`. **Deprecated, removed in protocol 2.0:** use `LOCAL` |

Every turn reports `+EVT:STT` and `+EVT:REPLY`, whatever the mode.

### NLU JSON

`+NLU:` replies and `+EVT:NLU` events carry one line of JSON: the LLM's reply and the tool calls it would make, reported and not executed.

```json
{"pipe":1,"text":"set the fan to 50 percent","reply":"",
 "tool_calls":[{"id":"t1","name":"control_device","args":{"device_name":"fan","action":"on","level":50,"say":"Done, the fan is now at 50 percent."}}]}
```

Each call's `id` is the module's, `t1`, `t2` and on in the order the LLM made them. `reply` is the text the LLM wrote, which may be empty or its reasoning when it calls tools: it is not what the module would say then. A call to a tool that only changes something can carry `say` among its `args`, the sentence the module speaks once the call has worked.

### Host-defined LLM tools

These are the steps, on either pipeline, using a thermostat tool as the example:

1. Register the tool once. It is saved in flash.

   ```
   AT+TOOLADD="set_thermostat","Set the room thermostat target temperature",{"type":"object","properties":{"temperature_c":{"type":"number"}},"required":["temperature_c"]}
   OK
   AT+PIPEMODE=2,HOST
   OK
   ```

2. A user speaks to pipeline 2, or the host sends `AT+ASK=2,"set the thermostat to 22 degrees"`. Pipeline 1 works the same way.

3. The module forwards the LLM's call:

   ```
   +EVT:TOOLCALL,"t1","set_thermostat",{"temperature_c":22}
   ```

4. The host acts on it and answers within the `AT+HOSTCFG` tool time:

   ```
   AT+TOOLRESULT="t1",{"ok":true,"current_c":26.5}
   OK
   ```

5. The module reports the LLM's reply, and speaks it:

   ```
   +EVT:REPLY,2,"Done. Thermostat is now set to 22 degrees."
   +EVT:DONE,ASK,1
   ```

If the host does not answer in time, the LLM gets `{"error":"The host did not answer"}` and the turn still finishes.

**AI apps can call host tools too.** While the module's [MCP server](MCP_SERVER.md) is on, it offers every host-defined tool to AI apps on the network beside its own. A call arrives as the same `+EVT:TOOLCALL` (its id starts with `mcp_`), and the host answers it the same way. The host can't tell, and need not know, whether the LLM or an AI app asked.

**A tool can also live on the module itself**, with no host: a function in the user's [script](SCRIPTING.md) (`semlab.tool`). The LLM and AI apps see the built-in tools, the host's and the script's side by side.

## Command reference

Every command below has a description, an example, and the reply the module sends back.
- `<pipe>` is `1` or `2` throughout.
- Lines starting with `+EVT:` arrive after the `OK`, as the work progresses.
- Values in the replies are typical. Your device will show its own MAC address, SSID, keys and levels.

### System

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT` | Check the link is alive | `AT` | `OK` |
| `ATE0` / `ATE1` | Turn echo of typed characters off / on (off by default). The arguments of a command that carries a secret (`AT+CREDS`, `AT+WIFI`, `AT+WIFIADD`, `AT+PORTALPIN`) come back as `*` | `ATE1` | `OK` |
| `AT+<cmd>=?` | Show one command's syntax | `AT+VOL=?` | `+VOL:<0-100>`<br>`OK` |
| `AT+CMD?` | List every command with its syntax | `AT+CMD?` | `+CMD:"GMR",""`<br>`+CMD:"VOL","<0-100>"`<br>…<br>`OK` |
| `AT+GMR` | Firmware version, IDF version, build time, build ID and the AT protocol version, then the hardware | `AT+GMR` | `+GMR:"e45f4ba","v6.1","Dec  5 2026 15:10:02","6b3e1f0a2","proto 1.3"`<br>`+GMR:"ESP32-S3-AI-2E","AIVoiceBaseV3"`<br>`OK` |
| `AT+OTA?` | Firmware updates: the state, the firmware running, the release a check found or an install wrote, its notes (or, after `FAILED` and `ROLLED_BACK`, why), and the percent downloaded while `DOWNLOADING` (`-1` otherwise). `NONE` until something happens since the start; `CHECKING`, `DOWNLOADING`, `INSTALLED`, `CONFIRMING` while one runs | `AT+OTA?` | `+OTA:AVAILABLE,"v1.0.0-3-gabc1234","v1.1.0","Faster replies",-1`<br>`OK` |
| `AT+OTA=CHECK` | Look for a newer firmware: the module reads the newest release's list from SemLab's update repository on GitHub, on a task of its own, and compares its version with the one running (releases are `vMAJOR.MINOR.PATCH`; a build without one counts as older than every release). `OK` at once, then `+EVT:OTA` within about 15 s. It never checks by itself. Needs Wi-Fi; error 9 while a check or an install runs | `AT+OTA=CHECK` | `OK`<br>`+EVT:OTA,AVAILABLE,"v1.1.0"` |
| | GitHub can't be reached (a network may not reach every one of GitHub's addresses: the module tries the address it looked up, then twice more after looking the name up again, and this is what remains: try again later) | `AT+OTA=CHECK` | `OK`<br>`+EVT:OTA,FAILED,""`; `AT+OTA?` then `+OTA:FAILED,"v1.0.0","","could not reach GitHub (ESP_ERR_HTTP_CONNECT): try again in a few minutes",-1` |
| `AT+OTA=INSTALL[,CONFIRM]` | Install the release the last check found (`CONFIRM` for one older than the firmware running). The file is downloaded, decrypted as it arrives, checked against the release's list (SHA-256, version) and written to the other firmware slot with the speech engine stopped; its signature is checked against the key that signed the firmware running, and the module restarts into it, keeping every setting. `OK` at once, then `+EVT:OTA,DOWNLOADING` and `INSTALLED` or `FAILED`; either way the module restarts (about a minute on a good network). The new firmware is kept only once its first-start checks pass. Needs Wi-Fi and an idle module; error 9 with nothing to install, an older release without `CONFIRM`, while something runs, or while a new firmware is still on trial | `AT+OTA=INSTALL` | `OK`<br>`+EVT:OTA,DOWNLOADING,"v1.1.0",0`<br>…<br>`+EVT:OTA,INSTALLED,"v1.1.0"` |
| | A file the module refuses: signed with another key, a SHA-256 or version that doesn't match its list, encrypted for another firmware, not encrypted, or built for other chip security (a locked unit's firmware onto a development board or the reverse, or firmware from before 2026-12-11, which doesn't say; refused before anything is written) | `AT+OTA=INSTALL` | `OK`, …, `+EVT:OTA,FAILED,"v1.1.0"`; `AT+OTA?` says why, e.g. `"the update file isn't signed by the key that signed this firmware"`; the module restarts into its own firmware |
| `AT+SYSINFO?` | MAC address, chip revision, uptime (s), last reset reason (`TASK_WDT` means the firmware froze and the watchdog rebooted it), then free and lowest-ever heap in bytes (internal, then PSRAM) | `AT+SYSINFO?` | `+SYSINFO:"84:C7:BB:56:FE:20",2,3600,"POWERON",46187,33164,4325152,4293412`<br>`OK` |
| `AT+STATE?` | Device state, ms spent in it, last active pipeline | `AT+STATE?` | `+STATE:"IDLE",29909,1`<br>`OK` |
| `AT+BAT?` | Battery voltage (mV) and charge (%) | `AT+BAT?` | `+BAT:4170,96`<br>`OK` |
| `AT+TIME?` | Whether the clock is set (1) and the local time. The module has no battery-backed clock, so after every restart it needs Wi-Fi and a time server before it knows the time. Until then the reply is `+TIME:0,""`. | `AT+TIME?` | `+TIME:1,"Saturday, 7 November 2026, 16:32 IST"`<br>`OK` |
| `AT+TZ="<zone>"` | Set the time zone (saved, takes effect at once) as a POSIX TZ string of at most 63 characters. The sign is reversed: `IST-5:30` is 5 hours 30 minutes ahead of UTC. A place name such as `Asia/Kolkata` is refused. `""` restores the default, `IST-5:30`. | `AT+TZ="GMT0BST,M3.5.0/1,M10.5.0"` | `OK` |
| `AT+TZ?` | The time zone | `AT+TZ?` | `+TZ:"IST-5:30"`<br>`OK` |
| `AT+LOCATION="<place>"` | Where the device is (saved, at most 64 characters). Each pipeline's LLM is told this on every turn. `""` clears it. | `AT+LOCATION="Chennai"` | `OK` |
| `AT+LOCATION?` | The saved place, empty if none | `AT+LOCATION?` | `+LOCATION:"Chennai"`<br>`OK` |
| `AT+CMEE=<0\|1\|2>` | Error format for this link: 0 = `ERROR`, 1 = code only, 2 = code and text | `AT+CMEE=1` | `OK` |
| `AT+CMEE?` | Current error format | `AT+CMEE?` | `+CMEE:2`<br>`OK` |
| `AT+EVENTS=<0\|1>[,"<names>"]` | Turn `+EVT` lines off / on for this link. Not saved: every link starts with all events on | `AT+EVENTS=0` | `OK` |
| | With names, the link gets only those events: any of `READY`, `WAKE`, `FOLLOWUP`, `STATE`, `STT`, `NLU`, `TOOLCALL`, `REPLY`, `DONE`, `DEV`, `WIFI`, `ROUTINE`, `OTA`, separated by commas. `AT+EVENTS=1` alone selects every event again | `AT+EVENTS=1,"TOOLCALL,DEV"` | `OK` |
| | A name that is no event | `AT+EVENTS=1,"DEV,NOPE"` | `+CME ERROR:2,"No event 'NOPE'"` |
| `AT+EVENTS?` | Whether events are on, and the names while the link gets only some | `AT+EVENTS?` | `+EVENTS:1,"TOOLCALL,DEV"`<br>`OK` |
| `AT+LOG=<NONE\|ERROR\|WARN\|INFO>` | Log level on the USB console. Release firmware keeps only warnings and errors (lower levels are left out when it is built), so `INFO` shows nothing more than `WARN` there, and it never logs what the user said or the assistant's replies, at any level. There the firmware's own warnings and errors print as a code and their values (`W (4126) #5C0E19A2: 201\|Semicon ACT`), for SemLab's support to read. Every build prints a heartbeat once a minute in words (state and uptime, battery, Wi-Fi, memory), as info lines at the warning level: `ERROR` and `NONE` hide it. The host MCU port carries no log | `AT+LOG=WARN` | `OK` |
| `AT+LOG?` | Current log level | `AT+LOG?` | `+LOG:WARN`<br>`OK` |
| `AT+DIAGLOG?` | The support journal: recent warnings, errors and voice-turn outcomes, kept through restarts, crashes and watchdog resets, and through a power cut except its last 2 minutes. The first line describes this boot: its number, why the module started, how long the run before lasted in seconds (`-1` if unknown) and how many events follow. Each event line, oldest first, gives the boot it happened in, seconds into that boot, the UTC time (empty before the clock was set), `E`, `W` or `I`, how many times in a row it happened, and the text. The portal's support report includes the same. Every level of build keeps it, whatever `AT+LOG` says. In release builds the firmware's own warnings and errors are codes with their values, `#5C0E19A2: 201\|Semicon ACT` (the console shows them the same way), which SemLab's support reads with the release's table; ESP-IDF's own lines and the module's other entries stay in words. | `AT+DIAGLOG?` | `+DIAGLOG:12,"a crash (panic)",7512,3`<br>`+DIAGLOG:11,7380,"2026-11-14T15:02:11Z",E,2,"CloudVoiceManager: Voice turn failed: STT connection failed"`<br>`+DIAGLOG:11,7511,"2026-11-14T15:04:22Z",W,1,"AFE: Ringbuffer of AFE(FEED) is full, ..."`<br>`+DIAGLOG:12,0,"2026-11-14T15:04:40Z",E,1,"Started after a crash (panic); the run before lasted 2 h 5 min"`<br>`OK` |
| `AT+DIAGLOG=CLEAR` | Forget the journal's events and turn counts, once a problem is solved | `AT+DIAGLOG=CLEAR` | `OK` |
| `AT+RST` | Restart | `AT+RST` | `OK`<br>(restart)<br>`+EVT:READY,1.3,"e45f4ba",SOFTWARE` |
| `AT+RESTORE` | Erase every setting (Wi-Fi, keys, pipelines, devices, actions, host-defined LLM tools, the script, the MCP server's switch and token, calibration, the portal PIN and its setup checklist, the chat history) and restart. The web portal offers the same under Settings › About and restart | `AT+RESTORE` | `OK`<br>(restart)<br>`+EVT:READY,1.3,"e45f4ba",SOFTWARE` |

### Wi-Fi

The module stores up to 5 networks. At boot, and whenever the connection drops, it scans and joins the strongest saved network in range, trying the others if that fails. Saved networks that did not show up in the scan (hidden SSIDs) are tried last. If none can be joined, it opens the provisioning access point and keeps retrying in the background (`+EVT:WIFI,FAILED`).

Once connected, the web portal opens at `http://semlab-ai-voice-module.local/` as well as at the IP address that `AT+WIFI?` reports. A second module on the same network answers to `semlab-ai-voice-module-2.local`. `.local` names need mDNS on the client, which some Android phones and some networks lack; the IP address always works. When a network is joined from the provisioning access point while a phone is on it, the access point stays up for another 60 s, so the portal can show the phone the module's new address.

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+WIFISCAN` | List nearby access points: SSID, RSSI (dBm), auth mode | `AT+WIFISCAN` | `+WIFISCAN:"HomeNet",-48,3`<br>`+WIFISCAN:"Office_5G",-67,4`<br>`OK` |
| `AT+WIFI="<ssid>"[,"<password>"]` | Join this network now. It is added to the saved networks only once the connection succeeds; if it fails, the module goes back to its saved networks. | `AT+WIFI="HomeNet","s3cretpass"` | `OK`<br>`+EVT:WIFI,CONNECTING`<br>`+EVT:WIFI,CONNECTED,"192.168.1.42"` |
| `AT+WIFIADD="<ssid>"[,"<password>"]` | Save a network without joining it now, for example the office network while at home. The password is not checked until the module tries the network. Saving a sixth network drops the least recently used one. If the module is not connected, it rescans at once. | `AT+WIFIADD="Office","0ffice-pass"` | `OK` |
| `AT+WIFIFORGET="<ssid>"` | Remove a saved network. A live connection to it stays up until it drops. | `AT+WIFIFORGET="Office"` | `OK`<br>or `+CME ERROR:7,"Network not saved"` |
| `AT+WIFISAVED?` | Saved networks, most recently connected first (names only) | `AT+WIFISAVED?` | `+WIFISAVED:"HomeNet"`<br>`+WIFISAVED:"Office"`<br>`OK` |
| `AT+WIFI?` | State, SSID, IP, RSSI. In `SOFTAP` and `FAILED` states, the SSID and IP are the provisioning access point's (both empty on a unit not finished at the SemLab station, which opens none). | `AT+WIFI?` | `+WIFI:CONNECTED,"HomeNet","192.168.1.42",-52`<br>`OK` |
| `AT+WIFICLEAR` | Forget every saved network and open the provisioning portal | `AT+WIFICLEAR` | `OK`<br>`+EVT:WIFI,SOFTAP` |
| `AT+PORTALPIN="<4-12 digits>"` | Set the web portal's PIN (saved; the portal calls it the Settings lock). The portal always asks for it before anything but Wi-Fi setup can be read or changed. A module comes with the factory PIN `123456`, which the portal asks the owner to change; it can't be chosen as a new PIN (error 9). Every signed-in browser is signed out. It can't be removed: `""` answers error 9. The AT link needs no PIN, so it is the way back in for an owner who forgot it; holding IO0 (BOOT) for 3 s puts it back to `123456` too, and forgets the saved Wi-Fi networks. After 5 wrong PINs the portal refuses sign-in for 60 s, doubling with each further 5 up to 16 minutes; the count is kept through restarts. | `AT+PORTALPIN="2468"` | `OK` |
| `AT+PORTALPIN?` | 1 when the owner has chosen the PIN, 0 while it is the factory PIN `123456` | `AT+PORTALPIN?` | `+PORTALPIN:0`<br>`OK` |
| `AT+NETDIAG?` | Link and playback health since boot, for support. `LINK`: RSSI (dBm), channel, PHY mode, country code, max TX power (dBm), seconds on the current connection (RSSI to max TX power are 0 or empty when not connected). `DROPS`: connections lost, failed join attempts, last disconnect reason code, seconds since then (-1 if none). `AUDIO`: replies played, replies that paused, pauses, replies abandoned because audio stopped arriving. | `AT+NETDIAG?` | `+NETDIAG:LINK,-52,11,"802.11n HT20","IN",20.00,3605`<br>`+NETDIAG:DROPS,1,0,200,3610`<br>`+NETDIAG:AUDIO,12,1,1,0`<br>`OK` |

Common `AT+NETDIAG` disconnect reasons: 15 or 204, handshake timeout (usually a wrong password); 200, signal lost (out of range or the router restarted); 201, network not found; 202, login rejected; 210, unsupported security mode; 211, security below WPA2; 23, enterprise (802.1X) login, which the module does not support.

The module uses 2.4 GHz Wi-Fi only, on channels 1-13 (the India regulatory domain). A phone hotspot must use 2.4 GHz: on iPhone, turn on Maximize Compatibility; on Android, set the hotspot band to 2.4 GHz.

### Voice configuration

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+PIPE=<pipe>,"<wake>",<STT>,"<lang>",<BRAIN>,<TTS>,"<voice>"` | Configure a pipeline: wake word, speech-to-text, language, brain, text-to-speech and voice (see the notes below this table) | `AT+PIPE=1,"Blue Chip",WIT,"en",WIT,SARVAM,"shubh"` | `OK` |
| | Changing the wake word needs a restart | `AT+PIPE=2,"Alexa",WHISPER,"auto",OPENAI,OPENAI,"marin"` | `+PIPE:REBOOT_REQUIRED`<br>`OK` |
| `AT+PIPE?` | Both pipelines' configuration, including the output mode | `AT+PIPE?` | `+PIPE:1,"Blue Chip",OPENROUTER,"auto",OPENROUTER,OPENROUTER,"eve",LOCAL`<br>`+PIPE:2,"Jarvis",WHISPER,"auto",OPENAI,OPENAI,"alloy",LOCAL`<br>`OK` |
| `AT+WAKEWORDS?` | Wake words in flash: name for `AT+PIPE`, model, pipeline using it (0 = none) | `AT+WAKEWORDS?` | `+WAKEWORDS:"Alexa","wn9_alexa",0`<br>`+WAKEWORDS:"Blue Chip","wn9_bluechip_tts2",1`<br>`+WAKEWORDS:"Hi ESP","wn9_hiesp",0`<br>`+WAKEWORDS:"Jarvis","wn9_jarvis_tts",2`<br>…<br>`OK` |
| `AT+VOICES=<SARVAM\|OPENAI\|WIT\|OPENROUTER>[,"<model>"]` | A provider's voices, default first. OpenRouter's are a TTS model's: the one named, or its default model | `AT+VOICES=OPENROUTER,"x-ai/grok-voice-tts-1.0"` | `+VOICES:"eve"`<br>`+VOICES:"ara"`<br>…<br>`OK` |
| `AT+MODEL=<pipe>,<STT\|LLM\|TTS>,"<model>"[,"<voice>"]` | The OpenRouter model a pipeline uses for a role, when that role is on `OPENROUTER` (saved). It must be one `AT+MODELS` lists; `""` is the default. A TTS model takes a voice of its own: the one given, the pipeline's voice if the model has it, or else the model's first. For TTS the reply names the model and voice now in use | `AT+MODEL=1,TTS,"x-ai/grok-voice-tts-1.0"` | `+MODEL:1,TTS,"x-ai/grok-voice-tts-1.0","eve"`<br>`OK` |
| `AT+MODEL?` | Each pipeline's OpenRouter models for STT, LLM and TTS (the default when none is saved). They are used only for the roles on `OPENROUTER` | `AT+MODEL?` | `+MODEL:1,"microsoft/mai-transcribe-2","anthropic/claude-haiku-5.5","x-ai/grok-voice-tts-1.0"`<br>`+MODEL:2,…`<br>`OK` |
| `AT+MODELS=<STT\|LLM\|TTS>` | The OpenRouter models the firmware offers for a role, the default first: each was tested with the module (latency, and for an LLM its tool calls) | `AT+MODELS=LLM` | `+MODELS:"anthropic/claude-haiku-5.5","Claude Haiku 5.5 (Anthropic)"`<br>`+MODELS:"openai/gpt-6-luna","GPT-6 Luna (OpenAI)"`<br>…<br>`OK` |
| `AT+CREDS=<SARVAM\|OPENAI\|WIT\|WEATHER\|SEARCH\|OPENROUTER>,"<key>"[,"<url>"]` | Set a provider key (at most 255 characters, 127 for `WEATHER`, `SEARCH` and `OPENROUTER`) and an optional base URL (at most 127). See [Weather and web search](#weather-and-web-search) for `WEATHER` and `SEARCH`. The OpenAI and Sarvam URLs replace the API host, without a trailing `/v1`. Wit.ai's and OpenRouter's addresses are fixed (`https://api.wit.ai`, `https://openrouter.ai`), so `WIT` and `OPENROUTER` refuse a URL (error 2) | `AT+CREDS=OPENAI,"sk-proj-…"` | `OK` |
| `AT+TRIAL?` | The OpenRouter trial: its state (`NONE`: no trial key; `OWN_KEY`: your own OpenRouter key runs and the trial rests; `ACTIVE`; `LOW`: 20% or less left; `ENDED`: spent, or the key deleted; `PAUSED`: SemLab's budget over every trial is spent), 1 (whether the trial's terms were accepted until protocol 1.8; the trial needs no acceptance now), its credit and what is left in dollars, counted above OpenRouter's $0.50 floor for speech-to-text, so what voice turns can use (-1 until OpenRouter has said), and whether the module can say the trial's end in pipeline 1's voice (1/0: the clip is made while the trial runs). Every pipeline set to OpenRouter runs on the trial, from the first start | `AT+TRIAL?` | `+TRIAL:ACTIVE,1,1.00,0.83,1`<br>`OK` |
| `AT+TRIAL=<ACCEPT\|DECLINE>` | Deprecated in protocol 1.8, removed in 2.0: the trial runs from the first start with nothing to accept. `ACCEPT` does nothing; `DECLINE` is refused (error 9), since your own OpenRouter key (`AT+CREDS`) replaces the trial. Error 9 on a unit without a trial | `AT+TRIAL=ACCEPT` | `OK` |
| | Clear a key | `AT+CREDS=SARVAM,""` | `OK` |
| `AT+CREDS?` | For each provider: key set (1/0), last 4 characters, URL. Keys are never shown in full. | `AT+CREDS?` | `+CREDS:SARVAM,1,"****fqrk","https://api.sarvam.ai"`<br>`+CREDS:OPENAI,1,"****xgcA","https://api.openai.com"`<br>`+CREDS:WIT,1,"****5VC5","https://api.wit.ai"`<br>`+CREDS:WEATHER,1,"****9f2a","https://api.weatherapi.com"`<br>`+CREDS:SEARCH,1,"****c1d0","https://api.tavily.com"`<br>`+CREDS:OPENROUTER,1,"****7e21","https://openrouter.ai"`<br>`OK` |
| `AT+FILLER=<0\|1>[,<pipe>]` | Turn the "please wait" phrases off / on (saved), on one pipeline or on both if `<pipe>` is left out. While a pipeline's are off, no new phrases are made for it, so no TTS calls are spent on them | `AT+FILLER=1,2` | `OK` |
| `AT+FILLER?` | First line: on for either pipeline (1/0), and the custom filler text, empty for the built-in phrases. Then one line per pipeline: samples and ms of all its clips together, source, synced (1 when every phrase is ready), clips held, phrases wanted, and whether it is on. A pipeline with no clip of its current voice and language has source `NONE` and plays no filler: it never uses another voice. | `AT+FILLER?` | `+FILLER:1,""`<br>`+FILLER:1,51064,3191,"CLOUD_TTS (WITAI:wit$Cody)",1,6,6`<br>`+FILLER:2,105876,6617,"CLOUD_TTS (WITAI:wit$British Butler)",1,8,8`<br>`OK` |
| `AT+FILLERTEXT="<text>"` | Speak only these words as filler (at most 63 characters), in place of the built-in phrases. `""` goes back to the built-in phrases. The new phrase is made within about 10 s, or at once with `AT+FILLERSYNC`. | `AT+FILLERTEXT="One moment"` | `OK` |
| `AT+FILLERSYNC[=<pipe>]` | Make the phrases a pipeline lacks now, in its voice, and wait for them: normally this happens in the background after a boot or a change of voice, language or key. Stored phrases cost no TTS call. It also retries a pipeline whose background sync stopped on a failed TTS request. Replies with the samples, ms and number of its clips. Without a pipeline it does both. | `AT+FILLERSYNC=2` | `+FILLERSYNC:2,105876,6617,8`<br>`OK` |
| `AT+VADCFG=<start dBFS>,<silence ms>` | End-of-speech detection: speech-start threshold (-80 to -10) and the silence that ends an utterance (200-3000). Saved. While `AT+AUTOSENS` is on, the start threshold follows the room instead and only the silence time is used. | `AT+VADCFG=-40,600` | `OK` |
| `AT+VADCFG?` | Current endpointing settings | `AT+VADCFG?` | `+VADCFG:-38.0,450`<br>`OK` |
| `AT+FOLLOWUP=<0\|1>[,<window ms>[,<max>]]` | Follow-up listening (saved, on by default). 1: after a voice turn's reply wants an answer, the module plays the chime and listens for it with no wake word. The LLM says a reply wants one with its `ask_user` tool, which both pipelines' LLMs are offered while this is on (in every output mode, but never over MCP). A reply ending in a question mark, such as "Which light, Kitchen Light or Bedroom Light?", counts too, and so does the "please repeat" reply to a turn where nothing was heard. The pipeline's conversation history gives the answer its meaning. The turn goes from `SPEAKING` to `LISTENING` instead of `IDLE`, so commands that need the module idle stay BUSY a little longer. `window` (2000-15000, default 5000) is how long the user has to start speaking, and a longer answer is not cut off. If nobody speaks, the module returns to `IDLE` silently. `max` (1-10, default 3) is how many follow-ups one wake word can chain. Values left out keep their saved setting. `AT+ASK` and `AT+SAY` never open a window. | `AT+FOLLOWUP=1,6000,2` | `OK` |
| `AT+FOLLOWUP?` | On/off, window (ms) and limit | `AT+FOLLOWUP?` | `+FOLLOWUP:1,5000,3`<br>`OK` |
| `AT+BARGEIN=<0\|1>` | Barge-in (saved, on by default). 1: saying either wake word while the module speaks stops the reply and starts a new voice turn on that wake word's pipeline. This applies to voice turns, `AT+ASK` and `AT+SAY`. The host sees `+EVT:WAKE,<pipe>` and `+EVT:STATE,"LISTENING"`, then the interrupted command's `+EVT:DONE` as usual. A reply that says a wake word plays to the end, so the module cannot wake itself. | `AT+BARGEIN=0` | `OK` |
| `AT+BARGEIN?` | On or off | `AT+BARGEIN?` | `+BARGEIN:1`<br>`OK` |

Notes on `AT+PIPE`:
- `<STT>` is `SARVAM`, `WHISPER` or `OPENROUTER`, and `<TTS>` is `SARVAM`, `OPENAI`, `WIT` or `OPENROUTER`. `WHISPER` is OpenAI speech-to-text, which uses the `gpt-transcribe` model; the keyword is kept for compatibility. `OPENROUTER` uses the model `AT+MODEL` sets for the role. Its STT languages are `en`, `hi`, `ta`, `te`, `kn`, `ml`, `mr`, `bn`, `gu`, `pa`, `ur` and `auto`, and its voices are the TTS model's (`AT+VOICES=OPENROUTER`).
- `<BRAIN>` is `OPENROUTER`, `SARVAM` or `OPENAI` on both pipelines. `WIT` STT and `WIT` brain were retired on 2026-11-19 and are refused as out of range; a pipeline saved with either gets that role's factory default when the module starts. `WIT` remains a TTS choice, with the user's own Wit.ai token.
- A `<voice>` of `""` selects the provider's default.
- With `SARVAM` STT and a language of `auto`, the pipeline finds the language of each turn and replies in it, among the languages Sarvam TTS speaks: bn, en, gu, hi, kn, ml, mr, od, pa, ta, te. Any other language fails the turn. The transcript arrives a few hundred ms later than with a fixed language, and the filler phrases stay in English, in the pipeline's voice, whatever language the turn is in. A fixed language is faster, and it suits a product used in one language.
- Factory defaults (fresh flash or `AT+RESTORE`): pipeline 1 is `"Blue Chip",OPENROUTER,"auto",OPENROUTER,OPENROUTER,"eve"` with OpenRouter's default models (`AT+MODEL?`), so one OpenRouter key runs it (a module set up before 2026-12-15 keeps `"en"` and `"en-IN-Dhruv"`, on `microsoft/mai-voice-2.1-flash`); pipeline 2 is `"Jarvis",SARVAM,"unknown",SARVAM,SARVAM,"shubh"`. Both are `LOCAL`.
- The wake word must be one that `AT+WAKEWORDS?` lists, and the two pipelines can't share one.
- **Ready to talk.** After `AT+PIPE`, `AT+MODEL`, or `AT+CREDS` for `SARVAM`, `OPENAI`, `WIT` or `OPENROUTER`, the module opens the connections the two pipelines now use straight away. While it does, the status light breathes yellow; once it is back to the standby colour, every connection is open and the next turn pays no connection time. A provider that was not connected takes about 1-4 s. One that cannot connect flashes the error code instead: 5 if its key is missing or the service refused the key or the account (no credit), 1 otherwise. A turn started meanwhile still works; it only waits for its own connection.

### Weather and web search

Both pipelines can answer questions about the weather, prices and news in `LOCAL` and `BOTH` modes, with your own keys. Each is optional and separate:
- **Weather:** a free key from [WeatherAPI.com](https://www.weatherapi.com/), set with `AT+CREDS=WEATHER,"<key>"` or in the portal.
- **Web search:** a free key from [Tavily](https://www.tavily.com/), set with `AT+CREDS=SEARCH,"<key>"` or in the portal.

A module comes with SemLab's keys for both, built into its firmware, so both work out of the box: SemLab's keys serve each module 100 weather lookups and 20 searches a day, and past that the assistant says they are used up until tomorrow. Your own key replaces SemLab's for that service, with no daily limit (`AT+CREDS?` shows only your own keys). Without either key, the LLM isn't offered that tool and says it can't check. A host tool named `get_weather` or `web_search` takes the place of the built-in one.

Set `AT+LOCATION` so that "what's the weather like?" works without naming a place. With no location saved, the module asks which city. It never guesses from the network address, which often points to the wrong city.

Search answers come from web pages and cover about the last week, so they can be wrong, and sources can disagree. Page text is treated as untrusted. When a request asks for a search and something else, the LLM makes the other calls first and gets the search results after them; once it has the results, it can only word its reply for the rest of the turn (or ask the user a question, with follow-up listening on). So "search for the news, then turn on the light" does both.

The keys are yours, so each service's terms apply to your product. Tavily's terms say a key is for your own use and can't be shared with third parties. Check the current terms before you ship. On 2026-11-07, WeatherAPI's said:
- **Credit.** On the free plan, credit WeatherAPI.com by name or logo wherever the data is used.
- **Disclaimer.** On every plan, show your end users a clear disclaimer. It must convey at least the text below. The module's portal shows the credit and this disclaimer, and a product without the portal must show them another way:

  > Weather information displayed here is provided for general informational purposes only. Forecasts and conditions are probabilistic and may not be accurate for your specific location or time. This data should not be used as the sole basis for decisions involving personal safety, aviation, marine navigation, emergency planning, or other safety-critical activities. Always consult official meteorological services and relevant authorities for decisions where accuracy is critical.
- **Key.** One key serves one application, and it can't be shared with third parties.

### Integration (module as a voice/NLU engine)

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+PIPEMODE=<pipe>,<LOCAL\|HOST\|BOTH>` | Set which tools the pipeline's LLM gets (see [above](#using-the-module-as-a-voicenlu-engine)). Saved. | `AT+PIPEMODE=1,HOST` | `OK` |
| `AT+PIPEMODE?` | Both pipelines' modes | `AT+PIPEMODE?` | `+PIPEMODE:1,HOST`<br>`+PIPEMODE:2,LOCAL`<br>`OK` |
| `AT+NLU=<pipe>,"<text>"` | Run the brain only: the LLM's reply and the tool calls it would make. Nothing is actuated, spoken or remembered. The reply comes before `OK`, after up to 30 s, and other commands get BUSY meanwhile | `AT+NLU=2,"set the fan to 50 percent"` | `+NLU:{"pipe":2,"text":"set the fan to 50 percent","reply":"","tool_calls":[{"id":"t1","name":"control_device","args":{"device_name":"fan","action":"on","level":50,"say":"The fan is set to 50 percent."}}]}`<br>`OK` |
| `AT+ASK=<pipe>,"<text>"[,<speak 0\|1>]` | Run a full turn from text, under the pipeline's mode. Speaks the reply unless `speak` is 0. | `AT+ASK=2,"what is the battery level"` | `OK`<br>`+EVT:STATE,"THINKING"`<br>`+EVT:REPLY,2,"Your battery is at 96 percent."`<br>`+EVT:STATE,"SPEAKING"`<br>`+EVT:STATE,"IDLE"`<br>`+EVT:DONE,ASK,1` |
| `AT+SAY=<pipe>,"<text>"` | Speak text with that pipeline's TTS provider, voice and language | `AT+SAY=2,"Your order is ready"` | `OK`<br>`+EVT:STATE,"SPEAKING"`<br>`+EVT:STATE,"IDLE"`<br>`+EVT:DONE,SAY,1` |
| `AT+LISTEN=<pipe>[,<FULL\|STT\|NLU>]` | Push-to-talk, the same as saying the wake word. `FULL` (default) runs the whole turn. | `AT+LISTEN=1` | `OK`<br>`+EVT:WAKE,1`<br>`+EVT:STATE,"LISTENING"`<br>`+EVT:STT,1,"turn on the kitchen light"`<br>`+EVT:DEV,"Kitchen Light",1`<br>`+EVT:REPLY,1,"Turning on the kitchen light now."`<br>… |
| | `STT` stops after the transcript (dictation) | `AT+LISTEN=2,STT` | `OK`<br>`+EVT:WAKE,2`<br>`+EVT:STATE,"LISTENING"`<br>`+EVT:STT,2,"add milk to the shopping list"`<br>`+EVT:STATE,"IDLE"` |
| | `NLU` stops after the LLM's result, with nothing actuated or spoken | `AT+LISTEN=1,NLU` | `OK`<br>`+EVT:WAKE,1`<br>`+EVT:STT,1,"dim the lights to 30"`<br>`+EVT:NLU,{"pipe":1,…}`<br>`+EVT:STATE,"IDLE"` |
| `AT+REPLY="<text>"` | **Deprecated, removed in protocol 2.0.** No turn waits for one since 2026-11-19: pipeline 1 in HOST mode used to hand the host its intent and speak the host's `AT+REPLY`. Kept, so a host that still sends it gets this error rather than an unknown command | `AT+REPLY="hello"` | `+CME ERROR:7,"No turn is waiting for a reply"` |
| `AT+TOOLRESULT="<id>",<{json}\|"text">` | Answer an `+EVT:TOOLCALL` (result up to 900 characters). Accepted even while another command runs. | `AT+TOOLRESULT="t1",{"ok":true,"current_c":26.5}` | `OK` |
| `AT+CANCEL` | Abandon the current turn (capture, cloud request, host wait, speech) | `AT+CANCEL` | `OK`<br>`+EVT:STATE,"IDLE"` |
| `AT+CHATCLR` | Forget both pipelines' conversations. During a turn it takes effect as the turn ends. The portal's Clear (Recent chats) does the same | `AT+CHATCLR` | `OK` |
| `AT+PROMPT=[<pipe>,]"<text>"` | Set a pipeline's personality: who its assistant is and how it talks, such as "You are a formal, professional assistant. Be precise and courteous." (`""` restores the default). Each pipeline keeps its own. Without a pipeline it is pipeline 2's. This also clears that pipeline's conversation. On every turn the module adds two sections after the personality, custom or default. The first is the rules for a spoken reply: plain text with no markdown or emojis, 1 to 2 sentences unless the personality asks for another length, in the personality's tone. The second is a short section of notes under the heading "Device notes, never to be read out": the date, time and place (`AT+LOCATION`), and the rule for live facts while a weather or search key is set. Neither counts towards the personality's length, so a personality needs no rules of its own about formatting. On an OpenAI voice (`AT+PIPE` TTS `OPENAI`), a custom personality also sets how the voice sounds: its tone, emotion and pace, such as "Speak warmly, with a smile in your voice." The other voices can't be told how to sound, so there the personality is heard in the words alone. A reply that ends in a question mark opens the mic (`AT+FOLLOWUP`), so check that a custom personality doesn't make the LLM end its replies with offers such as "Anything else?". The prompt can be up to 1024 characters, but the whole line is limited to 1024, so about 1010 characters fit in practice. | `AT+PROMPT="You are Chef Bot, a kitchen assistant. Answer in one short sentence."` | `OK` |
| `AT+PROMPT?` | Each pipeline's custom prompt, and 1 if the built-in default is in use | `AT+PROMPT?` | `+PROMPT:1,"",1`<br>`+PROMPT:2,"You are Chef Bot…",0`<br>`OK` |
| `AT+HOSTCFG=<reply ms>,<tool ms>` | How long a turn waits for each `AT+TOOLRESULT` (`<tool ms>`, 0-30000). `<reply ms>` is **deprecated, removed in protocol 2.0**: it was the wait for `AT+REPLY`, which no turn makes now; it is still accepted, saved and reported, and changes nothing | `AT+HOSTCFG=5000,8000` | `OK` |
| `AT+HOSTCFG?` | Current wait times | `AT+HOSTCFG?` | `+HOSTCFG:3000,5000`<br>`OK` |
| `AT+HOSTPORT=<0\|1>[,<tx>,<rx>[,<baud>]]` | Switch the host port off or on: the UART a host MCU sends AT commands on (see the top of this page). Saved, and **takes effect at the next restart** (`AT+RST`). Without pins it keeps the saved ones, GPIO 43 (TXD, the module sends) and 44 (RXD, the module receives) at first, or 17 and 18 on a module that saved its port before protocol 1.10. GPIO 43 can only be the module's TX and 44 only its RX. The speed is 9600-921600 baud, 115200 at first. | `AT+HOSTPORT=1` | `OK` |
| | Other pins and a low speed, for a software serial port on a small board | `AT+HOSTPORT=1,41,42,9600` | `OK` |
| | Refused, with the reason: a pin a device uses, a pin the user's script holds for its serial port, a pin that is not on the headers, GPIO 43 as RX or 44 as TX, or the same pin twice. Remove the device first. | `AT+HOSTPORT=1,4,5` | `+CME ERROR:2,"GPIO 4 is used by the device 'light'"` |
| | From the moment the port is saved its pins are kept from devices, and the pins of a port that is still running stay kept until the restart | `AT+DEVADD="Pump",17,OUT` | `+CME ERROR:2,"GPIO 17 is kept for the host MCU port (AT+HOSTPORT)"` |
| `AT+HOSTPORT?` | The saved setting: on, TX pin, RX pin, speed. Then 1 if the port takes commands now, which follows the setting saved before the last restart | `AT+HOSTPORT?` | `+HOSTPORT:1,17,18,115200,0`<br>`OK` |
| `AT+TOOLADD="<name>","<description>",{<JSON Schema>}` | Add or replace a tool the LLM can call on the host (at most 8, saved). Name up to 64 characters, description 1-300, not the name of a built-in tool: `control_device`, `read_device`, `get_module_status`, `set_rgb_led`, `set_speaker_volume`, `emergency_stop`, `run_action`, `stop_action`, `get_date_info`, `get_weather`, `web_search`, `ask_user` or `speak`, offered now or not, and not the name of a tool the module's script defines (error 2). The schema can be up to 1024 characters but must fit on the line with the rest of the command. | `AT+TOOLADD="set_thermostat","Set the room thermostat target temperature",{"type":"object","properties":{"temperature_c":{"type":"number"}},"required":["temperature_c"]}` | `OK` |
| | When the LLM uses it (either pipeline, in any mode) | `AT+ASK=2,"set the thermostat to 22 degrees"` | `OK`<br>`+EVT:TOOLCALL,"t1","set_thermostat",{"temperature_c":22}`<br>(host sends `AT+TOOLRESULT`)<br>`+EVT:REPLY,2,"Done. Thermostat is now set to 22 degrees."`<br>`+EVT:DONE,ASK,1` |
| `AT+TOOL?` | Registered host tools: name, description, parameters | `AT+TOOL?` | `+TOOL:"set_thermostat","Set the room thermostat target temperature",{"type":"object","properties":{"temperature_c":{"type":"number"}},"required":["temperature_c"]}`<br>`OK` |
| `AT+TOOLDEL="<name>"` | Remove a host tool | `AT+TOOLDEL="set_thermostat"` | `OK` |
| `AT+MCP=<0\|1>` | Switch the module's MCP server off or on (saved; off by default). Switching it on makes an access token if there is none, and then the reply carries it (`+MCPTOKEN`): the whole token is shown only where it is made. AI apps on the same network can then use the module's tools at `http://<ip>/mcp` with that token: see [MCP_SERVER.md](MCP_SERVER.md). | `AT+MCP=1` | `+MCPTOKEN:"584f5a88c460d90c266a79640c7a5019"`<br>`OK` |
| `AT+MCP?` | Whether the MCP server is on, and its address | `AT+MCP?` | `+MCP:1,"http://192.168.0.42/mcp"`<br>`OK` |
| `AT+MCPTOKEN?` | The MCP access token's last four characters, to tell tokens apart (empty before the server was first switched on). The whole token is only in the reply that made it, so nobody reading the module later can take it | `AT+MCPTOKEN?` | `+MCPTOKEN:"****5019"`<br>`OK` |
| `AT+MCPTOKEN=NEW` | Replace the token and show the new one, this once: clients holding the old one get 401 | `AT+MCPTOKEN=NEW` | `+MCPTOKEN:"9b1e…"`<br>`OK` |

The text of `AT+ASK`, `AT+SAY`, `AT+NLU` and `AT+REPLY` is 1-500 characters. `AT+REPLY` also accepts `""`.

### Audio

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+VOL=<0-100>` | Speaker volume (saved) | `AT+VOL=80` | `OK` |
| `AT+VOL?` | Current volume | `AT+VOL?` | `+VOL:80`<br>`OK` |
| `AT+MICG=<0-37.5>` | Fixed microphone gain in dB (saved), used while `AT+AUTOSENS` is off. Rounded down to a gain step of the ADC: 0 to 33 in 3 dB steps, then 34.5, 36 and 37.5. While `AT+AUTOSENS` is on it is refused with error 9 (not allowed), because the module sets the gain itself. | `AT+MICG=30` | `OK` |
| `AT+MICG?` | The saved fixed mic gain. `AT+AUTOSENS?` shows the gain in use. | `AT+MICG?` | `+MICG:30.0`<br>`OK` |
| `AT+AUTOSENS=<0\|1>[,<margin dB>]` | Adaptive sensitivity (saved, on by default). 1: the mic gain and the speech thresholds follow the room's noise level, so distant talkers are heard and background noise does not hold a turn open. 0: the fixed gain of `AT+MICG` and the thresholds of `AT+VADCFG`. The margin (3-20 dB, default 8) is how far over the room's quiet level speech must be to start an utterance, measured after the module's noise suppression, which takes out most of a fan's or air conditioner's steady noise: lower hears quieter, more distant talkers, higher ignores more noise. Any voice may start a turn, not only the user's. | `AT+AUTOSENS=1,6` | `OK` |
| `AT+AUTOSENS?` | Mode, margin, mic gain in use (dB), then in dBFS at the speech detector (after noise suppression while adaptive sensitivity is on): the room's quiet level, its loud moments (the 90th percentile of the last 10 s), the level that starts an utterance, and the lowest level that keeps one going (floor + margin / 2; during a turn the talker's own level raises it) | `AT+AUTOSENS?` | `+AUTOSENS:1,8.0,37.5,-38.2,-33.6,-30.2,-32.6`<br>`OK` |
| `AT+REFG=<0-36>` | AEC reference gain in dB. `AT+REFCAL` measures it. | `AT+REFG=6` | `OK` |
| `AT+REFG?` | Current reference gain | `AT+REFG?` | `+REFG:3.0`<br>`OK` |
| `AT+PAGAIN=<6-32>` | Amplifier gain used for output gain staging. Re-measures the AEC reference, and replies with PA dB, DAC dB at volume 100, and the new ref dB (-1 if the re-measure failed). | `AT+PAGAIN=11.5` | `+PAGAIN:11.5,-7.2,6`<br>`OK` |
| `AT+PAGAIN?` | PA gain (default 11.5), then the DAC level at volume 100 | `AT+PAGAIN?` | `+PAGAIN:11.5,-7.2`<br>`OK` |
| `AT+AUDIO?` | Volume, saved fixed mic dB, ref dB, PA dB | `AT+AUDIO?` | `+AUDIO:100,30.0,3.0,11.5`<br>`OK` |

### Devices and LED

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+DEV?` | All devices: name, GPIO, mode, active level, value (on/off, PWM %, input level or mV). A pin group adds a sixth field with all its pins; its GPIO field is its first pin. A built-in sensor's mode is its type (`DHT22`), its active level its I2C address in decimal (0 for the others), and its value its first reading (°C for temperature), or `""` while it has none or has no number (an ultrasonic sensor with nothing within 4 m); a two-pin sensor adds its pins. | `AT+DEV?` | `+DEV:"Kitchen Light",4,OUT,1,0`<br>`+DEV:"Ceiling Fan",6,PWM,1,65`<br>`+DEV:"Drive Speed",12,PWM,1,70,"12+13+14+15"`<br>`+DEV:"Room",13,DHT22,0,24.6`<br>`+DEV:"Climate",41,BME280,118,"","41+42"`<br>`OK` |
| | A [device on the host MCU](#devices-on-the-host-mcu) has `HOST` in place of the GPIO and the type `OUT`, `PWM`, `IN` or `VALUE`. An input's value is what the host last reported, or `""` while it has no current value, and a `VALUE` adds its unit as a sixth field | `AT+DEV?` | `+DEV:"Pump",HOST,OUT,1,0`<br>`+DEV:"Tank level",HOST,VALUE,1,61.25,"%"`<br>`+DEV:"Hatch",HOST,IN,1,""`<br>`OK` |
| `AT+DEVADD="<name>",<gpio>,<OUT\|PWM\|IN\|ADC\|sensor type>[,<active\|I2C address>]` | Add a device, or replace one with the same name or on one of the same GPIOs. The module holds up to 16 devices, of which at most 8 PWM outputs (the chip's 8 PWM channels; a pin group uses one); beyond that the command fails with error 2 and the reason. `<active>` for outputs: 1 = active high, 0 = active low. An active-low PWM output is inverted: its pin is low for the duty and high at 0%. A configuration the hardware can't run is refused with error 2 and the reason, such as ADC on a pin outside GPIO 1-10. | `AT+DEVADD="Porch Light",12,OUT` | `OK` |
| | `<active>` for inputs: 1 = pull-up, 0 = pull-down, 2 = floating. For `ADC`: 0 = 0-3.1 V scale, 1 = 0-0.95 V. Readings use the chip's factory calibration. A voltage above the scale reads as its top. | `AT+DEVADD="Door Sensor",13,IN,1` | `OK` |
| | ADC outside GPIO 1-10 (the ADC1 pins; ADC2 is shared with Wi-Fi) | `AT+DEVADD="Tank Level",12,ADC,0` | `+CME ERROR:2,"GPIO 12: ADC works on GPIO 1-10 only"` |
| | A **pin group**: an output on up to 8 GPIOs joined by `+`, which always switch together with the same level, such as four motor drivers' speed inputs. An on/off group's pins change in one register write; a PWM group's pins carry one PWM signal (one LEDC channel), so they are identical and it uses one of the 8 PWM channels. Everything that drives the device (voice, LLM, actions, `AT+DEVSET`, the portal) drives every pin. Inputs take one pin. | `AT+DEVADD="Drive Speed",12+13+14+15,PWM` | `OK` |
| | A **built-in sensor** (see below): its type in place of the mode. `DHT11`, `DHT22` and `DS18B20` take their data pin. | `AT+DEVADD="Room",13,DHT22` | `OK` |
| | `ULTRASONIC` takes the trigger pin, then the echo pin | `AT+DEVADD="Tank",15+17,ULTRASONIC` | `OK` |
| | An I2C sensor takes SDA, then SCL, and its address in place of `<active>` (`0x77` or `119`); without one, its default. Every I2C sensor shares the same two pins, at its own address. | `AT+DEVADD="Light Level",41+42,BH1750,0x5C` | `OK` |
| | An address the chip can't have, a second pair of I2C pins, two chips at one address, or the wrong number of pins is refused with the reason | `AT+DEVADD="Climate",41+42,BME280,0x38` | `+CME ERROR:2,"a BME280 is at 0x76 or 0x77"` |
| `AT+DEVADD="<name>",HOST,<OUT\|PWM\|IN\|VALUE>[,"<unit>"]` | Add a [device on the host MCU](#devices-on-the-host-mcu): one your own board drives or reads. `OUT` is an on/off output, `PWM` a level of 0-100, `IN` a digital input, `VALUE` a number with an optional unit of up to 7 characters. Replaces a device with the same name. | `AT+DEVADD="Pump",HOST,OUT` | `OK` |
| | A value with a unit | `AT+DEVADD="Tank level",HOST,VALUE,"%"` | `OK` |
| | A built-in sensor can't be on the host: the module reads those itself. Report the number as a `VALUE` instead | `AT+DEVADD="Room",HOST,DHT22` | `+CME ERROR:2,"A host device's type is OUT, PWM, IN or VALUE"` |
| `AT+DEVDEL="<name>"` | Remove a device. Its pin stops driving (a PWM pin stops pulsing) and becomes an input with a weak pull toward the old output's off level: down for active high, up for active low, none for an input. Whatever is still wired to it stays off. | `AT+DEVDEL="Porch Light"` | `OK` |
| `AT+DEVSET="<name>",<value>` | Drive an output: `OUT` takes 0, 1 or `TOGGLE` | `AT+DEVSET="Kitchen Light",TOGGLE` | `+DEVSET:"Kitchen Light",1`<br>`OK`<br>`+EVT:DEV,"Kitchen Light",1` |
| | `PWM` takes a duty of 0-100 or `TOGGLE` | `AT+DEVSET="Ceiling Fan",50` | `+DEVSET:"Ceiling Fan",50`<br>`OK`<br>`+EVT:DEV,"Ceiling Fan",50` |
| | An input can't be driven | `AT+DEVSET="Door Sensor",1` | `+CME ERROR:9,"'Door Sensor' is an input"` |
| `AT+DEVCONTROL=<json>` | What `AT+DEVSET` can't do: switch an output for a while, switch it later, or blink it. Takes the assistants' `control_device` arguments as one JSON object: `device_name`; `action` `on`, `off`, `toggle` or `blink`; `level` (0-100, with `on`, dimmable outputs only); `after_seconds` (switch later) or `for_seconds` (switch now, then back when the time is up; a level goes back to the level it had), 1-86400; `count` (1-20) and `pulse_ms` (100-10000) with `blink`, or `for_seconds` up to 120 for a blink of one flash a second. The reply is the tool's answer. A timer that hasn't fired is forgotten if the module restarts | `AT+DEVCONTROL={"device_name":"Pump","action":"on","for_seconds":60}` | `+DEVCONTROL:{"device":"Pump","switches_back":"off","in_seconds":60,"state":"on"}`<br>`OK`<br>`+EVT:DEV,"Pump",1`<br>(60 s later) `+EVT:DEV,"Pump",0` |
| | A blink | `AT+DEVCONTROL={"device_name":"Porch Light","action":"blink","count":3}` | `+DEVCONTROL:{"device":"Porch Light","doing":"blink","flashes":3,"each_on_ms":250,"state":"on"}`<br>`OK` |
| | A refusal carries the tool's reason: error 7 for a device that isn't there (naming the devices), 9 for an input, 2 for arguments it refused | `AT+DEVCONTROL={"device_name":"Pump","action":"off","level":30}` | `+CME ERROR:2,"level goes with action on"` |
| `AT+ESTOP` | The emergency stop, the same as asking the assistant for one: every running action, timer and blink and the script stop, every output switches off (a host board's too, as `+EVT:DEV` events), and the status light goes off. Never refused, during a voice turn too | `AT+ESTOP` | `OK`<br>`+EVT:DEV,"Kitchen Light",0`<br>`+EVT:DEV,"Ceiling Fan",0` |
| `AT+DEVREAD="<name>"` | Value, then the raw pin level | `AT+DEVREAD="Door Sensor"` | `+DEVREAD:"Door Sensor",1,1`<br>`OK` |
| | A host input: the level or value the host last reported. Without a current one, error 11 with the reason | `AT+DEVREAD="Tank level"` | `+DEVREAD:"Tank level",{"value":61.25,"unit":"%","age_ms":4200}`<br>`OK` |
| | | `AT+DEVREAD="Hatch"` | `+CME ERROR:11,"the host MCU has not reported 'Hatch' since the module started"` |
| `AT+DEVPUB="<name>",<value>[,<valid s>]` | The host reports one of its inputs: `0` or `1` for an `IN` device, any number for a `VALUE`. The value counts for 300 s, or for the time given (0-86400 s; 0 = until the next report), then the input has no value again. Not saved: after a restart every host input waits for its first report. Accepted at any time, also while another command or a voice turn runs. | `AT+DEVPUB="Tank level",61.25` | `OK` |
| | A value that stays until the next report | `AT+DEVPUB="Hatch",1,0` | `OK` |
| | Only an input on the host takes a value | `AT+DEVPUB="Pump",1` | `+CME ERROR:9,"'Pump' is not an input on the host MCU"` |
| | A built-in sensor, or an analog input with a scale: its reading as JSON, each key carrying its unit, and how old it is (ms). A scaled input adds its unit and voltage. | `AT+DEVREAD="Climate"` | `+DEVREAD:"Climate",{"temperature_c":24.1,"humidity_pct":58.3,"pressure_hpa":1008.4,"age_ms":420}`<br>`OK` |
| | A sensor with no reading answers error 11 with the reason, naming the sensor, its pins and the cause. No value is ever made up. | `AT+DEVREAD="Room"` | `+CME ERROR:11,"the DHT22 'Room' on GPIO 13: no reply, or part of one (check its wiring and pull-up)"` |
| `AT+DEVSCALE="<name>",<mv1>,<value1>,<mv2>,<value2>[,"<unit>"]` | Give an `ADC` input a straight-line scale: it reads `<value1>` at `<mv1>` and `<value2>` at `<mv2>` (0-3300 mV), clamped between them, in `<unit>` (up to 7 characters). The points may run downwards. Voice, the LLM and `AT+DEVREAD` then give the value; `AT+DEV?` still gives millivolts. | `AT+DEVSCALE="Soil",2800,0,1200,100,"%"` | `OK` |
| `AT+DEVSCALE="<name>"` | Remove the scale | `AT+DEVSCALE="Soil"` | `OK` |
| `AT+DEVSCALE?` | Every scaled input | `AT+DEVSCALE?` | `+DEVSCALE:"Soil",2800,0,1200,100,"%"`<br>`OK` |
| `AT+DEVSTATES="<name>",<AUTO\|OPEN\|PRESSED\|MOTION\|ON>[,<reversed 0\|1>]` | What a digital input's level means, so voice, the LLM and MCP say "the door is open" rather than a level: `OPEN` open or closed, `PRESSED` pressed or released, `MOTION` motion or no motion, `ON` on or off. `AUTO` (every input at first) takes it from the name: a door, gate or window is `OPEN`, a button or bell `PRESSED`, a PIR or motion sensor `MOTION`, anything else `ON`. Which level is open follows the usual wiring: a door's reed switch to GND with a pull-up (or none) is open when high, with a pull-down open when low; a button to GND is pressed when low; a PIR module is high on motion. Reversed `1` flips it, for wiring the other way (saved) | `AT+DEVSTATES="Back Door",OPEN,1` | `OK` |
| | Not a digital input | `AT+DEVSTATES="fan",OPEN` | `+CME ERROR:9,"'fan' is not a digital input"` |
| `AT+DEVSTATES?` | Every digital input: the meaning chosen, the one in use, reversed, and what it says now (`""` for a host input with no current value) | `AT+DEVSTATES?` | `+DEVSTATES:"door sensor",AUTO,OPEN,0,"closed"`<br>`OK` |
| `AT+I2CSCAN=<sda>+<scl>` | List the I2C addresses that answer, with the sensors that may live there: on two free pins, or on the I2C sensors' own pins. Error 11 with the reason when it can't scan (pins of another device, a second pair while I2C sensors use the bus, SDA or SCL held low). | `AT+I2CSCAN=41+42` | `+I2CSCAN:0x23,"BH1750"`<br>`+I2CSCAN:0x76,"BME280 or BMP280"`<br>`OK` |
| `AT+LED=<r>,<g>,<b>[,<brightness 0-100>]` | Set the RGB LED colour. In `AUTO` mode the status light repaints it at the next state change, and at the next warning tick while one is shown; use `HOST` mode to keep it. A voice or LLM LED command instead sets the colour the LED returns to when idle, until a restart | `AT+LED=255,80,0,50` | `OK` |
| `AT+LED?` | Colour and brightness (%) | `AT+LED?` | `+LED:255,80,0,50`<br>`OK` |
| `AT+LEDBLINK=<r>,<g>,<b>[,<count>[,<on ms>[,<off ms>]]]` | Blink 1-20 times (on/off 50-5000 ms each) | `AT+LEDBLINK=0,200,255,3,200,200` | `OK` |
| `AT+LEDFX=<BREATHE\|RAINBOW>[,<seconds>[,<r>,<g>,<b>]]` | Run a light effect for 1-60 s (10 by default), then go back to what the light showed. `BREATHE` fades a colour in and out; without one it breathes the colour showing, or white when the light is off | `AT+LEDFX=BREATHE,15,255,0,140` | `OK` |
| | `RAINBOW` passes through red, orange, yellow, green, cyan, blue and purple, and takes no colour | `AT+LEDFX=RAINBOW,20` | `OK` |
| | `AT+LED=`, `AT+LEDBLINK=`, a wake word or an error ends an effect early | `AT+LEDFX=RAINBOW,5,255,0,0` | `+CME ERROR:1,"RAINBOW takes no colour"` |
| `AT+LEDMODE=<AUTO\|HOST>` | `HOST`: the status light (below) no longer draws on the LED. Every boot starts in `AUTO`. | `AT+LEDMODE=HOST` | `OK` |
| `AT+LEDMODE?` | Current LED mode | `AT+LEDMODE?` | `+LEDMODE:HOST`<br>`OK` |

**Built-in sensors.** The module reads these itself. Each is read at its own rate in the background, so `AT+DEVREAD`, voice and the LLM answer at once with the last reading and its age. After 3 failed reads in a row a sensor has no reading, its error says why, and a warning goes to the support journal (`AT+DIAGLOG?`), once until it reads again. Asking by voice: either pipeline answers "what's the temperature" or "what's the humidity" from every sensor that measures it, and any sensor by its name ("what does Tank read").

| Type | Pins | Readings | Read every | Wiring |
| :--- | :--- | :--- | :--- | :--- |
| `DHT11`, `DHT22` (AM2302) | data | `temperature_c`, `humidity_pct` | 2 s | A 10 kΩ pull-up to 3.3 V (most modules have one). The first reading comes within about 4 s of adding the sensor. |
| `DS18B20` | data | `temperature_c` | 1 s | Powered from its VDD pin (not parasite power), a 4.7 kΩ pull-up to 3.3 V, one probe per pin. A probe that reads 85 °C right after power-up is not believed. |
| `ULTRASONIC` (HC-SR04) | trigger + echo | `distance_cm`, 2-400 cm | 0.1 s | The echo pin of a 5 V HC-SR04 needs a divider to 3.3 V (1 kΩ and 2 kΩ), or use a 3.3 V part (HC-SR04P, RCWL-1601). Nothing within 4 m is a reading, not a fault: `"distance_cm":null,"nothing_within_cm":400`, which is above every limit in an action. An echo pin that never moves, or a pulse under 50 µs (noise), is an error. |
| `BME280` | SDA + SCL | `temperature_c`, `humidity_pct`, `pressure_hpa` | 1 s | Address 0x76 (default) or 0x77. A chip that turns out to be a BMP280 is refused with that reason. |
| `BMP280` | SDA + SCL | `temperature_c`, `pressure_hpa` | 1 s | 0x76 (default) or 0x77 |
| `AHT20` (also AHT10) | SDA + SCL | `temperature_c`, `humidity_pct` | 2 s | 0x38 (default) or 0x39 |
| `SHT3X` (SHT30/31/35) | SDA + SCL | `temperature_c`, `humidity_pct` | 1 s | 0x44 (default) or 0x45 |
| `SHT4X` (SHT40/41/45) | SDA + SCL | `temperature_c`, `humidity_pct` | 1 s | 0x44 (default), 0x45 or 0x46 |
| `BH1750` | SDA + SCL | `light_lux` | 1 s | 0x23 (default) or 0x5C |

All I2C sensors share one bus at 100 kHz on the two pins the first one names, with the chip's weak internal pull-ups on; breakout boards bring their own. Readings are rounded: one decimal (none for light). Any device with a reading counts as an input: it can't be driven.

#### Devices on the host MCU

A host device is hardware on your own board that the module treats as one of its devices. You name it once with `AT+DEVADD="<name>",HOST,<kind>`; from then on voice commands on both pipelines, the LLM, AI apps over MCP, the portal and [actions](#actions) use it like a device on the module's own pins. The module touches no pin for it.

| Kind | The module | The host |
| :--- | :--- | :--- |
| `OUT`, `PWM` | Keeps the state, and sends `+EVT:DEV,"<name>",<value>` at every change, whatever caused it | Switches its hardware to the value |
| `IN`, `VALUE` | Answers "is the hatch open", `read_device` and action conditions from the last report | Sends `AT+DEVPUB="<name>",<value>` when the value changes, and again before it gets old |

```
AT+DEVADD="Pump",HOST,OUT                    (once: saved)
AT+DEVADD="Tank level",HOST,VALUE,"%"
AT+DEVPUB="Tank level",61.25                 (every minute, or when it changes)
   ... "Blue Chip, turn on the pump" ...
+EVT:DEV,"Pump",1                            (the host switches its relay on)
   ... "Blue Chip, what is the tank level" ... the module says "Tank level is 61.25 percent"
```

- **An old value is no value.** A report counts for 5 minutes unless the host gives another time. After that the input reads as "no value" with the reason, exactly as a sensor that stopped answering does: the module never passes off a value from a host that went quiet as the present one. Report more often than the time a value counts for.
- **The module can't see whether the host acted.** `+EVT:DEV` is sent once and not acknowledged. After the host restarts it should read `AT+DEV?` and set its outputs to the states listed, and report its inputs.
- **An emergency stop** ("Blue Chip, emergency stop", the `emergency_stop` tool, `AT+ESTOP`, the portal's Stop everything, a script's `semlab.estop()`) sets every host output to 0 like the others, as `+EVT:DEV` events. A host that drives something dangerous must obey them.
- **A custom voice command** is an [action](#actions) whose step sets a host device: "Blue Chip, take a photo" runs an action named "Take a Photo", and the host sees `+EVT:DEV,"Camera",1`. A [host tool](#host-defined-llm-tools) does the same with an answer from the host.
- **Limits.** Host devices count towards the 16 devices. They use no PWM channel and no pin. An action can't wait on a `VALUE`'s millivolts (it has none): use `{"dev":"Tank level","of":"value","above":90}`; a trigger on it re-arms once the value is back past the limit by 2 % of the value.

**The status light** (`AUTO` mode) shows what the module is doing, how each voice turn ended and standing problems. The full legend is on the portal's Status light page.
- **States:**
  - Idle: the standby colour, steady. Yellow, breathing, right after a change of pipeline or key, until the connections it needs are open.
  - Listening: cyan (pipeline 1) or purple (pipeline 2), steady. It follows your voice once speech starts streaming to the provider, and breathes in a follow-up window.
  - Thinking: yellow, breathing. Breathing fast while a busy service is asked again (it refused for a moment, HTTP 429), which adds about 1-3 s. White while waiting for this host's `AT+TOOLRESULT`.
  - Speaking: green, following the reply.
  - Installing a firmware update: white, blinking on and off each second, over everything else, until the restart. Don't unplug the module then.
  - Not finished at the SemLab station (no serial or no trial key: a unit that should never have left the factory): red, steady, where it would start, wait or set up Wi-Fi, and no setup hotspot.
- **When a turn ends:**
  - White blinks, shown twice: 1 nothing heard, 2 no words came back. After 2 the module says "please repeat" while they show, and listens for the answer once they end.
  - A long red, then 1-5 short red, shown twice, for an error: 1 Wi-Fi or internet, 2 speech-to-text, 3 understanding, 4 the spoken reply, 5 setup (a key, credit or setting, or the OpenRouter trial has ended).
- **While idle,** a tick every 5 s: blue, Wi-Fi lost; red, an assistant can't run; yellow, battery low; white, the OpenRouter trial's credit is nearly spent (`+EVT:TRIAL,LOW`).
- **Colours on this LED.** Its green is about 3 times as bright as its red, so an RGB value looks different on it than on a screen: `AT+LED=255,120,0` is yellow, not amber, and equal values look light blue. The status light and the named colours of the voice commands are corrected for it: yellow is `255,110,0`, orange `255,40,0`, cyan `0,255,90`, purple `255,0,140`, white `255,165,80`.
- **Priority:** a blink or an effect from `AT+LEDBLINK`, `AT+LEDFX`, a voice command, an AI app or the portal finishes before the status light draws again. Effects always end by themselves: in the status light, breathing means the module is working, so no effect stays on.

### Actions

An action is a named list of steps on the devices above: switch or set outputs, wait, wait for an input. Either pipeline's LLM runs it when asked for it by name or in words that mean it ("Blue Chip, move forward"), an input can start it, and `AT+ROUTINERUN`, MCP or the portal run it. The portal calls them Actions; the commands call them routines. At most 16, of up to 24 steps each.

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+ROUTINE?` | Every action: name, number of steps, state. `RUNNING`; `OFF` when switched off; `BROKEN` when a device it names was removed or changed kind (it can't run until the device comes back or the action is edited); `IDLE` otherwise. | `AT+ROUTINE?` | `+ROUTINE:"Move Forward",7,RUNNING`<br>`+ROUTINE:"Good Night",2,IDLE`<br>`OK` |
| `AT+ROUTINEGET="<name>"` | One action as JSON (below) | `AT+ROUTINEGET="Turn Left"` | `+ROUTINEGET:{"name":"Turn Left","steps":[{"dev":"Right Motor","set":1},{"wait":800},{"dev":"Right Motor","set":0}]}`<br>`OK` |
| `AT+ROUTINESET=<json>` | Add an action, or replace the one with the same name (saved). The whole line holds at most 1024 characters; the portal saves longer ones. A bad action is refused with error 2 and the reason. | `AT+ROUTINESET={"name":"Turn Left","steps":[{"dev":"Right Motor","set":1},{"wait":800},{"dev":"Right Motor","set":0}]}` | `OK` |
| | A device it names doesn't exist, or can't do the step | `AT+ROUTINESET={"name":"Spin","steps":[{"dev":"Door Sensor","set":1}]}` | `+CME ERROR:2,"Spin: 'Door Sensor' is an input, so a step can't switch it"` |
| `AT+ROUTINEDEL="<name>"` | Remove an action (stopping it if it runs) | `AT+ROUTINEDEL="Turn Left"` | `OK` |
| `AT+ROUTINERUN="<name>"[,"<name>"…]` | Run an action, or up to 4 in order as one chain. `OK` comes once the first steps have happened; the rest is reported by `+EVT:ROUTINE`. An action that drives one of the same outputs as a running one stops that one first. | `AT+ROUTINERUN="Move Forward","Turn Left"` | `OK`<br>`+EVT:DEV,"Left Motor",1`<br>…<br>`+EVT:ROUTINE,"Move Forward",START`<br>`+EVT:ROUTINE,"Move Forward",DONE`<br>`+EVT:ROUTINE,"Turn Left",START`<br>`+EVT:ROUTINE,"Turn Left",DONE` |
| | One that can't run: switched off, a device missing, its stop input holding, or 4 already running | `AT+ROUTINERUN="Move Forward"` | `+CME ERROR:9,"Move Forward can't start while Bumper is 1"` |
| `AT+ROUTINESTOP` | Stop every running action | `AT+ROUTINESTOP` | `OK`<br>`+EVT:ROUTINE,"Move Forward",STOPPED,USER` |
| `AT+ROUTINESTOP="<name>"` | Stop the run that holds this action (`OK` also when it wasn't running) | `AT+ROUTINESTOP="Water Garden"` | `OK` |

**The JSON of an action.** Unknown fields, wrong types and values out of range are refused, never adjusted.

```json
{"name":"Open Gate","reply":"Opening the gate",
 "steps":[{"dev":"Gate Motor","set":1},
          {"until":{"dev":"Gate Limit","is":0},"timeout":30000},
          {"dev":"Gate Motor","set":0},
          {"dev":"Porch Light","set":1},{"wait":120000},{"dev":"Porch Light","set":0}],
 "repeat":1,"stop_if":{"dev":"Obstacle","is":0},"start_when":{"dev":"Remote Button","is":0},
 "when_stopped":"off","enabled":true}
```

- `name`: 1-31 characters, unique. The only required fields are `name` and `steps`.
- `say` (up to 4 phrases that ran the action by voice) was removed on 2026-11-20, when both pipelines became LLM turns: the LLM runs an action by its name, and understands other wordings. `AT+ROUTINESET` and the portal refuse it with error 2; actions saved with it still load, and lose it at the next save. Give an action the name a user would say.
- `steps`, 1-24, each one of:
  - `{"dev":"<output>","set":<value>}`: an on/off output takes `0`, `1` or `"toggle"`; a PWM output a duty of `0`-`100` or `"toggle"`.
  - `{"wait":<ms>}`: 50 ms to 12 h.
  - `{"until":<condition>,"timeout":<ms>}`: wait until an input holds the condition, at most the time-out (50 ms to 12 h). When the time runs out, the action stops (`TIMEOUT`).
- A condition is `{"dev":"<digital input>","is":<0|1>}` (the pin level, as `AT+DEVREAD` reports it) or `{"dev":"<ADC input>","above":<mV>}` / `"below":<mV>` (0-3300).
- A condition on a reading names it with `"of"`: a built-in sensor's `temperature`, `humidity`, `pressure`, `distance` or `light`, or `value` for an analog input with a scale (`AT+DEVSCALE`). Its limit is in the reading's unit, with decimals (-1000000 to 1000000): `{"dev":"Front","of":"distance","below":20}`, `{"dev":"Room","of":"temperature","above":30.5}`. A sensor needs `"of"`, and it must be a reading the sensor has. A trigger on a reading re-arms only once it is back past the limit by 0.5 °C, 2 %, 1 hPa, 2 cm or 10 lx, or 2 % of a scale's range. A sensor with no reading stops a running action that waits on it or stops on it (`BROKEN`, "could not read Front").
- `repeat`: run the steps 1-100 times (default 1).
- `stop_if`: a condition that stops the action at once, checked every 20 ms. While it holds, the action doesn't start.
- `start_when`: a condition that starts the action when it becomes true: a change, not the level found at startup. A digital input must hold its new level for 50 ms; an analog one must come back 50 mV past its level before it can start the action again. Ignored while the action runs.
- `when_stopped`: `"off"` (default) switches off every output the action switched on and hasn't switched off when it stops early; `"leave"` leaves them, for scenes.
- `reply`: what the assistant says when it runs the action (at most 95 characters): `run_action` returns it to the LLM as `say`. Without one the LLM words the confirmation itself.
- `enabled`: `false` keeps it from running by voice, input, AT or portal.

**How actions run.**
- Steps without a wait between them happen at the same moment, so two motors start together.
- Outputs change without a flash write while an action runs; the end state is saved once when it ends. After a power cut in the middle of one, the outputs come back as they were before it.
- Actions run side by side unless they drive one of the same outputs; then the new one stops the old one (`REPLACED`). Up to 4 run at once.
- By voice: the LLM's `run_action` runs one, or several in one sentence in order ("move forward then turn left"); `stop_action` stops one ("stop the alarm") or, with none named, every running action ("stop"). An emergency stop stops them all and switches every output off.

### Script

The user's Lua script runs on the module and adds tools and reactions to it: see [SCRIPTING.md](SCRIPTING.md). It is normally written in the portal (Settings › Script). These commands let a host see and steer it.

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+SCRIPT?` | State (`NONE`: no script saved, `STOPPED`, `RUNNING`, `FAILED`: it stopped by itself), whether it starts with the module, its size in bytes, its memory in use and the most it used (bytes, of 524288), the least the script task's stack ever had left (bytes), why it failed, and how many events it missed since it started (it was busy and its queue of 16 was full; since protocol 1.1) | `AT+SCRIPT?` | `+SCRIPT:RUNNING,1,345,15015,15167,61780,"",0`<br>`OK` |
| | After a script stopped by itself | `AT+SCRIPT?` | `+SCRIPT:FAILED,1,39,0,10584,61780,"it ran for 3 s without a pause: put semlab.sleep in a long loop",0`<br>`OK` |
| `AT+SCRIPT=RUN` | Run the saved script, in place of one that runs. `OK` comes once its top level has run or first paused, which takes up to 3 s | `AT+SCRIPT=RUN` | `OK` |
| | A script that does not start: the reason, with its line | `AT+SCRIPT=RUN` | `+CME ERROR:9,"script:3: attempt to index a nil value (local 't')"` |
| `AT+SCRIPT=STOP` | Stop it. Its tools go with it | `AT+SCRIPT=STOP` | `OK` |
| `AT+SCRIPT=AUTO,<0\|1>` | Whether the saved script starts with the module (saved; off at first) | `AT+SCRIPT=AUTO,1` | `OK` |
| `AT+SCRIPTSET="<script>"` | Save a script that fits on one line, in place of the saved one, without running it. Lua needs no line breaks: statements can follow each other after a space. `""` removes the script. A longer one is saved in the portal | `AT+SCRIPTSET="semlab.tool{ name = 'good_night', description = 'Lights off for the night', call = function() semlab.set('light', false) end }"` | `OK` |
| `AT+SCRIPTNET="<list>"` | The devices on the local network the script may send web requests to, saved. A script reaches internet addresses on its own, but local ones (private, link-local, CGNAT, multicast; checked on the address the name resolves to) only when listed. The list is comma-separated, at most 8 entries: IPv4 addresses, `a.b.c.d/nn` networks (/8 to /32) or host names. `""` allows none. The module itself is never reachable | `AT+SCRIPTNET="192.168.1.20,nas.local"` | `OK` |
| `AT+SCRIPTNET?` | The list | `AT+SCRIPTNET?` | `+SCRIPTNET:"192.168.1.20,nas.local"`<br>`OK` |
| `AT+SCRIPTLOG?` | The last 64 lines of the script's console: what it printed, its errors, and why it stopped | `AT+SCRIPTLOG?` | `+SCRIPTLOG:"listening"`<br>`+SCRIPTLOG:"error: script:12: no device named 'Pump'"`<br>`OK` |

A script that crashed the module twice in a row is not started with it the next time (`AT+SCRIPT?` then shows `STOPPED`); `AT+SCRIPT=RUN` starts it and clears that.

### Factory and calibration

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+PACAL` | Measure the amplifier gain with the microphones (about 20 s of loud tones). Prints one line per step (candidate dB, mic dBFS), then the result: PA dB, DAC dB, ref dB. Saved. | `AT+PACAL` | `+PACAL:9.0,-21.3`<br>`+PACAL:10.0,-20.4`<br>…<br>`+PACAL:11.5,-7.2,6`<br>`OK` |
| `AT+REFCAL` | Measure the AEC reference loopback (silent). Replies with ref dB and probe dBFS. Saved. | `AT+REFCAL` | `+REFCAL:6,-27.4`<br>`OK` |
| `AT+TONE` | 440 Hz test tone for 400 ms | `AT+TONE` | `OK` |
| `AT+TONE=<hz>,<ms>` | Tone of your choice (100-7000 Hz, 50-5000 ms) | `AT+TONE=1000,500` | `OK` |
| `AT+MICLEVELS?` | Live levels in dBFS: mic 1, mic 2, AEC ref, cleaned speech, then VAD speech (1/0) | `AT+MICLEVELS?` | `+MICLEVELS:-52.3,-54.1,-90.0,-60.2,0`<br>`OK` |
| `AT+AFE?` | Audio front end: running, channels, feed chunk, fetch chunk, processed frames, dropped frames, then each pipeline's wake model and detection count | `AT+AFE?` | `+AFE:1,3,512,512,184233,0`<br>`+AFE:1,"wn9_bluechip_tts2",4`<br>`+AFE:2,"wn9_jarvis_tts",1`<br>`OK` |
| `AT+RECTEST=<channel>,<seconds>` | Record an input (0 = mic 1, 1 = mic 2, 2 = AEC ref, 3 = cleaned) for 1-5 s and play it back. Replies with samples, peak dBFS, RMS dBFS. | `AT+RECTEST=0,3` | `+RECTEST:48000,-12.4,-31.8`<br>`OK` |
| `AT+DEVID?` | Who the unit is: its serial and board revision (empty until the station has written them), its factory MAC address (as the USB serial number shows it) and whether it holds a trial key (1/0) | `AT+DEVID?` | `+DEVID:"SL-VM-2612-00042","84:C7:BB:12:34:56","V3",1`<br>`OK` |

### The chip's protection and unlocking

Units are locked: flash encryption, Secure Download Mode and JTAG off. The owner can unlock theirs for their own projects: the module erases its firmware, settings, files and speech models, and one eFuse burn turns flash encryption off for good. Afterwards it is a plain ESP32-S3 for Arduino, PlatformIO, ESP-IDF or MicroPython, and it can never run SemLab's firmware again.

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+SECURITY?` | The chip's protection, read field by field from its eFuses. The first line sums it up: `LOCKED` (as units ship: encrypted, the station's eFuses burned, both keys protected, the factory data encrypted), `UNLOCKED` (encryption off and frozen), `PLAIN` (never locked: development boards) or `WRONG`; then `SPI_BOOT_CRYPT_CNT`, whether that counter is write-protected (1/0), `SOFT_DIS_JTAG` (an odd count: JTAG off), Secure Download Mode (1/0), the factory MAC address, and the first field that is wrong (empty when none is). The counter decides which rules apply: 0 `PLAIN`, exactly 0b001 `LOCKED`, exactly 0b011 `UNLOCKED`. Then one `+SECFIELD:"<name>",<value>,<OK|WRONG|INFO>` line per field, checked against those rules (`INFO`: no rule): `SPI_BOOT_CRYPT_CNT`, `WR_DIS_SPI_BOOT_CRYPT_CNT`, `SECURE_BOOT_EN`, `FLASH_KEY` and `SETTINGS_KEY` (0 none, 1 there and unreadable, 2 there but readable, or the flash key writable), `ENABLE_SECURITY_DOWNLOAD`, `DIS_DOWNLOAD_MANUAL_ENCRYPT`, `DIS_DOWNLOAD_ICACHE`, `DIS_DOWNLOAD_DCACHE`, `DIS_DIRECT_BOOT`, `SOFT_DIS_JTAG`, the five never burned (`DIS_DOWNLOAD_MODE`, `DIS_USB_SERIAL_JTAG`, `DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE`, `DIS_PAD_JTAG`, `DIS_USB_JTAG`), `SECURE_VERSION` and `FACTORY_DATA` (0 not open, 1 open and encrypted, 2 open, plain). A board locked without the station's eFuses is `WRONG`, although it can still be unlocked | `AT+SECURITY?` | `+SECURITY:LOCKED,1,0,1,1,"84:C7:BB:12:34:56",""`<br>`+SECFIELD:"SPI_BOOT_CRYPT_CNT",1,OK`<br>…<br>`+SECFIELD:"FACTORY_DATA",1,OK`<br>`OK` |
| `AT+UNLOCK="<serial or MAC>"` | Unlock this board: step 1 of 2, so that one stray command can't do it. With the unit's serial number (`AT+DEVID?`, the portal's About page) or its MAC address (`AT+DEVID?`, or the USB serial number) typed back, in any case, it answers a one-time code and how many seconds it counts for. Only on the USB port, only on a board whose flash is encrypted with its counter not frozen, and only while idle. Error 9 with the reason on a board that isn't locked, for a wrong serial or MAC or from the host UART | `AT+UNLOCK="84:C7:BB:12:34:56"` | `+UNLOCK:482913,60`<br>`OK` |
| `AT+UNLOCK="<serial or MAC>",<code>` | Step 2: the code within 60 s (one try: a wrong one is spent, and step 1 gives a new one). The module asks for IO0 (BOOT) to be held for 5 s within 30 s (that press doesn't reset the Wi-Fi; the light blinks red, then grows brighter while IO0 (BOOT) is held), restarts, erases its settings, files and speech models (its light breathing red), then turns its light off and burns the eFuses. The chip stops decrypting its flash at that moment, so it restarts a moment later with nothing it can start, after about 30 s in all; SemLab's firmware stays on the flash, encrypted, until your first upload: nothing can decrypt it any more. **It can't be undone.** Error 9 for a wrong or expired code; error 10 when IO0 (BOOT) wasn't held | `AT+UNLOCK="84:C7:BB:12:34:56",482913` | `+UNLOCK:"Hold IO0 (BOOT) for 5 seconds, within 30 seconds, to unlock. It can't be undone"`<br>(IO0 (BOOT) held)<br>`+UNLOCK:"Unlocking: the module restarts, erases itself and restarts with nothing to start"`<br>`OK` |

The portal does the same on Settings › About, restart and unlock (`POST /api/unlock`), after a full-screen warning and the MAC typed back.

**A power cut while unlocking is safe.** Before the eFuse burn, the next start finishes the unlock by itself (a journal in the `phy_init` partition says it was started; on a locked chip it is written through the flash encryption, so a journal written over USB can't start an unlock). After it, the board is plain and has nothing to start, and the owner flashes it like a new one.

### Diagnostics

For the production station's end-of-line test and for support. In release builds too.

| Command | Description | Example | Reply |
| :--- | :--- | :--- | :--- |
| `AT+SELFTEST` | The self-test every unit passes before it ships. Needs the module idle; about 5 s, plus up to 25 s for each key checked with its service. One line per check as it finishes: part, `PASS`, `FAIL`, `SKIP` (couldn't be checked now, such as a key with no internet: not a failure) or `LOOK` (for a person to see), and what was measured, with what to check on a failure. Checks: `MEMORY` (8 MB PSRAM, internal RAM), `SETTINGS`, `FACTORY_DATA` (encrypted where the build encrypts it), `FILES` (a test file written, read back and deleted), `SPEAKER` (a 1 kHz tone at volume 80 that the DAC's loopback and at least one mic must hear), `MIC1` and `MIC2` (each mic must hear it at least 10 dB over the room's RMS and at -45 dBFS RMS or louder), `MIC_HEALTH` (the live dead-mic check), `WIFI`, `KEYS` (every provider both assistants use has its key; on the internet each is checked with its service at no cost), `LED` (red, green, blue, white). The last line is the verdict, `FAIL` if any check failed, with the counts of passed, failed, skipped and to-look-at checks. The command answers `OK` whatever the verdict | `AT+SELFTEST` | `+SELFTEST:"MEMORY",PASS,"PSRAM 8192 KB, internal RAM 55 KB free, largest block 48 KB"`<br>…<br>`+SELFTEST:"MIC2",FAIL,"room -93 dBFS RMS, tone -78 dBFS RMS: 15 dB over the room: mic 2 hears the speaker too quietly (it needs -45 dBFS): check its lead and connector"`<br>…<br>`+SELFTEST:FAIL,9,1,0,1`<br>`OK` |
| `AT+SELFTEST="<part>"` | One part: `MEMORY`, `STORAGE` (settings, factory data, files), `AUDIO` (speaker, mics, mic health), `WIFI`, `KEYS` or `LED` | `AT+SELFTEST="AUDIO"` | as above |
| `AT+MICSTAT?` | What the mics have heard: the last capture's length (s), level and peak (dBFS), the dead mics (bit 0 mic 1, bit 1 mic 2), the wake words heard on each pipeline, the noise floor after and before noise suppression (dB), the mic gain (dB) and the speech start (dB). The floors and the start are adaptive sensitivity's (`AT+AUTOSENS`), -90 while it is off | `AT+MICSTAT?` | `+MICSTAT:2.4,-31.0,-12.5,0,3,1,-50.5,-39.0,37.5,-42.5`<br>`OK` |
| `AT+MICSTAT=RESET` | Clear the wake-word counts (the last capture stays until the next) | `AT+MICSTAT=RESET` | `OK` |
| `AT+PINGET=<gpio>[,<NONE\|UP\|DOWN>]` | A free GPIO's level, for checking wiring: one of the module's free GPIOs that no device, the host MCU port or the script's serial port uses. The pin becomes an input with that pull (none by default) and stays one | `AT+PINGET=12,UP` | `+PINGET:12,1`<br>`OK` |
| `AT+PINADC=<gpio>[,<0\|1>]` | A free GPIO's voltage in mV, calibrated, on GPIO 1-10 (scale 1 = 0-0.95 V). The pin is left analog | `AT+PINADC=2` | `+PINADC:2,1650`<br>`OK` |
| `AT+CPU=<ms>` | Each task's share of one core over the next `<ms>` (100-10000), busiest first, in per mille: name, core it is pinned to (-1 for none), priority, share. `IDLE0` and `IDLE1` are each core's spare time. Send it while a reply plays (`AT+SAY` returns at once). Blocks the executor for the window. | `AT+CPU=3000` | `+CPU:"IDLE0",0,0,612`<br>`+CPU:"audio_afe_fetch",1,7,540`<br>…<br>`OK` |

### Common errors

| Situation | Example | Reply |
| :--- | :--- | :--- |
| Not a number | `AT+VOL=abc` | `+CME ERROR:1,"Volume is 0 to 100"` |
| Out of range | `AT+VOL=101` | `+CME ERROR:2,"Volume is 0 to 100"` |
| Extra parameter | `AT+VOL=50,1` | `+CME ERROR:1,"Syntax error"` |
| Unknown command | `AT+FOO` | `+CME ERROR:1,"Unknown command AT+FOO (AT+CMD? lists all)"` |
| Form not supported | `AT+GMR?` | `+CME ERROR:13,"Use AT+GMR=? for the syntax"` |
| Value too long (never truncated) | `AT+CREDS=OPENAI,"<300 characters>"` | `+CME ERROR:12,"Key is at most 255 characters"` |
| Another command still running | `AT+VOL?` sent during `AT+PACAL` | `+CME ERROR:3,"Previous command still running"` |
| Voice turn in progress | `AT+SAY=1,"hi"` while speaking | `+CME ERROR:3,"Voice turn in progress"` |
| No Wi-Fi | `AT+NLU=1,"hello"` while offline | `+CME ERROR:4,"Wi-Fi not connected"` |
| Missing provider key | `AT+SAY=2,"hi"` with no OpenAI key | `+CME ERROR:5,"OpenAI API key missing (text-to-speech)"` |
| Short form (`AT+CMEE=1`) | `AT+VOL=abc` | `+CME ERROR:1` |
| Plain form (`AT+CMEE=0`) | `AT+VOL=abc` | `ERROR` |
