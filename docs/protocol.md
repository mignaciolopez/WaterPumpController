# WaterPumpController Protocol v1

Transport: WebSocket, text frames, one JSON object per frame.
Endpoint: `ws://<device>/ws/v1`

The version is part of the endpoint. **Messages carry no version field.**
A connection to an unsupported path (for example `/ws/v9`) is refused when it is opened.
A future `/ws/v2` can run next to `/ws/v1`.

## Message kinds

The first key tells you what a message is.

| Direction | Kind | Shape |
|---|---|---|
| client → device | command | `{"cmd":"<name>","id":<n>,"data":{...}}` |
| device → client | response | `{"id":<n>,"ok":true}` / `{"id":<n>,"ok":true,"data":{...}}` / `{"id":<n>,"ok":false,"err":"<CODE>"}` |
| device → client | event | `{"event":"<topic>","data":{...}}` |

- `id` is an integer from 0 to 2147483647 chosen by the client. Every command gets exactly one response with the same `id`.
- A command with a missing or invalid `id` gets `{"id":null,"ok":false,"err":"BAD_REQUEST"}`.
- Events are pushed to every connected client. They carry no timestamp; times inside `data` are Unix seconds (UTC).
- Field names are camelCase. Unknown extra fields in a command are ignored.
- Maximum message size: **1024 bytes**. Larger messages get `BAD_REQUEST`.

## Commands

### `state.get`
Snapshot of the pump and the water level.
```json
{"cmd":"state.get","id":1}
{"id":1,"ok":true,"data":{"pump":{...pump object...},"level":{"cm":45.2},"sensor":{"minDistanceCm":3,"maxDistanceCm":450},"weather":{"temperatureC":23.4,"humidity":61.0,"heatIndexC":24.0}}}
```

The `sensor` block says what the distance sensor can measure, so a client can scale its display or validate
input: `minDistanceCm` (the closest it can measure, 3 for the A02YYUW) and `maxDistanceCm` (the farthest, 450). It
describes the **distance** from the sensor to the water. The level is `heightCm - distance`, so it can range from
`max(0, heightCm - maxDistanceCm)` up to `heightCm - minDistanceCm` (137 for the default height of 140). The block is
only present when the device knows the sensor's range, and it is not repeated in the pushed events.

The `weather` block (temperature in degrees Celsius, relative humidity in percent, and the heat index, all with
0.1 resolution) is only present when the device has a DHT sensor. While there is no valid reading (just after boot, or
after three failed readings in a row) its three values are `null`. A single failed reading keeps the last good value.

### `pump.set`
Turn the pump on or off. Safety rules still apply: a start can be refused (`PUMP_COOLDOWN`,
`PUMP_TOO_SOON`, `HIGH_LEVEL`, `PUMP_FAULT`) and a stop right after a start is refused
(`PUMP_TOO_SOON`). `on` must be a JSON boolean.
```json
{"cmd":"pump.set","id":7,"data":{"on":true}}
{"id":7,"ok":true}
{"id":7,"ok":false,"err":"PUMP_COOLDOWN"}
```

### `settings.get`
```json
{"cmd":"settings.get","id":2}
{"id":2,"ok":true,"data":{"heightCm":140,"criticalLevelCm":20, ...}}
```

### `settings.set`
Updates one or more settings **atomically**: either all values are applied or none. Values must be
integers (settings may be negative where the range allows). Up to 24 values per command. On success a `settings.changed` event follows.
```json
{"cmd":"settings.set","id":3,"data":{"minLevelCm":90,"heightCm":100}}
{"id":3,"ok":true}
{"id":3,"ok":false,"err":"INVALID_VALUE"}
```

## Events

