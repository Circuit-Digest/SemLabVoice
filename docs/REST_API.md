# SemLab AI Voice Module: REST API

The module's web portal is one page that talks to the firmware through the JSON API below. Your own app or script on the same network can call it too, as the page does: to switch devices, ask the assistants a question, make the module speak, or read its state. For a host board wired to the module, use the [AT commands](AT_COMMANDS.md); for AI apps, the [MCP server](MCP_SERVER.md).

In this guide, the **portal** is the module's own web page, and **pipelines** 1 and 2 are the first and the second assistant, "Blue Chip" and "Jarvis" on a new module.

## First requests

Sign in with the portal's PIN, keep the cookie, and send it with every other request. In Python, with the `requests` package:

```python
import requests

MODULE = "http://semlab-ai-voice-module.local"  # or its number address
PIN = "<your PIN>"

s = requests.Session()  # keeps the cookie
s.post(f"{MODULE}/api/login", json={"pin": PIN}).raise_for_status()

# Every device you have added, and what kind it is
KINDS = ["on/off output", "PWM output", "on/off input", "analog input", "sensor"]
for device in s.get(f"{MODULE}/api/devices").json():
    print(device["name"], "-", KINDS[device["mode"]])

# Switch one on for a minute, by the name you gave it
r = s.post(f"{MODULE}/api/device/control",
           json={"device_name": "Kitchen Light", "action": "on", "for_seconds": 60})
print(r.json() if r.ok else r.text)

# Ask the first assistant something, without a spoken reply
r = s.post(f"{MODULE}/api/ask", timeout=60,
           json={"text": "Is the kitchen light on?", "pipeline": 1, "speak": False})
print(r.json()["reply"] if r.ok else r.text)
```

The same sign-in with curl, from macOS, Linux or Git Bash:

```sh
curl -c cookies.txt -H "Content-Type: application/json" -d '{"pin":"<your PIN>"}' http://semlab-ai-voice-module.local/api/login
curl -b cookies.txt http://semlab-ai-voice-module.local/api/status
```

**Keep it on your own network.** The module speaks plain HTTP, so the PIN and the cookie can be read by anyone who can listen on the same network. Don't forward the module's port to the internet, and keep the PIN out of code you share.

## The rules every request meets

- **Where.** `http://<the module's address>/api/...`. The address is the one `AT+WIFI?` or the portal shows, or the mDNS name `semlab-ai-voice-module.local` (a second module on the network becomes `-2`).
- **Sign in first.** `POST /api/login` with the portal PIN returns a session cookie (`semlab_session`, `HttpOnly`, `SameSite=Strict`, kept for 30 days). Send it back on every other request. The module keeps the 6 latest sessions; the oldest gives way. `POST /api/logout` ends the session on the module too. Without a valid session every route except `/api/auth`, `/api/login` and `/api/logout` answers `401`.
- **Only the module's own name.** The `Host` header, and `Origin` when there is one, must name the module: the address the request arrived on, or its mDNS name. Anything else answers `403` (`bad_host`, `bad_origin`), so a page on another site can't use a visitor's browser against the module.
- **JSON only.** Every request but a GET must carry `Content-Type: application/json`, or it answers `415`. The one exception is the upload of an update file (`POST /api/ota/upload`), which sends the file as `application/octet-stream`: a page on another site can't send that type without a CORS preflight either, and the module grants none.
- **Size.** A body may be up to 160 KB (the largest the module takes is a script, as JSON), or `413`; only the update file's upload takes more. A list of devices may be up to 4 KB, the settings (`POST /api/config`) 8 KB and a list of actions 32 KB; the short requests take 1 KB or less. A body the module answers without reading (a refusal, a missing session, an unknown path) closes the connection once it is over 16 KB, rather than being read to its end, so a client still sending may see the connection reset instead of the answer. The update file's upload is the exception for refusals before anything is written: it reads the file to its end, then answers.
- **On the setup hotspot,** only `GET /api/status`, `GET /api/scan` and `POST /api/wifi` answer; everything else is `403`. While the PIN is still the factory one (`123456`), those three answer without a session.
- **One request at a time.** Requests are answered in turn, so poll gently (the portal polls every few seconds, and never two polls at once).
- **Unknown paths** answer `303` to the portal's page, not `404`, so check the status before you read a reply as JSON.
- **Errors.** A refused request answers `400` with the reason as plain text ("GPIO 12: ADC works on GPIO 1-10 only"), or with JSON `{"error":"<code>","message":"<for the user>"}` where a page needs a code. `500` means the module failed to save.
- **Feedback.** A request that changes a setting or a device makes the module beep and blink once it has taken effect, while it is idle (the Sound page switches that off).

