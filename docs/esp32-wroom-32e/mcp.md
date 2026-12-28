# The tizix MCP server (mcpd)

How to drive tizix on an ESP32 from an AI client (Claude Code and others) over MCP.
Only for `esp32-wroom-32e`: it needs WiFi, so it does not work under QEMU.

## 1. Start it (on the ESP32)

These lines in `/etc/rc` start it at boot:

```
esp32d &
mcpd &
```

- `mcpd [PORT]` listens on PORT, 8000 when left out.
- `esp32d` is the daemon that serves the `esp32_device` tool.  Without it, `esp32_device` answers "esp32d is not running".
- In the repository's `arch/esp32-wroom-32e/etc/rc` the mcpd line is commented out: uncomment it to use it.
- Check the IP address with `ifconfig`.  Without `ip=` in `/etc/wifi` it is taken by DHCP.
- `ps` shows whether it runs (a `mcpd` line).

## 2. Register it with a client

The address is `http://<the ESP32's IP>:8000/mcp`.  The path is not looked at, so others work too.

### Claude Code

```
claude mcp add --transport http --scope user tizix http://<the ESP32's IP>:8000/mcp
claude mcp list          # "tizix: ... Connected" means it works
```

- To use a name, put one such as `esp32.local` in the hosts file and use it in the URL.
- Sessions started after registering can use it.  The tools are named `mcp__tizix__run` and so on.

### Gemini CLI (not tried)

This in `~/.gemini/settings.json` should work; it has not been tried.

```json
{ "mcpServers": { "tizix": { "httpUrl": "http://<the ESP32's IP>:8000/mcp" } } }
```

### By hand (to check it)

```
curl -s -X POST http://<IP>:8000/mcp -H 'Content-Type: application/json' \
  -d '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"run","arguments":{"command":"ps"}}}'
```

The regression test is `python/test_mcpd.py` (real board only: it is skipped without `TIZIX_HW`).

## 3. Tools

| Tool | Arguments | What it does | Limits |
|---|---|---|---|
| `run` | `command` | Runs one tizix command and returns its output and `[exit N]` | The first 3KB of output; killed after 30 s; no `\|` or `>` |
| `read_file` | `path` | Reads a file | The first 3KB |
| `write_file` | `path`, `content` | Writes a file (overwrites it) | Under 1KB |
| `list_dir` | `path` (`/` when left out) | Lists a directory: directories end in `/`, files show their size | — |
| `esp32_device` | `request` | Asks esp32d to work a peripheral | The arguments of the `esp32-*` commands |

- A `run` whose exit code is not 0 comes back as an error: 127 for a command not found, 126 when no slot is free,
  130 when it was killed.
- `esp32_device`'s `request` is "device arguments…":
  - `gpio 2 1` / `gpio 2 toggle` / `gpio 5 in up`
  - `rgb red` / `rgb 0 0 40` / `rgb off` (on the Freenove board, the WS2812 on GPIO16)
  - `pwm 5 1000 50` / `pwm 5 off`
  - `adc 34` (ADC1, GPIO 32-39)
  - `i2c scan` / `i2c read ADDR REG [N]` / `i2c write ADDR BYTE…` (SDA=21 SCL=22 by default; `-p SDA SCL` changes them)
  - `spi 0x9f 0 0` (SCK=18 MOSI=23 MISO=19 CS=5 by default; `-p` changes them)
  - GPIO 6-11 (the flash) and GPIO 1 / 3 (the console) are refused.
  - A request that only sets something (`gpio 2 1`, `rgb …`) answers with an empty reply.

## 4. Limits and cautions

- **No authentication and no encryption.**  Use it inside a LAN only; never where it can be reached from outside.
- **One request at a time, in order** (an iterative server, no fork).
  - Besides the one being served, the kernel (knet) keeps up to 3 waiting connections; a waiting one is dropped after 10 s.
  - A request queued behind a long `run` is cut after 10 s.
  - Five short requests at once were checked to go through.
- **The kernel has one TCP connection in all.**  While mcpd runs, other TCP commands (curl, telnet, nc) cannot be used.
- `run` takes the output through a redirection to a file (`/mcpd.out`), so:
  - other console output printed meanwhile is mixed in;
  - redirection cannot be used inside `run`.
- **It sometimes fails with ECONNRESET.**  Sending again goes through.  The cause is not known yet.
- **The web protection of some Windows security software can break plain HTTP replies** (it rewrites Content-Length
  to chunked).  Then add `http://<IP>:8000/*` to its exceptions.
- A reset or power-off just after boot, while the log is written, can lose 4KB of the FAT.  Do not cut the power while
  it writes.

## 5. The transport (how it is implemented)

- The smallest form of MCP's Streamable HTTP: one JSON-RPC request by POST, one `application/json` reply.
- GET (SSE) answers 405, a notification (no `id`) 202.  There is no session id.
- `initialize` returns the `protocolVersion` the client sent.
- Four methods: `initialize`, `ping`, `tools/list`, `tools/call`.
- `Connection: close` on every request.  After the reply it waits up to 2 s for the other side to close (so that
  TIME_WAIT does not keep it from listening again).
- A request may be up to 2KB (413 beyond).  It answers `Expect: 100-continue`.
- The code: `user/mcpd.c` (an ARCH_UCMDS command of esp32) and `arch/esp32-wroom-32e/net/knet.c` (listening and the wait queue).
