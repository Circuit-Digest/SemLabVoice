# SemLab AI Voice Module: MCP server

The module can act as an MCP (Model Context Protocol) server. AI apps on the same network, such as an AI agent on a computer, Claude Code or Home Assistant, can then discover and use its tools:
- switch and dim its devices;
- run its actions;
- read its sensors;
- set its light and volume;
- make it speak;
- read its status.

The server is off until you switch it on. Every request needs an access token.

## Switching it on

| Where | How |
| :--- | :--- |
| Portal | Settings › AI agents (MCP) › "Let AI apps control the module". The page shows the address and the settings any MCP app needs (URL and header), ready to copy. The whole token appears once, when it is made (switching the server on the first time, or "New token"): copy it then. Afterwards the page shows only its last four characters. |
| AT | `AT+MCP=1` turns it on, and shows the token when it makes one. `AT+MCP?` gives the address, `AT+MCPTOKEN?` the token's last four characters, and `AT+MCPTOKEN=NEW` replaces it and shows the new one. See [AT_COMMANDS.md](AT_COMMANDS.md). |

The address is `http://<module IP>/mcp`, or `http://semlab-ai-voice-module.local/mcp` where the computer resolves `.local` names. A second module on the same network gets the name `-2`.

## Connecting a client

**Claude Code:**

```
claude mcp add --transport http semlab http://192.168.0.42/mcp --header "Authorization: Bearer <token>"
```

**Any client that speaks Streamable HTTP:** the URL, plus one header:

```json
{ "url": "http://192.168.0.42/mcp", "headers": { "Authorization": "Bearer <token>" } }
```

**By hand, with curl**, to see what the module offers:

```
curl -s http://192.168.0.42/mcp -H "Authorization: Bearer <token>" -H "Content-Type: application/json" \
     -H "MCP-Protocol-Version: 2025-11-25" -d '{"jsonrpc":"2.0","id":1,"method":"tools/list"}'
```

### From Claude's web, desktop and phone apps

The server answers on your local network only. Claude's **custom connectors** (claude.ai, Claude Desktop, the Claude mobile apps) don't connect from your device: they connect from Anthropic's cloud, so they need a server on the public internet, over HTTPS on port 443. They can't reach the module's local address, even from a phone on the same Wi-Fi. Claude Code, which runs on your computer, can.

To use the Claude apps anyway, run a **tunnel** on a computer on the same network as the module. It gives a public HTTPS address that forwards to the module:

1. Start the tunnel to the module's address, for example with Cloudflare's `cloudflared`:
   ```
   cloudflared tunnel --url http://192.168.0.42:80
   ```
   It prints an address such as `https://word-word-word.trycloudflare.com`. ngrok or Tailscale Funnel work the same way. Give the module a fixed address on your router, so it doesn't change under the tunnel.
2. On claude.ai or Claude Desktop, open Customize › Connectors › Add › Custom › Web. Enter the tunnel's address with `/mcp` at the end (`https://word-word-word.trycloudflare.com/mcp`).
3. Under **Authentication** choose "No sign in", and under **Request headers** add `Authorization` with the value `Bearer <token>`.
4. In the connector's tool permissions, set the tools that switch things (`control_device`, `run_action`, `emergency_stop`, `speak`) to "Needs approval".
5. Enable the connector in a chat, in any of the apps, and ask "what is the SemLab module's status?".

While the tunnel runs, **anyone who has its address and the token can control the module**, and the token is the only protection. Stop the tunnel when you're done and make a new token afterwards. A quick tunnel gets a new address each time it starts; the connector must then be removed and added again with the new one. Not yet tried end to end with a Claude connector.

## Protocol