## Sign-in

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/auth` | | `{"authed":true,"factory_pin":false,"locked_s":0,"via_hotspot":false}`: whether this session is signed in, whether the PIN is still the factory one, how long sign-ins are locked after wrong PINs, and whether the request came through the setup hotspot |
| `POST /api/login` | `{"pin":"<PIN>"}` | `{"status":"ok"}` and the session cookie. A wrong PIN: `401` `{"error":"wrong_pin","locked_s":<s>}`; `429` `{"error":"locked","locked_s":<s>}` while sign-in is locked: every 5th wrong PIN locks it, for 60 s at first, doubling up to 16 minutes, and a restart doesn't lift it |
| `POST /api/logout` | `{}` | `{"status":"ok"}`; the cookie is cleared |
| `POST /api/pin` | `{"pin":"<new PIN>"}` | `{"status":"ok","factory_pin":false}`. 4 to 12 digits; it can't be removed, and it can't be the factory PIN (`400` `factory_pin`). Every other session is signed out, and this one gets a new cookie |

## The module

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/status` | | The Home page's state: `device_state`, `ip`, `ssid`, `rssi`, `hostname`, `ap_ssid`, `saved_networks`, `battery_mv`, `battery_pct`, `uptime_s`, `free_heap`, `hardware` (for the About page: `chip`, `cores`, `cpu_mhz`, `psram_mb` and `flash_mb` read from the chip, `sram_kb`, and the board's parts `wifi`, `dac`, `adc`, `amp`, `speaker`, `mics`, `charger`, `led`), `fw_version`, `fw_id` (changes with every build, so a page can reload itself), `afe_running`, `volume`, `mic_gain`, `ref_gain`, `input_dbfs`, `vad_speech` (speech is heard now), `wake1_hits` and `wake2_hits` (each wake word's count since the start), `time_in_state_ms`, `utterance_capturing`, `last_utterance_sec`, `via_hotspot`, `light_warnings` (bits: 1 Wi-Fi lost, 2 an assistant can't run, 4 battery low, 8 the OpenRouter trial's credit nearly spent), the setup checklist (`setup`: `tried`, whether each assistant has been tried by voice, and `skipped`, the steps ticked off), `status` (the Wi-Fi: `connected`, `connecting` or `provisioning`), the last voice turn (`last_turn`: `outcome`, such as `ok`, `not_heard`, `no_words`, `stt_error`, `setup_error` or `trial_ended`, `code`, `text`, `ago_s`, -1 when there was none) |
| `GET /api/options` | | The lists the page offers, from the firmware: the wake words (`wake_words`), each service's voices (`voices`), OpenRouter's models and languages (`openrouter`: `stt`, `llm`, `tts`, `languages`), the ready-made personalities (`personalities`), the free GPIOs (`gpios`, each with `adc`, whether it reads voltages, and `used_by`, the device on it), the sensor models with their pins, readings, addresses and wiring notes (`sensors`), what a reading can be (`quantities`), the meanings of a digital input (`input_states`), and the limits (`limits`: the number of `devices`, the pins of one device `device_pins`, the PIN's length `pin_min` and `pin_max`, `actions`, `action_steps`, `action_wait_min_ms`, `action_wait_max_ms`, ...) |
| `GET /api/network` | | Wi-Fi health since start: `wifi` (`ssid`, `rssi`, `signal`, `channel`, `phy`, `mac`, `connected`, `connected_for_s`, `link_losses`, `failed_joins`, `last_disconnect_reason`, `last_disconnect_text`, `last_disconnect_age_s`, `country`, `max_tx_power_dbm`, `ip`, `netmask`, `gateway`, `dns`, `hostname`) and `playback` (`replies`, `replies_with_pauses`, `pauses`, `network_stalls`), as `AT+NETDIAG?` |
| `GET /api/support` | | The support report: the build, uptime, reset reason and boot number, memory, whether the clock is set, the voice turns' counts and the journal's warnings and errors (`events`: `boot`, `time`, `level`, `text`, `repeat`), as `AT+DIAGLOG?` (in release builds the firmware's own entries are codes with their values, as there), and who the unit is (`unit`: `serial`, `mac`, `board_rev`, as `AT+DEVID?`) |
| `POST /api/reboot` | `{}` | The module restarts after the reply |
| `POST /api/factory-reset` | `{"confirm":"RESET"}` | `{"status":"resetting"}`, then the module erases every setting and restarts, as `AT+RESTORE`. Anything but `"RESET"` is `400` |
| `POST /api/keys/check` | `{"provider":"<openai\|sarvam\|openrouter\|wit\|weather\|search>","key":"<key>"}` | `{"verdict":"works"\|"rejected"\|"unreachable","status":<the provider's HTTP status>,"message":"..."}`: one test request to the provider, before a key is saved |
| `GET /api/trial` | | The OpenRouter trial, as `AT+TRIAL?`: `state` (`NONE`, `OWN_KEY`, `ACTIVE`, `LOW`, `ENDED`, `PAUSED`), `accepted` (true wherever there is a trial: it needs no acceptance), `known` (whether OpenRouter has said the credit yet), `limit_usd` and `remaining_usd` (what voice turns can use) and `end_clip` (whether the module can say the trial's end in pipeline 1's voice). Also in `GET /api/config` as `trial` |
| `POST /api/trial` | `{"accept":true}` or `{"accept":false}` | Deprecated, as `AT+TRIAL=ACCEPT\|DECLINE`: the trial runs from the first start, so `true` does nothing (answers as the GET) and `false` is refused with `409`, since your own OpenRouter key replaces the trial. `409` on a unit without a trial |
| `GET /api/unlock` | | The chip's protection and the owner's unlock: `state` (`LOCKED`, `UNLOCKED`, `PLAIN` or `WRONG`, as `AT+SECURITY?`), `wrong` (the first field that is wrong, as `AT+SECURITY?`; empty when none is), `serial` and `board_rev` (the unit's, as `AT+DEVID?`; empty on a board without them), `mac` (the factory MAC, to type back), `can_unlock`, and `why_not` when it can't, `secure_download` and a request's `progress` (`idle`, `waiting` for IO0 (BOOT), `starting`, `timeout`, `failed`) with its `message`; while it waits, `held_ms` (how long IO0 (BOOT) has been held, up to `hold_ms`, 5000) and `wait_left_ms` |
| `POST /api/unlock` | `{"serial":"SL-VM-2612-00042"}`, or `{"mac":"84:C7:BB:12:34:56"}` on a unit without a serial | Unlocks this board for your own firmware, as `AT+UNLOCK`: read [DIY_GUIDE.md](DIY_GUIDE.md) first. Once IO0 (BOOT) has been held for 5 s within 60 s, the module restarts, erases itself, burns the eFuses that turn flash encryption off for good and restarts with nothing to start. Answers at once as the GET (`progress` `waiting`): poll the GET. `409` with the reason on a board that isn't locked, for a wrong MAC or while a request waits. **It can't be undone** |

## Firmware updates

Only when the owner asks: the module never looks for an update, or installs one, by itself. The same as `AT+OTA` ([AT_COMMANDS.md](AT_COMMANDS.md)), and the portal's Settings, Firmware update page.

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/ota` | | `{"state":"AVAILABLE","running":"v1.0.0","newest":"v1.1.0","notes":"Faster replies","why":"","progress":-1,"installing":false,"repository":"Circuit-Digest/SL-VM-OTA-Release"}`: the state of the last check or install, or of the first start after one, with the states of `AT+OTA?` (`NONE`, `CHECKING`, `UP_TO_DATE`, `AVAILABLE`, `OLDER`, `WRONG_MODEL`, `TOO_OLD`, `FAILED`, `DOWNLOADING`, `INSTALLED`, `CONFIRMING`, `CONFIRMED`, `ROLLED_BACK`); `why` after `FAILED` and `ROLLED_BACK`; `progress` the percent written while `DOWNLOADING` (`-1` otherwise); `installing` while an install or an upload holds the module; `repository` the GitHub repository it reads |
| `POST /api/ota` | `{"action":"check"}` | Looks for a newer release in the background: answers the GET at once (`CHECKING`); poll the GET for the end, within about 15 s. `409` with the reason while a check or an install runs, or without Wi-Fi |
| `POST /api/ota` | `{"action":"install","confirm":false}` | Installs the release the last check found (`"confirm":true` for one older than the firmware running): answers the GET at once (`DOWNLOADING`). The assistants stop, the file is downloaded, checked and installed, and the module restarts about a minute later, into the new firmware or, if the file was refused, into the one it had; the new firmware is kept only once its first-start checks pass (`CONFIRMING`, then `CONFIRMED`, or `ROLLED_BACK`). `409` with the reason with nothing to install, an older release without `confirm`, the module busy, or a new firmware still on trial |
| `POST /api/ota/upload` | The update file itself, `Content-Type: application/octet-stream`; `?confirm=1` for an older version | For a module that can't reach GitHub: the same encrypted file a release holds (`SL-VM-v1.1.0.bin`), with the same checks but no release list, so it must hold a release version newer than the firmware running unless `?confirm=1`. It answers once the file is written and checked, about a minute for 2.8 MB: `{"status":"installed","restarting":true}`, then the module restarts into it. `409` with the reason when it can't start (the module busy, a check or an install running, a new firmware still on trial, a size that doesn't fit a firmware slot), without reading the file, so a client still sending may see a reset instead; check `GET /api/ota` (`installing`, the state) and `GET /api/status` (`device_state` `IDLE`) first, as the portal does. `422` with the reason when the file is refused. Before anything is written (another product, an older version without `confirm`, a file not encrypted for this firmware, firmware built for other chip security: a release for a locked unit onto a board with development firmware or the reverse, or firmware from before 2026-12-11, which doesn't say) the module keeps running, reads the rest of the file and then answers, after about the time the file takes to send. After writing began (a damaged file, another key's signature) it restarts into the firmware it had, and the reply carries `X-Restarting: 1`. Either way `GET /api/ota` then says `FAILED` and `why` |

## Wi-Fi

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/scan` | | The networks in range, strongest first, each with its `ssid`, `rssi` and `auth` (a number: 0 is an open network, anything else needs a password). A scan takes a few seconds; one already running answers `503` |
| `POST /api/wifi` | `{"ssid":"...","pass":"..."}`; `"connect":false` saves it without joining | `{"status":"connecting"}` at once, then the module joins; poll `GET /api/status` for the result. The network is kept only once it has worked. With `"connect":false`, `{"status":"saved"}`. Up to 5 are kept; the module joins the strongest in range |
| `GET /api/wifi/saved` | | `{"networks":[{"ssid":"...","open":false,"connected":true}],"max":5}` |
| `POST /api/wifi/forget` | `{"ssid":"..."}` | Forgets one saved network |

## The assistants

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/config` | | Both pipelines (`pipelines`: `name` (the wake word), `stt`, `stt_lang`, `stt_model`, `brain`, `llm_model`, `tts`, `tts_model`, `tts_voice`, `mode`), whether each says a short phrase while it thinks (`filler`, such as `[true,true]`), their personalities (`prompts`, and `prompt_default`), the provider keys as their last four characters only (`credentials`: `<key>_set`, `<key>_hint`, and `weather_key_shared` and `search_key_shared`, true while the module's included daily lookups serve that tool because the owner has saved no key), `location`, `timezone` and `local_time`. The services are numbers. `stt`: 0 Sarvam, 1 OpenAI, 3 OpenRouter. `brain` (the language model): 1 OpenAI, 2 Sarvam, 3 OpenRouter. `tts`: 0 Sarvam, 1 OpenAI, 2 Wit.ai, 3 OpenRouter |
| `POST /api/config` | Any of: `pipelines` (as above; `mode` is 0, every tool, or 1, only the host board's and the script's tools, as `AT+PIPEMODE`), `filler`, `prompts`, `credentials` (a key per provider: `sarvam_key`, `openai_key`, `openrouter_key`, `witai_token`, `weather_key`, `search_key`; an empty or missing one keeps the saved key, and `"clear":["<field>", ...]` removes keys), `location`, `timezone`, `setup_skip` (a setup step to tick off: `"weather"`, the weather and search keys) | `{"status":"ok","reboot_required":false}`. Only a wake-word change needs a restart. After a save of the pipelines or keys the light breathes yellow until the module is ready |
| `GET /api/chats` | | The last 50 turns, newest first: `{"enabled":true,"loaded":true,"max":50,"chats":[{"n":31,"time":1796484093,"pipeline":1,"wake":"Blue Chip","source":"voice"\|"typed","outcome":"answered"\|"failed","heard":"...","reply":"...","did":"..."}, ...]}`. `time` is Unix seconds, or `null` before the clock was set; `did` is what the tools did, a line a call |
| `POST /api/chats` | `{"enabled":false}`, `{"enabled":true}`, `{"clear":true}` or `{"forget":true}` | Switches the history off (erasing it) or on, clears it, or only makes the assistants forget the conversation (as `AT+CHATCLR`). Erasing the history makes them forget too. During a turn the forgetting takes effect as the turn ends. Answers as the GET |

## Devices and actions

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/devices` | | Every device: `[{"name":"Fan","gpio":5,"pins":[5],"mode":1,"active_level":1,"state":1,"pwm_duty":50}, ...]`. `mode` is the kind: 0 on/off output, 1 PWM output, 2 on/off input, 3 analog input, 4 sensor. `pins` lists every GPIO of the device and `gpio` is the first; a device on your own board has `"host":true` and no pins. An on/off input adds its `level` and the word it `says` ("open"), an analog input its `adc_mv` and, when it is scaled, its `scale`, a sensor its `model`. A sensor, a scaled input and a value from your own board also have a `reading`, such as `{"temperature_c":24.5,"humidity_pct":61,"age_ms":800}`, or `{"error":"..."}` with the reason |
| `POST /api/devices` | The whole list, in the same form: `name`, `pins` (or `gpio`), `mode`, `active_level` (an output: 1, or 0 when it is on while its pin is low; an on/off input's pull: 1 up, 0 down, 2 none; an analog input's range: 0 for 0-3.1 V, 1 for 0-0.95 V), `host`; for on/off inputs `input_states` (`AUTO`, `OPEN`, `PRESSED`, `MOTION` or `ON`) and `input_reversed`; for analog inputs `scale`, two points such as `{"mv":[0,3300],"value":[0,100],"unit":"%"}`; for sensors `model` and, on I2C, `i2c_addr` | **Replaces every device,** so send the ones you keep too: read the list, change it, send it back. `{"status":"ok"}`, or `400` with the reason for a bad pin or kind |
| `POST /api/device/toggle` | `{"name":"Fan","state":1}` | Switches an output on (1) or off (0). `404` when no device has that name, `400` when it isn't an output |
| `POST /api/device/pwm` | `{"name":"Fan","duty":50}` | Sets a PWM output's duty, 0-100. `404` and `400` as above |
| `POST /api/device/read` | `{"name":"Door"}` | The device's value now, as `AT+DEVREAD`: `{"status":"ok","level":1,"mv":3300,"says":"closed"}` for a pin, `{"status":"ok","mv":0,"reading":{"temperature_c":24.5,"age_ms":800}}` for a sensor or a scaled input. On your own board, a value it hasn't reported lately is `"level":null` with the reason in `error` |
| `POST /api/i2cscan` | `{"sda":41,"scl":42}` | `{"found":[{"address":118,"may_be":"BME280 or BMP280"}, ...]}`: every device that answers on those two pins, with its address (118 is 0x76). `400` with the reason when a pin is in use |
| `GET /api/routines` | | Every action, as JSON (the form `AT+ROUTINEGET` gives, [AT_COMMANDS.md](AT_COMMANDS.md#actions)), with `running` and, for one that can't run, the reason in `broken` |
| `POST /api/routines` | The whole list of actions | Replaces every action, then answers as the GET. A bad action is `400` with the reason |
| `POST /api/routine/run` | `{"names":["Turn Left","Forward"]}` | `{"status":"started"}`, then runs them in order. One that can't run is `409` with the reason |
| `POST /api/routine/stop` | `{"name":"Turn Left"}` (no name: all) | Stops it, switching off what it switched on: `{"status":"stopped"}`, or `nothing_running` |
| `POST /api/device/control` | The assistants' `control_device` arguments: `{"device_name":"Fan","action":"on","level":80,"for_seconds":60}`. `action` is `on`, `off`, `toggle` or `blink`; `level` 0-100 goes with `on`; `after_seconds` (switch later) or `for_seconds` (switch for a while, then back), 1-86400; `count` (1-20) and `pulse_ms` (100-10000) go with `blink` | The tool's answer, such as `{"device":"Fan","switches_back":"off","in_seconds":60,"state":"on","level":80}`. A refusal is `400` with the tool's reason. The same as `AT+DEVCONTROL` |
| `POST /api/estop` | `{}` | The emergency stop, as `AT+ESTOP`: every action, timer and blink and the script stop, every output switches off, the status light goes off. `{"status":"stopped"}` |
| `POST /api/led` | `{"r":0,"g":80,"b":255,"brightness":60}` or `{"clear":true}` | Sets the RGB LED's colour, or clears it. Every value is 0-255, `brightness` too, and `r`, `g` and `b` are all needed |

## Sound

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/audio` | | `volume`, `mic_gain`, `mic_gain_live`, `ref_gain`, `autosens`, `autosens_margin`, `bargein`, `followup`, `followup_ms`, `followup_chat` (listen after any reply in a conversation, `AT+FOLLOWUP`'s `chat`), `followup_max` (read only), `portal_cue` |
| `POST /api/audio` | Any of those fields | Saves them |
| `POST /api/volume` | `{"volume":60}` | Sets the volume, 0-100 |
| `POST /api/audio/tone` | `{}` | Plays a test tone |
| `POST /api/listen` | `{"pipeline":1}` (2 when left out) | `{"status":"listening"}`: the module chimes and listens as after its wake word, then runs the whole turn (push-to-talk, as `AT+LISTEN`). `409` with the reason while it is busy, has no Wi-Fi or the pipeline can't run |
| `POST /api/ask` | `{"text":"is the door closed?","pipeline":2,"speak":true}`: 1 to 500 characters; pipeline 2 and speaking when left out | A turn from typed text, as `AT+ASK`: the assistant answers and acts as if it heard it. The reply comes once the assistant has answered, before it speaks (about 2-5 s): `{"reply":"The door is closed.","did":"read_device: door"}`, `did` a line per tool call. `400` for a bad request; `409` with the reason while the module is busy, has no Wi-Fi, the pipeline can't answer, or another typed question is being answered; `502` when the AI service failed; `504` after 45 s without an answer. Other requests are answered meanwhile. It is in the chat history as typed |
| `POST /api/models/add` | `{"role":"tts","model":"fish-audio/s2.1-pro","voice":"","language":"en"}`: role `stt`, `llm` or `tts`; `voice` only for `tts`, `language` for `stt` and `tts` | Tries any OpenRouter model on your own key and adds it to the module's models when it works, as `AT+MODELADD`. The reply comes when the test ends (up to 60 s): `role`, `model`, `label`, `voice` (what to save as `tts_voice`), `expires` (the day OpenRouter retires it, or `""`), `ms`, `said`, `heard`. `422` with the reason when the model doesn't work here, `409` while the module is busy, `504` when the test isn't done after 60 s. It changes no assistant: choose the model with `POST /api/config` |
| `POST /api/models/remove` | `{"role":"tts","model":"fish-audio/s2.1-pro"}` | Forgets a model you added. `409` while an assistant uses it |
| `POST /api/say` | `{"text":"Dinner is ready","pipeline":2}`: 1 to 500 characters, pipeline 1 or 2 (2 when left out) | `{"status":"speaking"}`, then says it in that pipeline's voice, as MCP's `speak` and `AT+SAY`. `400` with the reason when the text or pipeline is wrong, a voice turn is running, or the pipeline can't speak (its key, for example) |
| `GET /api/audio/levels` | | The levels now, in dB below full scale (`mic1_db`, `mic2_db`, `ref_db` the speaker's own signal, `clean_db` the cleaned speech) and as peaks (`mic1_peak`, ...), the room's noise floor (`noise_floor_db`), the level that starts a turn (`start_db`), whether it hears speech (`vad`), the mic gain in use (`mic_gain_live`), and the wake words heard since the start (`hits_pipe1`, `hits_pipe2`) |
| `GET /api/audio/record.wav?ch=<0-3>&sec=<1-5>` | | A WAV recording of one channel: 0 mic 1, 1 mic 2, 2 the echo reference (what the speaker plays), 3 the cleaned speech a turn hears (3 s when `sec` is left out) |
| `GET /api/audio/stream?ch=<0-3>` | | Live audio until the client closes it: a WAV header, then 16 kHz 16-bit mono PCM without end. One stream at a time: a new one ends the one before (`503` while that is still closing) |
| `GET /api/audio/utterance.wav` | | The last utterance the module captured |

## Script, MCP and the host port

| Method and path | Body | Reply |
| :--- | :--- | :--- |
| `GET /api/script` | | `{"state":"RUNNING","error":"","autostart":true,"held_back":false,"missed_events":0,"net_allow":"","heap":..,"heap_peak":..,"tools":[...],"limits":{...},"source":"..."}`, as `AT+SCRIPT?` with the source (`missed_events`: events dropped since it started, its queue of 16 full) |
| `POST /api/script` | Any of `source`, `autostart`, `net_allow` (the local addresses the script may reach), and `action`: `"run"` or `"stop"` | Saves, and runs or stops; answers as the GET. A script that doesn't start still answers `200`, with the reason in `error`, so read it. `400` when it can't be saved |
| `GET /api/script/log?since=<n>` | | `{"lines":["..."],"next":<n>}`: the script's console lines after `n`; ask from `next` next time |
| `GET /api/mcp` | | `{"enabled":true,"url":"http://<ip>/mcp","url_local":"http://semlab-ai-voice-module.local/mcp","token_hint":"****a1b2"}` |
| `POST /api/mcp` | `{"enabled":true}`, or `{"new_token":true}` | Switches the MCP server; switching it on for the first time, or `new_token`, makes a token and returns it whole (`token`), the only time it is shown ([MCP_SERVER.md](MCP_SERVER.md)) |
| `GET /api/hostport` | | `{"enabled":false,"running":false,"tx":43,"rx":44,"baud":115200,"bauds":[...],"pins":[...],"restart_needed":false}`, as `AT+HOSTPORT?`. `pins` lists every free header pin with `used_by` (the device on it, or ""), then GPIO 43 and 44, the pins marked TXD and RXD, with `"only":"tx"` and `"only":"rx"`: the host port takes each on that side alone |
| `POST /api/hostport` | `{"enabled":true,"tx":43,"rx":44,"baud":115200}` | Saves the host MCU's UART; it starts at the next restart |