### `pump.state`
Sent whenever the pump state changes.
```json
{"event":"pump.state","data":{"mode":"running","on":true,"cooldown":false,"fault":"none","onAt":1767000000,"offAt":1766990000,"cooldownAt":0}}
```
- `mode`: `idle`, `running`, `cooldown`, `fault`
- `fault`: `none`, `noTime` (clock not synced), `sensorInconsistent` (high sensor wet while low sensor dry)
- `onAt`, `offAt`, `cooldownAt`: Unix seconds of the last start, last stop and cooldown start (0 = never)

### `tank.level`
Water level above the tank bottom, 0.1 cm resolution. `null` when unknown (not enough valid readings).
```json
{"event":"tank.level","data":{"cm":45.2}}
{"event":"tank.level","data":{"cm":null}}
```

### `tank.weather`
Temperature and humidity at the tank, from the DHT sensor. Sent when a reading changes (0.1 resolution) and once after
start-up. Only sent by devices that have a DHT sensor. All three values are `null` while there is no valid reading.
```json
{"event":"tank.weather","data":{"temperatureC":23.4,"humidity":61.0,"heatIndexC":24.0}}
{"event":"tank.weather","data":{"temperatureC":null,"humidity":null,"heatIndexC":null}}
```

### `tank.xkc`
The XKC level sensors: `true` when a sensor detects water, `false` when it does not, `null` while its state is not confirmed
(just started, or the sensor node that has it cannot be reached). Only the sensors the device has (or its sensor node has) are
in `data`. `approaching` says, for each sensor, whether it sees water that is not confirmed yet (the state is still `false` until `xkcConfirmS` seconds have passed); `leaving` the other way round (it no longer sees water, the state is still `true`). Sent when a state changes and once after start-up. The same object is `xkc` in the state.
```json
{"event":"tank.xkc","data":{"low":true,"high":false,"approaching":{"low":false,"high":false},"leaving":{"low":false,"high":false}}}
{"event":"tank.xkc","data":{"low":null,"high":null}}
```

The `level` object also carries `heightCm`, the height of the tank it belongs to, so a client can show a percentage:
`{"cm":52.3,"heightCm":140.0}`.

### `settings.changed`
Same data object as the `settings.get` response.

## Settings

| Name | Default | Range | Meaning |
|---|---|---|---|
| `heightCm` | 140 | 20..450 | Tank height |
| `criticalLevelCm` | 20 | 0..450 | Currently unused (night mode is off) |
| `minLevelCm` | 50 | 0..450 | Currently unused |
| `distanceMarginCm` | 2 | 0..50 | Distance kept from the closest distance the sensor reads (3 cm for the A02YYUW): the tank is 100 % full at `heightCm` - 3 - this margin (`level.maxCm`) |
| `filteredDistanceOffsetCm` | 0 | 0..100 | Distance sensor offset |
| `radarDelayS` | 1 | 1..3600 | Seconds between distance readings |
| `medianWindow` | 5 | 1..15 | Readings used for the median |
| `weatherDelayS` | 30 | 2..3600 | Seconds between temperature/humidity readings (a DHT needs at least 2 s) |
| `pumpMinRunS` | 10 | 0..600 | Minimum seconds ON before a stop request is accepted |
| `pumpMinRestartS` | 10 | 0..600 | Minimum seconds OFF before the next start |
| `pumpMaxTimeOnM` | 20 | 1..240 | Longest continuous run (minutes), then forced stop + cooldown |
| `pumpCooldownTimeM` | 60 | 1..1440 | Lockout after a max-on-time stop (minutes) |
| `pumpMode` | 1 | 0..3 | 0 by hand, 1 XKC, 2 level (XKC ignored), 3 XKC with the level as backup |
| `pumpAtNight` | 1 | 0..1 | 1 = may start by itself at night; 0 = never |
| `levelStopPercent` | 95 | 1..100 | Level modes: stop at this percent of the full tank |
| `levelLostStopS` | 60 | 5..3600 | Level modes: seconds without a level before a running pump stops |
| `levelConfirmS` | 10 | 0..600 | Level modes: seconds a start or stop condition must hold before the pump acts |
| `nightStartHour` | 22 | 0..23 | Currently unused (night mode is off) |
| `nightEndHour` | 8 | 0..23 | Currently unused (night mode is off) |
| `utcOffsetHours` | -3 | -12..14 | Local time = UTC + this offset (whole hours, no daylight saving). -3 = UTC-3 |
| `remotePollS` | 5 | 1..120 | Seconds between the requests to the sensor node (must stay below `remoteTimeoutS`) |
| `watchdogDelayS` | 60 | 10..3600 | Seconds between network checks (ping to the router) |
| `maxReconnects` | 10 | 1..100 | Failed reconnect rounds before the device restarts |
| `xkcConfirmS` | 5 | 0..60 | Seconds a level sensor must read the same before the pump reacts (0 = at once) |
| `logRoutineRequests` | 0 | 0..1 | 1 = log the web page's routine reads (`GET` info, state, settings, wifi, log) |

