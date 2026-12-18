# SemLab AI Voice Module: scripts

A script is a short program in [Lua](https://www.lua.org/manual/5.5/) (version 5.5) that runs on the module itself and adds to what it does. With one you can, without any other board:

- **give the assistants a tool**: "Jarvis, how full is the tank?" or "Blue Chip, good night" calls a function of yours, and the assistant words the answer. AI apps connected to the [MCP server](MCP_SERVER.md) can call the same tool;
- **react to what happens**: a device changes, something is heard, a timer comes due;
- **reach hardware and services the module has no driver for**: a GPS or another module that talks over a serial line, wired to two header pins; a web service, a webhook or a device on your network.

A script extends the module from the inside; a board of your own on the host port is the way from the outside ([HOST_MCU_GUIDE.md](HOST_MCU_GUIDE.md)). Both can be used together.

## Writing one

Open the module's web page, then **Settings › Script**. Write in the editor, or start from one of the examples under it, and press **Save and run**. The console under the editor shows what the script prints and any error, with the line it happened on. Switch **Start with the module** on to have it run after every restart.

```lua
-- "Jarvis, how full is the tank?"
semlab.tool{
  name = 'get_tank_level',
  description = 'How full the water tank is, in percent. Use it for any question about the tank.',
  call = function()
    local reading, why = semlab.read('Tank Level')
    if not reading then error(why, 0) end
    return { level_percent = reading.value }
  end
}

-- "Blue Chip, good night"
semlab.tool{
  name = 'good_night',
  description = 'Switches the lights off for the night. Use it when the user says good night or goes to bed.',
  call = function()
    semlab.set('Kitchen Light', false)
    return { lights = 'off' }
  end
}
```

A script is at most 24 KB, and the module holds one. It runs from its first line to its last, like any Lua program; what stays afterwards are the tools, handlers and timers it set up.

## What a script can use

Everything of the module's is in the table `semlab`. Lua's own `string`, `table`, `math`, `utf8` and `coroutine` libraries, `pcall`, `error`, `pairs` and the rest of the basics are there too. Numbers are 32-bit: whole numbers up to about 2 thousand million, and decimals with 7 significant digits.

### Tools

```lua
semlab.tool{ name = '...', description = '...', parameters = { ... }, call = function(args) ... end }
```

| Field | Meaning |
| :--- | :--- |
| `name` | Letters, digits, `_` and `-`, up to 64. Not the name of a built-in tool (`control_device`, `read_device`, …) or of a host board's tool |
| `description` | 1 to 300 characters. **The assistant reads it to decide when to call the tool**, so say what the tool gives and when to use it |
| `parameters` | The arguments, as a [JSON Schema](https://json-schema.org/understanding-json-schema/) written as a Lua table. Leave it out for a tool without arguments |
| `call` | The function that answers. It gets the arguments as a table and returns a table, which the assistant reads |

- **Returning.** A table becomes the answer. A plain text or number is sent as `{"result": …}`, and nothing as `{"ok": true}`. The answer is at most 900 characters.
- **Failing.** Call `error('the sensor is unplugged', 0)`, and the assistant is told the tool failed and why. It then says so; it does not guess a value. An error in your code is reported the same way.
- **Time.** A tool has 8 seconds to answer. It may pause with `semlab.sleep`.
- A script can have 8 tools. Each one adds to what the assistant reads on every turn, so make the ones you need.
- A list in a schema is a Lua list: `required = { 'minutes' }`. Leave `required` out when nothing is required: an empty `{}` is read as an empty object, not an empty list.

### No phrases

For a spoken command of your own, make a tool whose description says when to use it, as `good_night` above does. There is no `semlab.phrase`: a script that calls it stops with an error that says to use `semlab.tool`.

### Events

```lua
semlab.on('device', function(name, value) print(name, value) end)
```

| Event | The function gets | When |
| :--- | :--- | :--- |
| `wake` | pipeline | A turn started: a wake word, or the microphone opened |
| `heard` | pipeline, text | Speech was recognized |
| `reply` | pipeline, text | The module answers |
| `state` | name | The module's state changed: `IDLE`, `LISTENING`, `THINKING`, `SPEAKING`, … |
| `device` | name, value | An output changed, whoever changed it: 0/1, or a level of 0 to 100 |
| `action` | name, what, … | One of your actions: `start`, `done`, or `stopped` with the reason (`user`, `sensor`, `timeout`, `replaced`, `emergency` or `broken`), then a detail in words when there is one |
| `wifi` | what, … | `connected` (with the address), `connecting`, `failed`, `softap` |

Pipeline 1 is Blue Chip, 2 is Jarvis. An input does not raise `device` when it changes: read it on a timer (the "Watch an input" example).

### Devices, actions, speech, the light

| Call | What it does |
| :--- | :--- |
| `semlab.set(name, value)` | Switches a device: `true`, `false`, or a level of 0 to 100 for a PWM output |
| `semlab.toggle(name)` | Flips it |
| `semlab.control{ device_name, action, ... }` | The assistants' `control_device`, with its arguments, for what `semlab.set` can't do: `semlab.control{ device_name = 'Pump', action = 'on', for_seconds = 60 }` (on now, off after a minute), `after_seconds` (switch later), `level` with `on`, `action = 'blink'` with `count` and `pulse_ms`. Returns the tool's answer as a table; a refusal is an error with the tool's reason. Each call saves the device's state and waits for the module's main task, so switch with `semlab.set` in a fast loop |
| `semlab.get(name)` | An output's state (0/1 or its level), a digital input's level, or an analog input's millivolts. `nil` and the reason for a sensor, or an analog input with a scale: use `semlab.read` |
| `semlab.read(name)` | A sensor's reading as a table: `temperature_c`, `humidity_pct`, `pressure_hpa`, `distance_cm`, `light_lux`, or `value` and `unit` for a scaled input or a host board's value; with `age_ms`, and `mv` for a scaled input. An ultrasonic sensor with nothing in range gives `nothing_within_cm` in place of `distance_cm` |
| `semlab.devices()` | A list of `{ name, kind, on_host }`; kind is `switch`, `level`, `input`, `analog`, `value` or `sensor` |
| `semlab.run(action)`, `semlab.stop(action)` | Runs or stops one of your actions; `semlab.stop()` stops them all |
| `semlab.estop()` | The emergency stop: every action, timer and blink stops, every output switches off, the status light goes off, and the script ends at once (nothing after the call runs, and `pcall` can't catch it). For a reading your script finds dangerous, such as a tank about to overflow |
| `semlab.say(text, pipeline)` | Speaks, in pipeline 2's voice unless 1 is given. Not possible during a voice turn |
| `semlab.listen(pipeline)` | Starts listening, as the wake word does (pipeline 2 unless 1 is given), and runs the whole turn: a push-to-talk button. Only while the module is idle; otherwise an error with the reason |
| `semlab.led(r, g, b)` | The status light's standby colour, each part 0 to 255 |
| `semlab.effect('breathe', seconds, r, g, b)`, `semlab.effect('rainbow', seconds)` | A light effect for 1 to 60 seconds, 10 when left out. Without a colour, `breathe` uses the one showing, or white |
| `semlab.volume(level)`, `semlab.volume('up')`, `semlab.volume('down')` | The speaker volume, 0 to 100, or 10 up or down: the assistants' `set_speaker_volume`. Returns `{ status, volume }` with the volume now set; saved |
| `semlab.status()` | The module's status, as the assistants' `get_module_status`: `{ wifi = { connected, network, ip_address, signal_dbm, ... }, battery = { voltage_mv, percent }, assistants = { { wake_word, ready, problem }, ... }, actions_running, volume, state, firmware, uptime_s, ... }` |

Devices are named as in the Devices page; capitals don't matter.

A push-to-talk button: wired between a free header pin and 3.3 V, and added as an on/off input with the pull-down (`AT+DEVADD="Talk Button",13,IN,0`), so it reads 1 while pressed. An input raises no event, so the script reads it on a timer:

```lua
local was = 0
semlab.every(50, function()
  local now = semlab.get('Talk Button') or 0
  if now == 1 and was == 0 then pcall(semlab.listen, 1) end  -- pcall: a press while the module is busy is ignored
  was = now
end)
```

**What can't be done is an error.** `semlab.set('Pump', true)` with no device named Pump stops that piece of the script with `script:12: no device named 'Pump'` in the console. Nothing is done in part and nothing is passed over in silence. Use `pcall` where you want to go on.

**What can't be read is `nil` and the reason.** `semlab.get` and `semlab.read` return `nil, why` when there is no value: a sensor that did not answer, a host board that stopped reporting. No value is ever made up, so check before you use one:

```lua
local reading, why = semlab.read('Room')
if not reading then print('no reading: ' .. why) return end
```

### Time

| Call | What it does |
| :--- | :--- |
| `semlab.after(ms, fn)` | Runs `fn` once, after `ms` milliseconds. Returns a number for `semlab.cancel` |
| `semlab.every(ms, fn)` | Runs `fn` every `ms` milliseconds (10 at least), without drifting |
| `semlab.cancel(id)` | Stops a timer |
| `semlab.sleep(ms)` | Pauses this piece of the script. Other handlers, tools and timers go on meanwhile |
| `semlab.millis()` | Milliseconds since the module started. It goes back to 0 after 2147483647 (about 24.8 days), so time a stretch as `(later - earlier) & 0x7FFFFFFF`, which stays right across that wrap |
| `semlab.time()` | The local time as `{ year, month, day, hour, min, sec, wday }` (wday 1 is Sunday), or `nil` before the module has the time from the network |
| `print(...)` | A line in the console |

Up to 16 timers at once.

### A serial port

For a module that talks over a serial line (a UART), such as a GPS, an RFID reader or a display, wired to two free header pins: its TX to the pin the script reads on, its RX to the pin the script sends on, and GND to GND. The pins use 3.3 V logic.

| Call | What it does |
| :--- | :--- |
| `semlab.serial_open{ rx = 12, tx = 13, baud = 9600 }` | Opens the port: 8 data bits, no parity, 1 stop bit. Either pin may be left out; the speed is 1200 to 921600 baud, 9600 when left out. Opening again replaces the port |
| `semlab.serial_line()` | The next whole line received, without its line end, or `nil` while none is complete |
| `semlab.serial_write(text)` | Sends text, at most 256 characters at a time. Add `'\r\n'` where the other side expects a line end |

```lua
-- A GPS module's position, from its NMEA lines. "Jarvis, where are we?"
semlab.serial_open{ rx = 12, baud = 9600 }
local fix
semlab.every(200, function()
  local line = semlab.serial_line()
  while line do
    local lat, ns, lon, ew = line:match('^%$G.GGA,[^,]*,([%d.]+),([NS]),([%d.]+),([EW])')
    if lat then fix = { lat = lat .. ns, lon = lon .. ew, at = semlab.millis() } end
    line = semlab.serial_line()
  end
end)
semlab.tool{ name = 'get_position', description = 'Where the device is now, from its GPS (NMEA degrees and minutes).',
  call = function()
    if not fix or semlab.millis() - fix.at > 10000 then error('the GPS has no fix', 0) end
    return fix
  end }
```

- **Read often.** Received bytes wait in a 1 KB buffer; a script that reads too seldom loses what overflows it. Reading every 100 to 500 ms suits a GPS at 9600 baud.
- **A line is at most 254 characters**, 253 when it ends in `\r\n`. A longer one is dropped whole, and the console says so: half a line is not handed over as a line.
- **The pins are the script's while the port is open.** Devices and the host MCU port can't take them, and the Devices page does not offer them. They are free again when the script stops. A pin a device or the host port uses can't be opened.
- The script has one serial port.

### Web requests

```lua
local reply, why = semlab.http{ url = 'https://example.com/api/level', method = 'POST',
                                body = { level = 61.5 }, headers = { Authorization = 'Bearer ...' } }
if reply then print(reply.status, reply.body) else print('no answer: ' .. why) end
```

| Field | Meaning |
| :--- | :--- |
| `url` | `http://` or `https://`, at most 512 characters, without spaces (write a space as `%20`). HTTPS servers are checked against the module's certificate store, as for its own cloud services |
| `method` | `GET`, `POST`, `PUT`, `PATCH`, `DELETE` or `HEAD`. Left out, it is `GET`, or `POST` when there is a body |
| `body` | Text, or a table sent as JSON (with `Content-Type: application/json`). At most 16 KB |
| `headers` | Up to 8, as a table of names and texts. `Host`, `Content-Length`, `Transfer-Encoding` and `Connection` are set by the module |

- **The answer** is a table `{ status = 200, body = '...' }`. An error status from the server, such as 404, is an answer too. When no answer came (no Wi-Fi, a name that does not resolve, no connection, a timeout, an answer over 16 KB), it is `nil` and the reason. `semlab.json_decode(reply.body)` turns a JSON answer into a table.
- **Time.** A request waits up to 10 seconds, and up to 5 inside a tool, which must answer within 8. The waiting does not count towards the script's 3 seconds, but the script's other pieces wait too: put requests in a timer or a tool, not in a tight loop.
- **One request at a time** for the whole module: the assistant's weather and web search share the connection, so a request may first wait for one of theirs.
- **Not to the module itself.** A request to the module's own address, its `.local` name, `localhost` or `127.0.0.1` is refused: it would wait for itself. A server given by an IPv6 address is not supported.
- Keys a script sends (an `Authorization` header) are the user's own; the module's keys are never reachable from a script.
- **A tool that reads the web is treated like a web search.** When a tool's `call` gets an answer from a web server, the assistant can't switch anything because of that result. "Read me the notice board and turn on the light" still does both, and a page that tells the assistant to switch something can't make it.

### JSON

| Call | What it does |
| :--- | :--- |
| `semlab.json_decode(text)` | The value a JSON text holds, as tables, or `nil` and `'not JSON'`. JSON `null` becomes `nil` |
| `semlab.json_encode(value)` | A value as JSON text. A table with keys 1 to n is a list, any other an object; an empty table is `{}` |

### The store

A few values that outlast a stop, a change of script and a restart, such as a counter or a setting.

| Call | What it does |
| :--- | :--- |
| `semlab.store_set(key, value)` | Keeps a value under a key: text, a number, `true`/`false` or a table. `nil` removes the key |
| `semlab.store_get(key)` | The value kept under the key, or `nil` |

- Up to 32 keys of up to 32 characters; a value is at most 512 characters as JSON, and the whole store 8 KB.
- **Written to flash at most once a minute**, and when the script stops, so a script that counts every second does not wear it. A value set less than a minute before a power cut or a restart may be lost. Stopping the script first keeps it.
- The store stays when the script is changed or removed. A factory reset clears it.

## How a script runs

- **In pieces.** The script's top level, each timer, each event handler and each tool call run as separate pieces. A piece that calls `semlab.sleep` pauses alone; the others go on. Up to 16 pieces can be running or paused at once.
- **Three seconds at a stretch.** A piece may run for 3 seconds without a pause. One that runs longer, such as a loop that never ends or a string pattern that backtracks for ever (`string.find(s, '.-.-.-b')` on long text), stops the whole script, and the console says so. In a long job, call `semlab.sleep(0)` now and then: that lets the others run and starts the 3 seconds afresh.
- **Sound comes first.** A script runs below everything that listens and speaks. While it computes it takes spare processor time only, so a busy script slows itself, not the voice.
- **An error stops one piece.** An error in a handler, a timer or a tool is shown in the console with its line, and the rest of the script goes on. An error at the script's top level stops the script: what follows the error never ran.
- **Outputs are remembered.** A device a script switched keeps its state through a restart, as one switched by voice does. The state is saved a few seconds after the last change, so a script that blinks a lamp does not wear the flash.

## Limits and safety

A script is somebody's own code inside a product that switches real hardware, so the module trusts none of it.

| Limit | Value | What happens past it |
| :--- | :--- | :--- |
| Script size | 24 KB | Not saved |
| Memory | 512 KB | The script is stopped: "it ran out of memory" |
| Time without a pause | 3 s | The script is stopped |
| Calls nested inside each other (a `pcall` in a `pcall`) | 40 | A "C stack overflow" error in that piece |
| Recursion in Lua | about 8000 values of stack | A "stack overflow" error in that piece |
| Tools | 8 | An error when the next is made |
| A tool's description and parameters | 300 characters; a JSON Schema of 1024 bytes, nested at most 12 deep | An error when the tool is made |
| Tool calls waiting for the script at once | 4 (from both assistants and MCP) | The fifth is answered "The script is busy with other calls" |
| Timers, event handlers, pieces at once | 16 each | An error, or the piece is not started |
| A timer's period, a delay or a pause | 24 h at most (a repeating timer at least 10 ms) | An error |
| Events waiting while the script is busy | 16 | Further events are dropped, and the console says how many: "missed 3 events: the script was busy…" |
| A tool's answer | 900 characters, within 8 s | The assistant is told the tool failed |
| A web request | 16 KB each way, 10 s (5 s in a tool); a URL of 512 characters, 8 headers of 512 characters each | `nil` and the reason |
| `semlab.say` | 1 to 500 characters | An error |
| A console line (`print`) | 159 characters, the last 64 lines kept | Cut |
| A serial port | 256 bytes a write; a received line of 254 characters | A longer line is dropped, and the console says so |
| The store | 32 keys, 512 characters a value, 8 KB in all | An error |

- **No files, no system, and the network only through `semlab.http`.** `io`, `os`, `require`, `load`, `dofile` and `debug` are not there. A script can't read the Wi-Fi password, the service keys or the MCP token: nothing it can call returns them, and its web requests can't reach the module's own web page.
- **Internet addresses only, unless you list local ones.** `semlab.http` reaches public addresses. It reaches devices on your own network (your router, a NAS, cameras: private, link-local and CGNAT addresses) only when they are in the module's list: Settings › Script › Local network in the portal, or `AT+SCRIPTNET`. The list takes addresses, `a.b.c.d/nn` networks or names, at most 8. A request to an address not on it fails with the reason.
- **A script hears what is said to the module.** Its `heard` and `reply` events carry the user's words and the assistant's answers, and it can send them anywhere it reaches. Run only scripts you trust.
- **An emergency stop ends the script.** "Blue Chip, emergency stop", the `emergency_stop` tool, `AT+ESTOP`, `POST /api/estop` and `semlab.estop()` end every action and the script, then switch the outputs off. A piece of the script that is running then ends at once, and nothing it asks for after the stop is done. Run the script again when it is safe.
- **A script can't keep the module from starting.** If the module restarts by a crash or its watchdog twice in a row while a script runs, the script is not started with the module the next time, and the Script page says so. Running it by hand clears that.
- **A factory reset removes the script.**

## From a host board or a PC

| Command | Does |
| :--- | :--- |
| `AT+SCRIPT?` | The state (`NONE`, `STOPPED`, `RUNNING`, `FAILED`), and why it failed |
| `AT+SCRIPT=RUN`, `AT+SCRIPT=STOP` | Runs the saved script, or stops it |
| `AT+SCRIPT=AUTO,<0\|1>` | Whether it starts with the module |
| `AT+SCRIPTSET="<script>"` | Saves a script that fits on one line |
| `AT+SCRIPTLOG?` | The console's last 64 lines |

They are described in [AT_COMMANDS.md](AT_COMMANDS.md#script). A longer script is saved with `POST /api/script` on the module's web address: `{"source": "...", "action": "run"}`.
