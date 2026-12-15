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
- Maximum message size: **1536 bytes**. Larger messages get `BAD_REQUEST`.

## Commands

### `state.get`
Snapshot of the pump and the water level.
```json
{"cmd":"state.get","id":1}
{"id":1,"ok":true,"data":{"pump":{...pump object...},"level":{"cm":45.2},"sensor":{"minDistanceCm":3,"maxDistanceCm":450},"weather":{"temperatureC":23.4,"humidity":61.0,"heatIndexC":24.0},"battery":{"connected":true,"volts":3.92,"percent":70,"status":"ok"}}}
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
- `fault`: `none`, `noTime` (clock not synced), `sensorInconsistent` (high sensor wet while low sensor dry), `noLevel` (the Water level mode has had no level for `levelLostStopS` seconds), `pumpDry` (the water did not rise after a start three times in a row; latched until `POST /api/v1/pump/clear`)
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

The `level` object carries only the reading: `cm` and `distanceCm` (what the sensor measured): `{"cm":52.3,"distanceCm":87.7}`. The
tank's scale is **not** sent with every reading: a client takes the tank height, the margin and the start and stop levels from the
settings (`heightCm`, `distanceMarginCm`, `minLevelCm`, `criticalLevelCm`, `levelStopPercent`) of the device that has the distance
sensor, and the sensor's range from the state's `sensor` block: 100 % is `heightCm - sensor.minDistanceCm - distanceMarginCm`. A pump
board that takes the level from a sensor node gets those settings from the board (see `remote.settings`).

The state also carries `settingsRev`, a number that changes whenever the device's settings change (a hash of every value, never 0): a
client that holds a copy of the settings reads them again when it sees a new one.

### `remote.settings`
Only on a board that takes sensor data from a sensor node. Pushed when the board has a new copy of the node's sensor settings (read at
start, when the Settings page opened, or because the node's `settingsRev` changed). The same object as `GET /api/v1/remote/settings`:
`known` (a copy exists), `fresh` (read from the node since the address was set or the device started; false: it may be old), `ageS`
(when fresh) and `settings` (the node's `heightCm`, `minLevelCm`, `criticalLevelCm`, `levelStopPercent`, `distanceMarginCm`,
`filteredDistanceOffsetCm`, `radarDelayIdleS`, `radarDelayActiveS`, `medianWindow`, `weatherDelayS`, `xkcConfirmS`, `xkcReadIdleS` and
`xkcReadActiveS`, when known).

```json
{"event":"remote.settings","data":{"known":true,"fresh":true,"ageS":2,"settings":{"heightCm":20,"minLevelCm":5,"criticalLevelCm":2,"levelStopPercent":92,"distanceMarginCm":1,"filteredDistanceOffsetCm":0,"radarDelayIdleS":10,"radarDelayActiveS":1,"medianWindow":5,"weatherDelayS":30,"xkcConfirmS":5,"xkcReadIdleS":2,"xkcReadActiveS":1}}}
```

### `tank.battery`
Pushed when the battery state changes (only on a device whose profile has a battery). `volts` has a 0.01 resolution; `volts` and
`percent` are `null` before the first reading, `percent` also while no battery is connected. `status` is `unknown`, `none` (below 2 V or above 4.8 V: no
battery connected), `ok`, `low` or `critical` (the thresholds are settings).

```json
{"event":"tank.battery","data":{"connected":true,"volts":3.92,"percent":70,"status":"ok"}}
{"event":"tank.battery","data":{"connected":false,"volts":null,"percent":null,"status":"unknown"}}
```

### `settings.changed`
Same data object as the `settings.get` response.

## Settings

| Name | Default | Range | Meaning |
|---|---|---|---|
| `heightCm` | 140 | 20..450 | Distance from the distance sensor down to the bottom of the empty tank, in cm. The reported level is heightCm minus the measured distance. |
| `minLevelCm` | 50 | 0..450 | Level at or below which the pump starts by day (level modes). Must stay above criticalLevelCm. |
| `criticalLevelCm` | 20 | 0..450 | Level at or below which the pump starts at night (level modes, needs pumpAtNight = 1). Must stay below minLevelCm. |
| `distanceMarginCm` | 2 | 0..50 | Distance kept from the sensor's closest limit (3 cm for the A02YYUW). The tank is 100 % full at heightCm minus that minus this margin. |
| `filteredDistanceOffsetCm` | 0 | 0..100 | Added to the measured distance before the level is computed, in cm. |
| `radarDelayIdleS` | 10 | 1..3600 | Seconds between distance readings while the pump is off. At least radarDelayActiveS. |
| `radarDelayActiveS` | 1 | 1..3600 | Seconds between distance readings while the pump is on. At most radarDelayIdleS. |
| `xkcReadIdleS` | 2 | 1..60 | Seconds between XKC sensor readings while the pump is off. At least xkcReadActiveS. |
| `xkcReadActiveS` | 1 | 1..60 | Seconds between XKC sensor readings while the pump is on. At most xkcReadIdleS. |
| `medianWindow` | 5 | 1..15 | Number of distance readings the median is taken over. |
| `weatherDelayS` | 30 | 2..3600 | Seconds between temperature and humidity readings (a DHT sensor needs at least 2). |
| `pumpHoldS` | 10 | 0..600 | Minimum seconds the pump stays in its state (on or off) before a request to change it is accepted. Safety stops are never delayed. |
| `pumpMaxTimeOnM` | 20 | 1..240 | Longest continuous run in minutes; then the pump is stopped and put on cooldown. |
| `pumpProveReadings` | 3 | 0..20 | After the pump starts, how many level readings are looked at: at least one must be higher than the level before the start, or the water is not rising (PUMP_DRY, see the Guide). 0 = no test. |
| `pumpCooldownTimeM` | 60 | 1..1440 | Minutes the pump is locked out after a maximum-run stop. |
| `pumpMode` | 1 | 0..3 | 0 = by hand only, 1 = XKC sensors, 2 = water level (XKC ignored), 3 = XKC sensors and level together (needs xkcLowCm and xkcHighCm). |
| `pumpAtNight` | 1 | 0..1 | 1 = the pump may start by itself at night; 0 = it never does (by hand it still can). |
| `xkcLowCm` | 0 | 0..450 | Mode 3: height of the XKC low sensor, cm from the bottom (day start level). 0 = not set. |
| `xkcHighCm` | 0 | 0..450 | Mode 3: height of the XKC high sensor, cm from the bottom (stop level). 0 = not set. |
| `levelStopPercent` | 95 | 1..100 | Level modes: stop at or above this percent of the full tank. |
| `levelLostStopS` | 60 | 5..3600 | Seconds without a level before a running pump is stopped (level modes). Then the Water level mode is in fault, and every mode shows the green and red light. |
| `levelConfirmS` | 10 | 0..600 | Level modes: seconds the start or stop level must hold before the pump acts. 0 = at once. |
| `nightStartHour` | 22 | 0..23 | Local hour the night starts (see pumpAtNight). |
| `nightEndHour` | 8 | 0..23 | Local hour the night ends (see pumpAtNight). |
| `ledDayPercent` | 100 | 0..100 | Brightness of the RGB LED by day, in percent. 0 = off (a fault, in red, is still shown, at full brightness). |
| `ledNightPercent` | 20 | 0..100 | Brightness of the RGB LED during the night hours (nightStartHour to nightEndHour), in percent. 0 = off (a fault is still shown, at the day brightness). |
| `utcOffsetHours` | -3 | -12..14 | Local time = UTC + this offset, in whole hours (-3 = Argentina). No daylight saving. |
| `xkcConfirmS` | 5 | 0..60 | Seconds an XKC sensor must read the same before the pump reacts. 0 = at once. |
| `remoteTimeoutIdleS` | 40 | 2..120 | Pump off: seconds without fresh data from the sensor node before it counts as lost. Above remotePollIdleS. |
| `remoteTimeoutActiveS` | 10 | 2..120 | Pump on: seconds without fresh data before the node counts as lost, and the pump is stopped. Above remotePollActiveS. |
| `remotePollIdleS` | 30 | 1..120 | Pump off: seconds between the requests to the sensor node. At least remotePollActiveS, below remoteTimeoutIdleS. |
| `remotePollActiveS` | 5 | 1..120 | Pump on: seconds between the requests to the sensor node. At most remotePollIdleS, below remoteTimeoutActiveS. |
| `watchdogDelayS` | 60 | 10..3600 | Seconds between network checks (a ping to the router). |
| `maxReconnects` | 10 | 1..100 | Failed reconnect rounds in a row before the board restarts. |
| `batteryCalibrationMv` | 0 | -500..500 | Millivolts added to the measured battery voltage, to make it match a multimeter. |
| `batteryReadS` | 10 | 1..3600 | Seconds between battery measurements (each is the average of several samples). |
| `batterySamples` | 16 | 1..64 | ADC samples averaged in each battery measurement (more = steadier, a little slower). |
| `batteryType` | 0 | 0..2 | The kind of cell: 0 = LiPo / Li-ion (4.20 V full, 3.30 V empty), 1 = LiFePO4 (3.60 V full, 2.80 V empty), 2 = Custom (the six batteryCustomMv settings). |
| `batteryCustomMv100` | 4200 | 1000..5000 | Custom battery: the voltage in mV at 100 %. Each of the six voltages must be lower than the one before. |
| `batteryCustomMv75` | 3950 | 1000..5000 | Custom battery: the voltage in mV at 75 %. Lower than the one at 100 %. |
| `batteryCustomMv50` | 3800 | 1000..5000 | Custom battery: the voltage in mV at 50 %. Lower than the one at 75 %. |
| `batteryCustomMv25` | 3700 | 1000..5000 | Custom battery: the voltage in mV at 25 %. Lower than the one at 50 %. |
| `batteryCustomMv5` | 3500 | 1000..5000 | Custom battery: the voltage in mV at 5 %. Lower than the one at 25 %. |
| `batteryCustomMv0` | 3300 | 1000..5000 | Custom battery: the voltage in mV at 0 % (empty). Lower than the one at 5 %. |
| `batteryLowPercent` | 20 | 2..99 | A battery at or below this percent is low. Must stay above batteryCriticalPercent. |
| `batteryCriticalPercent` | 10 | 1..98 | A battery at or below this percent is critical. Must stay below batteryLowPercent. |
| `cpuMhz` | 0 | 0..240 | CPU speed in MHz, applied at the next restart: 0 = the device's default, 80, 160 or 240 (ESP32-C3: 80 or 160). Lower uses less power. |
| `logRoutineRequests` | 0 | 0..1 | 1 = log the web page's routine reads (GET info, state, settings, wifi, log). Off by default. |
| `logLibraryLines` | 1 | 0..1 | 1 = the serial monitor and web log also carry library and ESP-IDF lines; 0 = left out. The firmware's own lines always appear. |

Rules between settings: `criticalLevelCm < minLevelCm < heightCm`, each poll below its own timeout (`remotePollIdleS < remoteTimeoutIdleS`, `remotePollActiveS < remoteTimeoutActiveS`) and every active delay at or below its idle one,
`batteryCriticalPercent < batteryLowPercent` and `cpuMhz` one of 0, 80, 160, 240. The table in `src/core/Settings.cpp` is the source of truth; this table is generated from it
(through `docs/openapi.json`) and must match it. `settings.set` needs a live session: connect to `/ws/v1?token=<token>` (the token
`POST /api/v1/login` gives); without one it answers `UNAUTHORIZED`.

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
longest is dropped. Messages are limited to 1536 bytes: a larger message closes the connection.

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