- **Transport.** Streamable HTTP, POST only: one JSON-RPC message per request, answered with `application/json`. A notification is answered with `202 Accepted` and no body. `GET` and `DELETE` get `405`: there is no event stream and no session, and the module never sets `Mcp-Session-Id`.
- **Versions.** The module serves both eras, deciding per request:
  - **`2026-07-28`, stateless.** A request carries `io.modelcontextprotocol/protocolVersion` in `params._meta`. Its `MCP-Protocol-Version`, `Mcp-Method` and `Mcp-Name` headers must match the body (a Base64 `=?base64?…?=` value is decoded first); otherwise the reply is `400` with error `-32020`. An unknown version gets `400` with error `-32022`, listing the versions served. An unknown method gets `404` with `-32601`. `server/discover` lists the versions served, the capabilities and the server's name.
  - **`2025-11-25`, `2025-06-18` and `2025-03-26`, with the `initialize` handshake.** `initialize` answers with the requested version if it is one of these, otherwise with `2025-11-25`. Later requests may carry `MCP-Protocol-Version`; without it, `2025-03-26` is assumed, and an unknown version gets `400`.
- **Capabilities.** Tools only, with `listChanged` false. The tool list follows the module's devices and actions, so a client should call `tools/list` again after those change.
- **Errors.**
  - **Protocol errors:** `-32700` (not JSON), `-32600` (not a JSON-RPC request, or a batch: batches are refused), `-32601` (unknown method) and `-32602` (an unknown tool, or arguments that aren't an object).
  - **A tool that fails** answers normally with `isError: true` and a text saying why (`"no device named 'Garage'"`), so the agent can correct itself.

## Tools

The same tools as the pipelines' LLMs (in `LOCAL` mode), built from the same definitions, so they always match, except the `say` argument the LLMs' action tools carry for the module's spoken confirmation. The device and action tools list the module's own device and action names in their schemas.

| Tool | What it does | Read-only |
| :--- | :--- | :--- |
| `control_device` | Change one of the user's outputs: `action` `on`, `off`, `toggle` or `blink`, with `level` (0-100, dimmable devices only), `after_seconds` (switch later, to that level if one is given), `for_seconds` (switch now and back later, a level back to the level it had; with `blink`, blink once a second that long), `count` and `pulse_ms` (with `blink`). Its device list holds only outputs, and its description says which are dimmable. A timer is forgotten if the module restarts. | no |
| `read_device` | Read one device, or all of them when none is named: an output's state and level, a digital input's state in words (`"state": "open"`: open/closed, pressed/released, motion/no motion or on/off, as `AT+DEVSTATES` sets it), a built-in sensor's or scaled input's readings with the unit in each key (`temperature_c`, `humidity_pct`, `pressure_hpa`, `distance_cm`, `light_lux`, or `value` and `unit`) and their age, an analog input's millivolts. Each answer names the device's kind in words. A device with no reading is an error that says why. Its description lists the sensors and what each measures. | yes |
| `get_module_status` | Battery, Wi-Fi network and signal, IP address and portal URLs, whether each assistant can run and why not, the actions running, the speaker volume, state (idle, listening, …), firmware, uptime and free memory | yes |
| `emergency_stop` | Stop every action, timer, blink and the script, switch every output off and the status light off (marked destructive) | no |
| `run_action`, `stop_action` | Run or stop the user's actions (only when there are some). Stopping when nothing runs is an error. | no |
| `set_rgb_led` | The status light: a named colour or any `rgb` value (`[r, g, b]`, 0-255), off, brightness (alone, or with a colour), blink, or an effect (`breathe`, `rainbow`) for up to 60 s, after which the light goes back to what it showed. For a random colour the agent picks the `rgb` values. | no |
| `set_speaker_volume` | Speaker volume: `volume` 0-100, or `change` `up` or `down` by 10 | no |
| `get_date_info` | A date's weekday and distance in days | yes |
| `speak` | Say a text on the speaker, in pipeline 1's or 2's voice, using that pipeline's TTS. Refused while a voice turn runs. | no |

A device is found by its exact name (case aside); any other name is refused with the real names, and so is an argument outside its range or a combination that can't mean one thing, so the agent can call again. Until 2026-11-21 there were 18 tools: `toggle_device`, `pulse_device`, `set_device_timer`, `read_sensor`, `get_device_status`, `list_devices`, `get_battery_status`, `get_network_info`, `get_system_diagnostics` and `get_status` were merged into the ones above, and a client that kept their names must change them.

`get_weather` and `web_search` are not offered: they would spend the customer's own paid keys, or the daily lookups SemLab's built-in keys allow each module, and agents have their own. Nor is `ask_user`, which the pipelines' LLMs call to open the mic for the user's answer: an MCP client holds no voice turn.

**Tools of the host MCU.** Every tool a host board registered with `AT+TOOLADD` is offered too, with its own name, description and schema, after the tools above. A call is passed to the host as `+EVT:TOOLCALL` and the host's `AT+TOOLRESULT` is the result (see [AT_COMMANDS.md](AT_COMMANDS.md#host-defined-llm-tools)). If no host answers within the host tool time (`AT+HOSTCFG`, 5 s by default), the call fails with `isError: true` and "The host did not answer". A result that is a JSON object with an `error` field is an error too. The module can't know what a host tool does, so it carries no annotations, and a client applies the spec's defaults (it may change things, and reach outside the module).

**Devices on the host MCU** (`AT+DEVADD ...,HOST,...`) need no tools of their own: `control_device`, `read_device` and the rest take them by name like devices on the module's pins.

**Tools of the user's script.** Every tool the user's [Lua script](SCRIPTING.md) defines with `semlab.tool` is offered too, with its name, description and schema, while the script runs. The script answers within 8 s, or the call fails with `isError: true` ("The script did not answer in time"); a tool that raises an error fails with its reason. Like a host tool, it carries no annotations. Call `tools/list` again after the script is changed, started or stopped.

Each of the module's own tools carries MCP annotations (hints a client must treat as untrusted, says the spec):
- `readOnlyHint` on the reads (`read_device`, `get_module_status`, `get_date_info`);
- `destructiveHint` true only for `emergency_stop`;
- `idempotentHint` only for `set_speaker_volume` and `stop_action` (a toggle or a blink does something new each time);
- `openWorldHint` false, since each acts only on the module.

## Security

- **Token.** It is 32 hex digits (128 bits) from the chip's random number generator, kept in NVS, and compared in constant time. The module shows it whole only in the reply that makes it, on the portal or over AT: a page, an app or a host that reads the module later gets its last four characters. A wrong or missing token gets `401` with `WWW-Authenticate: Bearer`. A new token (portal or `AT+MCPTOKEN=NEW`) locks out every client that holds the old one. A factory reset switches the server off and erases the token.
- **Plain HTTP.** Anyone on the same Wi-Fi who can watch the traffic can read the token. Use the server on networks you trust, and make a new token if it leaks. The module isn't reachable from the internet unless the router forwards a port to it or a tunnel exposes it; don't forward a port, and run a tunnel only while you use it (above).
- **Origin.** A request from a web page carries `Origin`. It must name the module (the address the request arrived on, or its mDNS name `semlab-ai-voice-module.local`, with or without `.local`) or the computer itself (`localhost`, `127.0.0.1`); otherwise the reply is `403`. It is never compared with the request's `Host`: under DNS rebinding a web site's page sends its own domain name as both. A request without `Origin` (an agent, a command-line client, a tunnel) goes on to the token check.
- **Setup hotspot.** The server never answers through the setup hotspot: it answers `403` there, whatever the token.
- **Rate.** At most 20 requests in a burst, then 5 a second; beyond that the reply is `429`.
- **Log.** The module logs each tool call by name and the reason for each refused request (no token, a wrong token, a foreign `Origin`, the rate limit), at info level on its USB console, never the token. A client that can't get in shows up there. A connector's first contact, made without credentials to find out how the server authenticates, is refused for having no token: that is expected.

## Limits

- **Body:** a request body is at most 16 KB, and its headers together at most 1 KB (ESP-IDF's `CONFIG_HTTPD_MAX_REQ_HDR_LEN`). MCP clients send about 450 bytes.
- **Shared web server:** the server shares the portal's web server, which handles one request at a time, and its 7 connections. A call to a host tool holds it while it waits for the host, so the portal answers late for up to the host tool time.
- **Stack:** a tool call runs on the web server's task (an 8 KB stack). The module logs a warning if a call comes within 1 KB of its end.