Rules between settings: `criticalLevelCm < minLevelCm < heightCm`, and `remotePollS < remoteTimeoutS`.
The table in `src/core/Settings.cpp` is the source of truth; this table must match it.

## Error codes

| Code | Meaning |
|---|---|
| `BAD_REQUEST` | Not valid JSON, not an object, missing/invalid `id` or `cmd`, wrong field types, empty or oversized data |
| `UNKNOWN_COMMAND` | `cmd` is not a known command |
| `UNKNOWN_FIELD` | A setting name does not exist (or is too long) |
| `INVALID_VALUE` | A setting value is not an integer, is out of range, or breaks the rule between settings |
| `PUMP_COOLDOWN` | Pump is locked out after running too long |
| `PUMP_TOO_SOON` | Start/stop refused to avoid rapid cycling |
| `HIGH_LEVEL` | Tank is full, the pump will not start |
| `PUMP_FAULT` | Pump is in fault (clock not synced, or inconsistent level sensors) |
| `NOT_AVAILABLE` | The device does not have that feature (for example no pump) |
| `UNAUTHORIZED` | `settings.set` from a connection without a live session (connect with `/ws/v1?token=<token>`, the token `POST /api/v1/login` gives) |
| `TOO_MANY_ATTEMPTS` | Too many wrong logins in a row (REST `/login` only) |
| `INTERNAL` | Unexpected device error |

## Clients and connections
A client's id in the device log and in `WS #<n>` lines is its socket number; it has no meaning for clients. The
device serves at most 6 connections at once (REST and WebSocket together); when more arrive, the one idle the
longest is dropped. Messages are limited to 1024 bytes: a larger message closes the connection.

## Trying it from Windows
`tools/ws-check.ps1` connects to `/ws/v1`, sends `state.get` and `settings.get`, and prints every message the
device sends (answers and pushed events) for a few seconds. No extra tools are needed.
```powershell
.\tools\ws-check.ps1 -Ip 192.168.100.247 -Seconds 30
.\tools\ws-check.ps1 -Send '{"cmd":"pump.set","id":5,"data":{"on":false}}'
```
Make a REST call from another window while it runs to see the events it causes.

## Logging
On the serial console (tag `WS`, Info level) the device logs clients connecting and disconnecting, every command
it receives and every answer it sends (long answers are cut after 100 characters). Pushed events are not logged.
```
[I][WS] Client #3 connected from 192.168.100.5
[I][WS] WS #3 received: {"cmd":"state.get","id":1}
[I][WS] WS #3 answered: {"id":1,"ok":true,"data":{"pump":{"mode":"idle","on":false,"cooldown":false,"fault":"none",...
```

## Compatibility rules
- Adding a new command, event, field or error code does not change the version. Clients must ignore what they do not know.
- Renaming or removing anything, or changing a meaning, requires a new version (new endpoint path).
- Changes to this document need explicit approval (see `constitution.md`).
