# Implementation Progress
Branch: `refactor/ports-and-adapters` · Plan: see "Migration Plan" in `constitution.md`

## Summary
- **Steps Completed:** 6 / 6 (steps 5 and 6 done together)
- **Current Step:** Done. Verified on the board, including 100/100 WebSocket cycles and 500/500 REST requests, both at the same
  time, twice, with the pump switched on and off by faking sensor data and the water level changed by hand.
  Not merged: the project owner merges `refactor/ports-and-adapters` manually.
- **Checks (last run):** `pio test -e native` all passing · `pio run -e esp32u-devkit` builds

## Task Log
### Step 1 - Ports, PumpController, native test env (done)
- `src/core/ports`: IClock, ISwitch, IFloatSwitch, IStore, ILog
- `src/core/PumpController`: safety state machine, state restore after reboot
- `[env:native]` with GoogleTest; fakes in `test/support/Fakes.h`

### Step 2 - LevelFilter, Settings, rules, Tank (done)
- `LevelFilter`: sliding-window median (window 1..15)
- `Settings`: one field table drives validation, persistence (`set.<name>` keys) and later the protocol;
  cross-field rule `critical < min < max <= height`; atomic batch updates
- `rules/`: `IRule`, `LevelRule` (start <= min, stop >= max), `NightRule` (veto start at night above critical)
- `Tank`: combines filter + rules + pump; rules can veto auto-start (`PumpController::AutoStart::Inhibit`)
- Pump: added minimum run time, so a stop request right after a start is refused (`TooSoon`);
  safety stops (high level, max on-time, faults) still act immediately
- `IClock` gained `LocalHour()` (for night rule)
- `.gitattributes` added (LF in repo)
- ESP32 env now builds with `-std=gnu++17` (was the Arduino default gnu++11)

### Step 3 - Versioned JSON codec (done)
- Version lives in the endpoint (`/ws/v1`); messages carry no `v`
- `docs/protocol.md`: commands (`state.get`, `pump.set`, `settings.get`, `settings.set`), events
  (`pump.state`, `tank.level`, `settings.changed`), error codes, settings table
- `core/Messages`: transport-independent `Command`, `ErrorCode`, result-to-error mapping
- `adapters/codec/CodecV1`: `DecodeCommand` (strict validation, 1024-byte limit) and encoders
- Float switches are the primary pump control: `Tank` ignores a rule's WantOn unless `SetRulesMayStart(true)`
- Error codes: added `UNKNOWN_FIELD`, `PUMP_FAULT`; removed `SENSOR_FAULT` (constitution updated)
- Native env now also builds `adapters/codec` and uses ArduinoJson

### Step 4 - Adapters, CommandHandler, NetworkWatchdog (done)
- core: `CommandHandler` (executes decoded commands; settings are saved or rolled back),
  `NetworkWatchdog` (check -> reconnect -> restart escalation), ports `IDistanceSensor`, `INetwork`, `IRestarter`
- settings: added `watchdogDelayS` (60) and `maxReconnects` (10)
- adapters (compile-checked only, NOT yet run on hardware): `RelaySwitch`, `XKC_Y23`,
  `A02YYUW_PWM`, `A02YYUW_UART`, `SpiffsStore` (writes only changed values, temp-file + rename),
  `SntpClock` (non-blocking), `WifiNetwork` (non-blocking, pings the gateway), `EspLog`, `EspRestarter`,
  `WebSocketServer` (/ws/v1; decodes in the network task, queues commands for the control task)
- Not wired into `main.cpp` yet (old firmware still runs) - that is step 5

### Steps 5 + 6 - Composition root, profile, new firmware, old code removed (done)
- Settings are now signed 32-bit; new `utcOffsetMinutes` (default -180) makes the time zone configurable
- `app/Controller` (native-tested): settings, pump, tank, rules, command handling, event publishing
- `app/Firmware`: control task (owns all logic), sensor task (queue to control), network task (watchdog)
- `app/Profile` + `profiles/EspWroverKit.h`; `main.cpp` replaced. The profile picks the distance sensor
  (`A02YYUW_PWM` or `A02YYUW_UART`); its pins are commented as the A02YYUW RX/TX and the XKC_Y23 Low/High
- Old firmware removed (`services/`, `os/`, `domain/`, `driver/`, `config/`, old `App`); still in git history
- Removed unused libraries WiFiManager and NewPing. The HC-SR04 driver was dropped; `A02YYUW_UART` was ported
  (`A02YYUW_PWM` and `XKC_Y23` keep their original names)
- `A02YYUW_UART`: the old code computed `((high << 8) | low) * 100`, but the sensor reports millimetres, so the new
  driver uses `mm / 10` (cm). The frame parser (`A02YYUW_Frame`) is native-tested

### REST API (done)
- `docs/rest-api.md`: `GET /api/v1/state`, `GET /api/v1/settings`, `POST /api/v1/pump`, `PUT /api/v1/settings`
  (read + control, no authentication - chosen by the project owner)
- `adapters/codec/CodecCommon` holds the JSON shapes shared by WebSocket and REST; `RestCodec` has the REST bodies
  and HTTP status mapping (native-tested)
- `adapters/net/RestApi`, `CommandQueue` (+ `RestTicket`), `SnapshotCache`; WebSocket and REST share one
  `AsyncWebServer` and one command queue. Reads are served from a cache; writes wait up to 2 s for the control task
- `Controller::Execute()` and `Revision()`; the control task sleeps on the command queue, so commands run at once
- Compile-checked only: the REST endpoints have NOT been exercised on the board yet (see the REST checks below)
- Profile field `webSocketPort` renamed to `httpPort`

### Network stops answering after ~13 connections: leaked sockets (fixed and confirmed on the board)
- Symptom (first run on the built-in HTTP server): `ws-stress.ps1 -Cycles 100 -Abrupt` stopped after 13 good cycles,
  `rest-stress.ps1` also failed after a while; the board did not reboot and printed no crash. The watchdog logged
  `Network check failed` (its own ping could not get a socket either).
- Evidence in the log: the WebSocket client numbers (socket numbers) only went UP: #51, #52 ... #63. Closed sockets are
  reused at once, so they were never closed; the board ran out of sockets at the end of the range.
- Cause: my `close_fn` callback (used to log disconnects). In the compiled `esp_http_server` of this core,
  `httpd_sess_delete` calls `close(fd)` only when NO close callback is set (checked by disassembling
  `libesp_http_server.a`), although the header comment says the server still closes the socket. So every connection leaked.
- Fix: `HttpServer::OnClose` calls `close(fd)` itself after the handler. Also the client address is printed without the
  `::FFFF:` prefix (the check was case sensitive).
- CONFIRMED on the board after the fix: `ws-stress.ps1 -Cycles 100 -Abrupt` finished 100 of 100 cycles and
  `rest-stress.ps1 -Requests 500` answered all 500 as expected; the board stayed alive. Not yet run: both at the same time.
- Both stress scripts at the same time (twice): REST 500/500, WebSocket 99/100 + 1 script-side error (the script closed with
  `CloseAsync` while the device pushed an event; the script now uses `CloseOutputAsync`). The board stayed alive.
- Heap was healthy in that run (about 200 KB free, no corruption): the earlier CORRUPT HEAP crashes are gone.
- Added: the watchdog log says whether the WiFi link is down or the ping failed, and `WiFi.setSleep(false)` (a precaution,
  not proven needed; it can be reverted if you prefer the radio power saving).

### Heap corruption on connection close: moved to the built-in HTTP server (done and confirmed on the board)
- Symptom: `CORRUPT HEAP: Bad head ... multi_heap_free`, then reboot, within ~15 WebSocket connect/disconnect cycles.
  The decoded backtrace always ended in lwIP `tcp_close` called by AsyncTCP (`_tcp_close_api`). The firmware crashed with
  the normal build AND with a build where the WebSocket never sent anything, so my own sends from the control task were
  not the cause (that theory was tested and disproved). The corrupted header held the same value every time
  (`0x3ffc8d04`, the start of the heap).
- Decision (project owner): replace ESPAsyncWebServer + AsyncTCP with the `esp_http_server` of the ESP32 core
  (WebSocket support is enabled there). No library is added; two are removed.
- Design: `HttpServer` starts the server; `RestApi` and `WebSocketServer` register routes. Every socket call happens in
  the server's own task. The control task only calls `httpd_queue_work` to hand a message over (answers and events), so
  no socket is touched from two tasks. Client ids are socket numbers. Unknown paths answer 404 and wrong methods 405.
- To confirm on the board: run `.\tools\ws-stress.ps1 -Cycles 100 -Abrupt` and `.\tools\rest-stress.ps1 -Requests 500`
  (also both at the same time). Expect no `CORRUPT HEAP`. The 2-second heap check stays in `Firmware.cpp` for now.
- Removed: the `esp-wrover-kit-nowssend` experiment environment and the `WS_DISABLE_SENDS` switch.

### Boot crash after adding REST: duplicate AsyncTCP (fixed)
- Symptom: boot loop with `LoadProhibited` (address 0x138) right after WiFi start; before that every REST path
  answered 500. The backtrace (decoded with addr2line against the built ELF) pointed at `AsyncWebServer::onNotFound`.
- Cause: `platformio.ini` listed `ottowinter/AsyncTCP-esphome` (1.2.1) while the web server library depends on
  `esphome/AsyncTCP-esphome` (2.1.4). Our sources were compiled against 1.2.1 and the server library against 2.1.4;
  `AsyncServer` has a different size in the two, so our `AsyncWebServer` member was too small and the library's
  constructor wrote past it. This duplicate was in the original project too, so earlier builds were exposed as well.
- Fix: removed the explicit AsyncTCP entry from `lib_deps`; only one copy remains. After any change to the libraries,
  check that `.pio/libdeps/<env>` has a single `AsyncTCP-esphome`.
- Also: unknown paths now answer 404 (the library answers 500 unless a not-found handler is set).

### PUT /api/v1/settings answered INTERNAL (fixed, to confirm on the board)
- Symptom: `PUT {"minLevelCm":60}` -> `500 {"ok":false,"err":"INTERNAL"}`; the pump `POST` worked.
- Likely cause: `SpiffsStore` rewrote its file (write temp file, delete, rename) once per key, so the first save of the
  16 settings was 16 slow SPIFFS rewrites. That can exceed the 2 s REST wait, or a write failed. Nothing logged which.
- Fix: `IStore` now has `Commit()`: `SetI64` only stages values and `Commit()` writes the file once (and only if
  something changed). `SaveSettings` and the pump state commit once. A failed save is now logged
  ("Command failed: the settings could not be saved", tag `Controller`).
- If it still answers INTERNAL after reflashing, the serial log shows the SPIFFS error (CORE_DEBUG_LEVEL is 5).

### REST call logging (done)
- Tag `REST`, Info: "<METHOD> <path> from <client ip>" (writes add the body) when a call arrives, and
  "<METHOD> <path> -> <status>" when it is answered (writes and errors add the answer body).
- WebSocket (tag `WS`, Info): clients connecting/leaving, each command received and each answer sent (cut after
  100 characters). Pushed events are not logged (the level event fires about once a second).
- `PUT /api/v1/settings` was confirmed on the board after the batched-store fix (both `PUT`s answered `ok`).

### Water inside the sensor's blind zone (done; unit tested, not yet tested on the board)
- Problem: closer than 3 cm (or beyond 450 cm) the A02YYUW gives NO echo at all, so the driver failed exactly when the
  tank was fullest and the level became unknown. "Too close" can never be observed directly.
- Fix (after the project owner's explanation): watch the readings BEFORE the sensor goes silent. `core/DistanceInterpreter`
  (shared by the PWM and UART drivers, margin `kDistanceEdgeMarginCm` = 2 cm): an echo <= minimum + margin is `TooClose`
  (its real value is kept), >= maximum - margin is `OutOfRange`; silence right after a `TooClose` reading is
  `TooClose` at the minimum (`inferred`) and stays so while the silence lasts; silence after a normal reading, or
  with no history, is `NoEcho` (a failure).
- Safety checks in `Controller::OnDistance`: an inferred blind-zone reading is only believed while the LOW XKC_Y23 sees
  water (otherwise a dead sensor would read "full" and the early-stop rule would cycle the pump). With no history
  (restart while the water is already in the blind zone) silence while the HIGH XKC_Y23 sees water is also read as the
  blind zone. Each is logged once per episode.
- `IDistanceSensor::Read()` returns a `DistanceReading` (status, cm, inferred) and `MinDistanceCm()`.
- Not done: shortening `pulseIn`'s 1 s default timeout (each silent reading blocks the sensor task for 1 s).

### Cooldown log (done; unit tested)
- While the pump is on cooldown the Controller logs `Pump on cooldown: N min left` (tag `PumpController`, Info) when
  the cooldown starts and then every 10 s (`kCooldownLogIntervalS`), minutes rounded up (1 until the last second).
  Needs a synced clock; stops by itself when the cooldown ends. Also works after a reboot during a cooldown (the
  state is restored from flash).

### Sensor range in the API (done; unit tested)
- `GET /api/v1/state` and the WebSocket `state.get` answer now carry `sensor: {minDistanceCm, maxDistanceCm}` (3 and 450
  for the A02YYUW), so a client can scale its display. Additive: existing fields are unchanged; the block is left out when
  the range is unknown; it is not repeated in the pushed events.
- The values come from the driver (`IDistanceSensor::MinDistanceCm()` / `MaxDistanceCm()`), set once in `Firmware::Begin`.
  They are distances; the level range is `max(0, heightCm - max)` .. `heightCm - min` (documented in `docs/protocol.md`).

### Weather: DHTDevice temperature and humidity (done; unit tested, NOT yet tested on the board)
- Ported from the reference project `D:\Projects\Arduino.ESP\WaterTank` (`DHTDevice` + `Weather` service): forced reads,
  heat index, invalid = NaN or humidity < 0. Here: port `IWeatherSensor` + `WeatherSample` (`MakeWeatherSample` validates:
  NaN, humidity 0..100 %, temperature -40..80 C), adapter `DHTDevice` (Adafruit DHT), no extra task.
- The sensor task reads it every `weatherDelayS` (new setting, default 30, 2..3600; first read 2 s after start). Profile
  fields `weatherSensor` (None / Dht11 / Dht22; not named DHT11 because the library defines it as a macro) and `weatherPin`
  (21 on the WROVER profile, as in the old Pins.hpp). Without a sensor nothing weather-related is published.
- Controller: `OnWeather` (valid reading logged as `DHTDevice`, invalid as a warning; one or two bad readings keep the
  last value, three in a row make it unknown), event `tank.weather` (when a 0.1-rounded value changes), `weather` block in
  the state (REST and `state.get`), values `null` while unknown.
- Bug found by the tests: a client sending ALL settings back no longer fitted in one command (17 settings, limit 16).
  `Command::kMaxSettingValues` is now 24 and a test fails when the settings outgrow it.
- Deliberately NOT ported: the reference also fed the HEAT INDEX into the speed of sound used for distance. The speed of
  sound depends on air temperature (not the "feels like" heat index). A proper temperature correction of the distance could
  be added later.
- To check on the board: wire the DHT data pin to GPIO 21, upload, and look for `[DHTDevice] 23.4 C, 61 % humidity ...`
  every 30 s, the `weather` block in `GET /api/v1/state` and `tank.weather` events on the WebSocket.

### The pump acts only on the XKC_Y23 sensors (done; unit tested)
- Decision (project owner), after the board showed the pump switching on and off every 10 s at full level: the distance
  sensor must not influence the pump. The previous change (veto starts when the radar says full + a "Sensors disagree"
  log) was removed (commit reset) in favour of this simpler rule.
- `Controller::Begin` registers no rules any more: the pump starts when the low XKC_Y23 sees no water and stops when the
  high one sees water, with its safety limits (minimum run/rest, maximum on-time + cooldown, faults). The radar still
  measures and reports the level (log, REST `state`, WebSocket `tank.level`).
- `LevelRule` and `NightRule` stay in `core/rules` (unit tested through `Tank`) but are not registered, so night mode and
  the early stop at `maxLevelCm` are off. The settings `criticalLevelCm`, `minLevelCm`, `maxLevelCm`, `nightStartHour` and
  `nightEndHour` are still accepted, saved and reported, but currently unused; documented as such. Removing them would be a
  breaking API change, so that is left for a later decision.

### REST API describes itself: OpenAPI (done; unit tested, validated, NOT yet tested on the board)
- `GET /api/v1/openapi.json` serves an OpenAPI 3.0.3 document (about 10 KB, built once at start-up) so a C#, web or other
  client can load the API at run time or generate a client. Built by `adapters/codec/OpenApi.cpp` from the firmware's tables:
  the settings table (ranges, defaults and a new `description` per field), `kErrorCodes`, the pump mode/fault names. Servers
  url is relative (`/api/v1`); operation ids `getState`, `getSettings`, `updateSettings`, `setPump`, `getOpenApiDocument`.
- Only this response sends `Access-Control-Allow-Origin: *` (public description, no device data). The other endpoints still send
  no CORS headers, on purpose, so a page on another origin cannot call them. Open question for the owner: allow one named origin?
- `docs/openapi.json` is a committed copy, kept in sync by a test (`OPENAPI_UPDATE=1 pio test -e native -f test_openapi`).
- Checks done: 13 unit tests (structure, every `$ref` resolves, the schema matches the firmware tables, size < 16 KB);
  the independent `openapi-spec-validator` 0.9.0 accepts it as valid 3.0.3; `tools/csharp-client` (net10, BCL only) ran against a
  fake device serving the document: it loaded the API at run time, listed the endpoints, validated settings against the described
  ranges and sent a change. Not tried: NSwag/Kiota, a browser, and the real board.
- Cost: flash grew from 907 KB to 919 KB (70 % of one OTA slot).

### Sensor logging (done)
- `XKC_Y23` (tag `XKC_Y23`, Info): logs the initial state of the Low and High sensors, then every change
  ("Low: water detected" / "Low: no water", same for High)
- `A02YYUW` (tag `A02YYUW`, Info): once the window is full it logs at most every 10 seconds (the first one right
  away), with the water level and the last 15 distance medians (oldest first, whole numbers, `cm` only after the last):
  "New median: 90.0 cm (water level 50.0 cm) (88, 89, 90 cm)". Fewer than 15 values are shown until 15 exist.
  Failed readings are not logged here. The 10 s interval is `kMedianLogIntervalS` in `app/Controller.h`.
- Done in `app/Controller`, so it works with either A02YYUW mode and is covered by native tests

## Hardware checklist (verified on the board by the project owner)
0. [done] A02YYUW pins follow your wiring, which is the reverse of the old Pins.hpp: GPIO 19 = ESP RX <- A02YYUW TX,
   GPIO 18 = ESP TX -> A02YYUW RX.
1. [done] Check the XKC_Y23 wiring: Low on GPIO 26, High on GPIO 27 (old code swapped them). With the pump
   disconnected, wet/dry each sensor and read `state.get`; wrong wiring shows a `sensorInconsistent` fault.
2. [confirmed] Confirm the relay is off at boot and switches with `pump.set`.
3. [confirmed] Confirm WiFi connects, time syncs (pump leaves the `noTime` fault) and `ws://<ip>/ws/v1` answers `state.get`.
4. [skipped for now] If you use `A02YYUW_UART`, set `distanceSensor` in the profile and check the RX/TX wiring (a swapped pair
   gives no readings, so the level stays unknown).
5. [done] Watch stack headroom (debug log every 10 s) and tune the task stack sizes in `Firmware.cpp`.
6. [done] Set `utcOffsetMinutes` for your location if it is not UTC-3.

Consequences: the early start of the WebSocket server (before WiFi is connected) works, and the
A02YYUW_PWM wiring and the XKC_Y23 pins are correct as in `Esp32UDevKit.h`. `A02YYUW_UART` is still untested on hardware.

## REST checks on the board
1. [confirmed] `GET /api/v1/state` and `/api/v1/settings` return JSON; unknown paths answer 404.
2. [confirmed] `POST /api/v1/pump` switches the pump; refusals seen: `HIGH_LEVEL` (high XKC_Y23 touched by hand)
   and `PUMP_TOO_SOON`.
3. [confirmed] `PUT /api/v1/settings`: valid value `ok`; invalid values `INVALID_VALUE`
   (`minLevelCm` 0 is below `criticalLevelCm`).
4. [confirmed] Wrong content type (`text/plain`) answers 415.
5. [open] The WebSocket at `/ws/v1` still works while REST is used, sees the events caused by REST writes, and the
   `WS` log lines appear. Run `.\tools\ws-check.ps1` (tested against a fake local server, not yet against the board).

## Open Questions / Assumptions to confirm
- Level formula: `level = height - (distance + filteredDistanceOffsetCm)`, clamped to 0..height
  (sensor on top looking down). The old code never converted distance to level.
- Night rule does nothing when the level or the clock is unknown (pump is not blocked).
- Old settings not carried over yet (added back when a feature needs them): weatherDelayS, watchdog*,
  wifiReconnectTimeoutS, maxServiceRestarts, minFreeHeapThresholdKb, maxErrorReports.
  `medianMeasurementCount` and `medianWindow` were duplicates; only `medianWindow` remains.

## Web page, log viewer and over-the-air update
- `web/index.html` is embedded in the firmware (`board_build.embed_txtfiles`) and served by `WebUi` at `/`.
  It talks to the same REST and WebSocket API as any other client; the settings form is built from the OpenAPI document.
- `GET /api/v1/info`: firmware version (`git describe`, written to `include/build_info.h` by `scripts/build_info.py`), slot,
  update state, uptime, memory.
- `GET /api/v1/log?after=N`: the last 150 lines kept in a `LogBuffer` filled by `EspLog`; the page polls every 2 s.
  `max_uri_handlers` raised from 8 to 16.
- `POST /api/v1/firmware` (`OtaApi`): raw bytes streamed with `httpd_req_recv` into `Update`. Refused when it does not fit the
  slot, is under 100 KB, or does not contain the image marker (`MagicScanner`). Before writing, the control task runs
  `PumpController::Lockout(300)`: pump off at once, cooldown for exactly 5 minutes whatever `pumpCooldownTimeM` is
  (survives the restart). The network watchdog does not restart the device during an upload.
- Rollback: `verifyRollbackLater()` returns true, so the Arduino core no longer confirms the image at startup. A health task
  (`UpdateHealth`, 1 tick per second) confirms it only after 120 s with WiFi up, clock synced, control loop alive, heap above
  30 KB; WiFi and the clock must be up by 60 s and a WiFi outage over 30 s fails it. On failure it stores the reason and calls
  `esp_ota_mark_app_invalid_rollback_and_reboot()`. A crash or reset before confirmation is rolled back by the bootloader itself.
- Not tested on the board yet: all of the above. First over-the-air update needs this firmware flashed over USB.
- Known limits: the HTTP server has one task, so an upload blocks every other request; the browser shows the progress.

## Time zone in hours, WiFi from the Admin page
- `utcOffsetMinutes` is now `utcOffsetHours` (-12..14, default -3). The old saved key is ignored: a custom offset must be set again.
- `IStore` gained `GetString`/`SetString` (the store file holds text values too).
- `GET/PUT /api/v1/wifi`: credentials are validated (`CheckWifi`), handed to the control task, tried for 30 s (`WifiTrial`,
  ignores the old connection for the first 3 s) and saved only if the device connects; otherwise it reconnects to the previous
  network. Saved credentials replace the ones in `secrets.h` at boot. The PUT body is never logged (it holds the password).
- Not tested on the board.

## Spanish web page
- `web/index.html` has an `ES` table (English text -> Spanish) and `tr()`; fixed texts are translated by walking the DOM, built texts call `tr()`.
  Setting descriptions come from the OpenAPI document, so Spanish ones live in `ES_SETTINGS` (by setting name).
- The choice is stored in localStorage and in a `lang` cookie; the default is the browser's language. Log lines stay in English.

## Status LED
- RGB LED on GPIO 32 (red), 33 (green), 22 (blue); profile fields `ledRedPin/GreenPin/BluePin/CommonAnode`. `DecideLed` (core, tested): red for a fault, blue when not ready, green otherwise. The control loop shows it every cycle; `RgbLed` only writes pins when the colour changes.
- Sensor with no data (distance or weather) is now a fast (1.5 s) green <-> red cross-fade instead of red blinking.
- Colours changed: yellow now means "not ready" and every firmware step (upload fast blink, restart blink, test breathing); blue is used only in the pump's green <-> blue breathing (a straight cross-fade, 3 s). Pump on is no longer yellow.
- Effects: steady, blink (1/s), fast blink (4/s), breathe (3 s fade). Upload = blue fast blink, installed and restarting = blue blink, new firmware in test = blue breathing. `RgbLed` has its own task (20 ms tick) so the fade is smooth; `Show()` only stores the pattern.
- PWM (LEDC channels 0-2, 5 kHz, 8 bit) so colours can be mixed: yellow = red 255 + green `ledYellowGreen` (profile, 110). Pump on = yellow steady (replaces green blinking). Resistors: 150 Ohm red, 100 Ohm green and blue. Manual tab added to the web page (English and Spanish blocks, toggled by the language).
- Patterns (`LedPattern`, blink = 0.5 s on / 0.5 s off by the clock): red steady = fault; blue blinking = update arriving or new firmware in test; blue steady = not ready; red blinking = distance or weather has no data after the startup grace; green blinking = ok and pump on; green steady = ok. The distance sensor failing to start is no longer a steady-red fault: the missing level shows as red blinking.
- Waiting for the clock (pump fault `noTime`) is blue, not red. Runtime distance-reading failures are not red (silence in the blind zone is normal).
- Not tested on the board.

## Sensor periods apply at once
- The sensor task wakes every 100 ms and reads when `PeriodElapsed(now, last read, current period)`. A changed `radarDelayS` or `weatherDelayS` now applies within 100 ms (it used to wait for the reading already planned, up to the old period). Weather is no longer tied to the distance period. Not tested on the board.

## Offline detection and a cacheable page
- The page calls `/api/v1/info` every second (2.5 s timeout); two misses in a row = not connected: red banner, values greyed, WebSocket closed; the first answer reconnects and reloads the data. A WebSocket alone is not trusted (it can look open long after the board is gone).
- `/` is served with `Cache-Control: max-age=86400` and an ETag of `version|buildTime`; the build is injected into `<meta name="page-build">` (placeholder `__BUILD__`). If the device reports another build, the page offers a reload and tries it once.
- Service workers need HTTPS, so they are not an option on a plain-HTTP device address.
- Not tested on the board.

## Distance sensor in UART mode (test)
- Profile switched to `A02YYUW_UART` to see whether the sealed module talks UART; `A02YYUW_PWM` stays available (one line in the profile).
- The driver parses bytes in the serial callback (`onReceive`) instead of when `Read()` runs: with a long `radarDelayS` the 256-byte serial buffer used to fill with old frames and drop new ones. `Read()` returns the newest frame since its last call.
- Every 10 s it logs bytes, frames, bad checksums and frames under 30 mm. With no byte at all for 3 s it starts sending 0x01 (controlled mode).
- Unknown until tested on the board: the module's mode, how often it sends, and what it sends in the blind zone and out of range (frames with a small value, or no frames).

## Back to PWM; the pulse timing
- The profile is `A02YYUW_PWM` again (the UART driver stays for other modules).
- `pulseIn` has a 30 ms timeout (the longest echo is about 26 ms) instead of the 1 s default: silence no longer keeps a core busy for a second.
- The sensor task is pinned to core 1 (`xTaskCreatePinnedToCore`), away from the WiFi stack on core 0. The control and network tasks are not pinned.
- Not tested on the board. Next options if readings are still noisy: interrupt capture or the RMT peripheral.

## Echo measured by interrupt (not committed yet)
- `A02YYUW_PWM` no longer uses `pulseIn`: an interrupt on the echo pin (IRAM, both edges, `esp_timer_get_time`) measures the pulse; `Read()` sleeps on a task notification for at most 30 ms. Echoes under 100 us are ignored as noise. The 10 us trigger is sent with interrupts off so nothing can stretch it. The echo pin has an internal pull-down. Same pins and wiring.
- Not tested on the board.

## Devices name themselves; nothing is assumed (not committed yet)
- Every device port (`ISwitch`, `IFloatSwitch`, `IDistanceSensor`, `IWeatherSensor`) has `Name()`, implemented by the driver: `Relay`, `XKC_Y23 Low`, `XKC_Y23 High`, `A02YYUW`, `DHTDevice`. The controller's XKC change log uses `Name()` as its tag.
- `XKC_Y23::Begin()` logs the raw `digitalRead(pin) == LOW` at setup. The polling and `WaterSwitchReporter` were removed (the change log is the controller's again).
- No assumed values: the controller's `_lastXkcLow/_lastXkcHigh` are `std::optional` (empty until read), and `RelaySwitch::IsOn()` reads the pin instead of a remembered flag. The log buffer for the web page is attached at the start of `Firmware::Begin()`.

## Heartbeat requests are not logged by default (not committed yet)
- New setting `logRoutineRequests` (0 or 1, default 0). With 0, `GET /api/v1/info`, `/state`, `/settings`, `/wifi` and `/log` write neither the `[REST] GET ... from <ip>` line nor the `-> 200` line (an error answer is still logged). The web page repeats them every 1 to 5 seconds. Writes (PUT/POST) and other requests are always logged.

## XKC readings must be confirmed (not committed yet)
- New setting `xkcConfirmS` (0..60, default 5). `ConfirmedFloatSwitch` (core) wraps each XKC driver: a reading counts only after it has been the same for that long; shorter glitches are ignored and logged (`reads no water; waiting 5 s ...`, `reading went back to ... after 1200 ms: ignored`). It never invents a state: until the first reading is confirmed `IsKnown()` is false and `PumpController` does nothing (not even a manual start) while the relay stays off.
- It applies in both directions, so the high sensor also needs the time before the pump stops: a full tank is noticed `xkcConfirmS` seconds late (set 0 for the old behaviour).
- The controller's XKC change log shows confirmed states (same tags/messages as before).

## The Log tab's REST checkbox drives the device (not committed yet)
- Checking "Show REST calls" sends `PUT /settings {logRoutineRequests: 1}`; unchecking sends 0 (so the device itself stops writing those lines). The checkbox starts from the device's value and follows changes made elsewhere; if the device refuses, it goes back and says so. Each toggle saves the setting to flash.

## An invalid weather reading counts at once (not committed yet)
- Before, the weather became unknown only after 3 invalid readings in a row (the last good value stayed), so one `Weather read invalid` changed nothing. Now the first invalid reading makes it unknown (like the level when the distance sensor fails): clients get null values, the status LED shows the green/red fast breathing after the startup grace, and the next good reading makes it known again. A flaky DHT11 will therefore flicker between the two until a good read.
- The Status page keeps the last known temperature, humidity and heat index dimmed with a spinner and a note while waiting (like the level).

## Faster weather retries while it fails (not committed yet)
- While the last weather reading was invalid, the sensor task reads it every 1 s (DHT11) or 2 s (DHT22) instead of every `weatherDelayS`; after a good reading the configured period applies again. The stored setting is not changed. (`NextReadingPeriodMs` in core, tested.)
- The controller logs the first invalid reading, then one line per 30 failed readings (`Weather still invalid after 30 readings`), and `Weather read ok again after N invalid readings` on recovery, so a dead sensor does not fill the log at one line per second.

## Optional parts: profiles with feature flags (not committed yet)
- Profile: `kNoPin`/`None` for relay, XKC low/high, distance sensor, weather sensor and LED; one `network` flag for WiFi + clock + web page + WebSocket + REST + OTA + watchdog; a `name`. `CheckProfile` (tested) refuses impossible profiles (pin clash, pump without network, sensor without pins) and warns about doubtful ones.
- `Firmware` builds only what the profile has (`std::optional` devices and controller); tasks run only when needed (sensor task for distance/weather, network task with the network). Two PlatformIO environments: `esp-wrover-kit` and `example-sensor-node` (`PROFILE_*` flags, `ActiveProfile.h`).
- Core: `PumpController`/`Tank`/`CommandHandler` take optional sensors and pump; with no sensors the pump is manual only; with only the high sensor it still stops it. New setting `pumpAutomatic` (1/0) and error `NOT_AVAILABLE` (404). The controller leaves out the pump / level blocks and events for a device without them.
- `/api/v1/info` has `features`; the web page shows only the cards, buttons and settings that exist, and has an Automatic box for the pump.
- Also fixed: a stray NUL byte in `HttpServer.cpp` (a `'\0'` that had been written as a real NUL).
- Not tested on the board. Still to do for a master/slave setup: remote sensor adapters, the safety rule for a lost link, settings sync.

## Next board: ESP32-C3 SuperMini (HW-466AB), sensor node (plan, not started)
- `example-sensor-node` is only an example/placeholder on the ESP-32U board (renamed from `sensor-node`). The real board gets its own profile and environment once ported.
- Porting work: (1) `A02YYUW_PWM.cpp`: `PinIsHigh` reads `GPIO.in` / `GPIO.in1.val`, classic-ESP32 registers; use `gpio_ll_get_level` or a per-chip branch. (2) `Firmware.cpp`: `kSensorCore = 1` and `xTaskCreatePinnedToCore`: the C3 has one core, use core 0 / no affinity. (3) `RgbLed.cpp`: the `ledc*` Arduino calls work on the C3 (6 channels), but the SuperMini has no RGB LED (one blue LED on GPIO 8, active low), so the profile may have no LED. (4) PlatformIO: board `esp32-c3-devkitm-1` (or `lolin_c3_mini`), USB CDC flags for the serial console. (5) Wire levels: the C3 pins are 3.3 V only.
- Pins to avoid on the SuperMini: GPIO 2, 8, 9 (strapping; 9 is the BOOT button, 8 the LED), 18, 19 (USB).

## The board is an ESP-32U, not a WROVER kit (not committed yet)
- The profile `EspWroverKit.h` is now `Esp32UDevKit.h` (`kEsp32UDevKit`, environment and name `esp32u-devkit`, flag `PROFILE_ESP32U_DEVKIT`). The board is a generic 38-pin ESP32 DevKit with the ESP-32U module (FCC ID 2A54N-ESP32U, certificate 240827ESP32U, CP2102 USB-UART): no PSRAM, no WROVER-kit connectors or RGB LED. PlatformIO board changed from `esp-wrover-kit` to `esp32dev`. Older entries in this file say WROVER; they described the same board.

## ESP32-C3 SuperMini port (not committed yet)
- New profile `Esp32C3SuperMini.h` and environment `esp32-c3-supermini` (board `esp32-c3-devkitm-1`, USB CDC flags): XKC 3/4, DHT 5, A02YYUW trigger 6 / echo 7, no relay, no LED; GPIO 0/1/10 reserved for a future RGB LED (documented in the profile). It builds (1.06 MB, 81%).
- Echo capture: `PinIsHigh` now uses `gpio_ll_get_level` (chip-independent) instead of the classic-ESP32 registers.
- The sensor task is a normal `xTaskCreate` task: the core pinning was removed (the interrupt capture does not need it, and the C3 has one core).
- `SerialFor` returns `Serial1` on a chip with only two UARTs (`Serial2` does not exist on the C3).
- Not tried on the board. First flash: hold BOOT while plugging in the USB cable.

## Sensor node link: take level, weather and XKC states from another device (not committed yet)
- New: the state has an `xkc` block (`low`/`high`: true, false or null) and the level carries `heightCm`; WebSocket event `tank.xkc`; `/info` features are dynamic (`level`, `weather`, `xkc`) and also say what is local (`xkcLocal`, `levelLocal`, `weatherLocal`) and whether the device can have a node (`remote`).
- Master side: profile flag `remoteSensors` (on in `Esp32UDevKit`), `GET/PUT /api/v1/remote` (address, IPv4 only, saved in flash), setting `remoteTimeoutS` (default 10, 2..120). `RemoteClient` (own task, 1 s polling of the node's `/api/v1/state`, `HTTPClient`), `RemoteSensors` (latest answer, freshness), `RemoteFloatSwitch` (an `IFloatSwitch` that is unknown when the data is stale), `RemoteCodec` (decodes the node's state). `Controller::ApplyRemote` feeds level/weather and exposes `Xkc()`.
- Safety: `PumpController::Update` now stops a running pump at once when a sensor becomes unknown (the node cannot be reached) and does nothing while it is; with sensors expected from a node the pump cannot be started by hand until they are known.
- Settings: instead of syncing them to the node, each device keeps its own. Settings the device cannot use are greyed out and disabled with the reason (and a link to the node for sensor settings).
- Web page: XKC widget (like level and weather), Sensor node card in Admin, node status row in Device, widgets appear when the data is known. Checked in headless Chrome against a fake device (three scenarios); not tried on the boards.
- Flash use is now about 86% of an app slot (1.13 MB of 1.31 MB): the next big feature may need a custom partition table.

## Sensor node: the LED, and widgets shown at once (not committed yet)
- The LED: sensor node lost (no answer for longer than `remoteTimeoutS`, counted from the last answer, or from when the network came up if it never answered) = **red, steady**; the node's values missing (not answered yet, or an answer without a valid value) = green/red breathing fast **at once** (no startup grace); the device's own sensors keep the grace period; XKC states not confirmed are a new reason for the breathing.
- Whatever is polled from the node is shown from the moment the address is set (level, weather and XKC cards with a spinner and "waiting"), until an answer says the node does not have it.

## Water approaching (not committed yet)
- Also "leaving": a confirmed-water sensor that no longer sees water while the same time runs (`IsWaterLeaving()`, `leaving` in the state and event, widget text Water Leaving).
- An XKC sensor that already sees water but is waiting out `xkcConfirmS` is "approaching": `IFloatSwitch::IsWaterApproaching()` (pure virtual; `ConfirmedFloatSwitch` answers it, raw and remote ones pass it on), `approaching` in the `xkc` state and event (also from a sensor node), shown in the widget as Water Present / No Water / Water Approaching. The pump still acts only on the confirmed state.

## The version of a file, before it is uploaded (not committed yet)
- Every image carries a marker `WPC-VERSION:<version>|<build time>|<target>` (`EspFirmware.cpp`); `target` is the PlatformIO environment (`build_info.py` writes `FIRMWARE_TARGET`). The page reads the chosen file in the browser and shows its version, build time and target, compares it with the installed firmware (same / newer / older) and warns when the target differs from the device's. `/api/v1/info` has `firmware.target`. Files built before this have no marker: the page says so.

## Tabs, restart, pump switch and the WiFi widget (not committed yet)
- Tabs are now Status | Settings | Manual | Log | Firmware (Admin renamed Settings; `#admin` still opens Settings). The firmware card moved to the Firmware tab, with a new Restart card.
- `POST /api/v1/restart` (body `{}`, JSON content type): the control task restarts the device 1.5 s after the answer (same path as after an update; the LED blinks). The pump is switched off by the restart. The page waits for the new run (uptime starting again) and says when the device is back.
- The Pump card on Status has an on/off switch (same `POST /pump` as the buttons; a refused request puts the switch back and shows why).
- WiFi widget on Status: name, address, latency to the gateway and signal. `GET /api/v1/wifi` gained `gateway` and `latencyMs`; the network task pings the gateway every 5 s (`WifiNetwork::PingGatewayMs`) and the watchdog keeps its own period (`watchdogDelayS`).
- Checked in headless Chrome against a fake device; not tried on the boards. Flash use is now about 88% of an app slot.

## 100 % is where the sensor can still read (not committed yet)
- The A02YYUW limits (3 cm / 450 cm) stay in the adapters (`MinDistanceCm`/`MaxDistanceCm`); `Tank` and `Controller` get them (`SetSensorRange`). New setting `distanceMarginCm` (default 2) replaces `maxLevelCm`: `MaxLevelCm = heightCm - (3 + margin)`, the level is clamped to it and the page shows `cm / level.maxCm` (so a 20 cm tank with water at 5 cm from the sensor is 100 %). `level.maxCm` travels in the state, the `tank.level` event and from the sensor node. The pump level rule stops at `MaxLevelCm`. Consistency is now `criticalLevelCm < minLevelCm < heightCm`.

## Pump modes, night hours and the measured distance (not committed yet)
- `pumpMode` (replaces `pumpAutomatic`; an old saved value maps 1 -> XKC, 0 -> Manual): 0 Manual, 1 XKC (as before), 2 Level (the XKC sensors are ignored completely, also the high stop), 3 XKC with the level as backup (the level drives only while `PumpController::SensorsReady()` is false: node lost, sensors not confirmed, none fitted).
- Level start: level <= `minLevelCm` (night: `criticalLevelCm`); stop: level >= `levelStopPercent` of `MaxLevelCm`. `pumpAtNight` = 0 blocks every automatic start between `nightStartHour` and `nightEndHour` (XKC mode too). Level lost while the pump runs (Level and XKC+Level) for `levelLostStopS` (60 s) stops it; the red steady faults still stop it at once. A device without a distance sensor drives by the node's level (`Tank::SetExternalLevel`).
- `level.distanceCm` (what the sensor measured) travels with the level; a value above `heightCm` shows a warning on the level card. The OpenAPI size bound in the test is now 36 KB.
- The Settings form lists `minLevelCm` before `criticalLevelCm`; the pump card has the mode selector and the night box (not in the form).

## Settings sub tabs and the level confirmation (not committed yet)
- Settings has sub tabs Pump | Sensors | Network | General (`SETTING_GROUP` in the page; the last tab is remembered in the browser); one Save button for all.
- `levelConfirmS` (default 10 s, 0 = at once): in the level modes a start (level <= start level) or a stop (level >= stop percent) must hold without a break for that long; a missing reading breaks it. The lost-level stop (`levelLostStopS`) and the red faults are unchanged.

## One log: the web page shows what the serial monitor shows (not committed yet)
- `adapters/platform/LogCapture`: `-Wl,--wrap=log_printf` sends every Arduino `log_printf` (the firmware's lines through EspLog and the libraries') through `__wrap_log_printf`, and `esp_log_set_vprintf` catches the ESP-IDF's own lines; both copy the line into `LogBuffer` and still print it. `core/LogLineParser` reads the two serial formats (`[ 60448][I][EspLog.cpp:14] Log(): [REST] ...` and `I (12345) wifi: ...`) into level, tag, message and `system`. EspLog no longer writes into the buffer itself (one path, no duplicates).
- `/api/v1/log` lines have `system: true` for library/ESP-IDF lines; the Log tab has the checkbox "Show library lines" (on), next to debug lines and REST calls (off). Not captured: the boot ROM's text before the firmware runs, a panic report, `isr_log_*`.
- `logLibraryLines` (default 1) is a device setting, like `logRoutineRequests`: the Log tab's "Show library lines" writes it, and with 0 `LogCapture` drops library and ESP-IDF lines before they reach the serial port or the buffer (the firmware's own lines are never dropped).
- `-Wl,--allow-multiple-definition` is needed because the SDK's diagnostics library also defines `__wrap_log_printf` (unused here). Not tried on the boards.

## A failed update shows in red (not committed yet)
- Found from a crash log: the build with the log capture aborted at boot in `OpenApi::BuildDocument()` (`std::bad_alloc`): the document passed 32 KB and the string, grown character by character, needed a 64 KB block. The document is now built into one string of exactly its size (`measureJson`), `RestApi::Begin` survives a failure (the openapi route answers 503), and a test checks the capacity.
- The device kept "the last update succeeded" from an earlier update, which hid a rollback made by the bootloader after a crash: starting an update now clears it (control task, with the pump lockout), so a crash shows as a rollback ("it crashed or restarted before it passed its tests").
- The Firmware tab shows a red message at the top and a red dot on the tab while the last update was rolled back (also after a reload).

## No polling of the sensor node while a firmware arrives (not committed yet)
- `RemoteClient` skips its requests while `OtaApi::Busy()`, and `RemoteSensors::SetPaused` freezes the age of the data, so the update (about 25 s, longer than `remoteTimeoutS`) neither slows down because of the polling nor shows the node as lost afterwards. A USB cable that browns out during the upload was the cause of the failed updates seen before (not the firmware).

## The tank's levels belong to the tank (not committed yet)
- Two devices drew different marks for the same tank because each used its own `criticalLevelCm`/`minLevelCm`/`levelStopPercent`. The level now carries `minCm`, `criticalCm` and `stopPercent` (with `heightCm`), the sensor node says them, and a pump board that takes its level from a node uses those both for the marks and for the level modes (`Tank::SetExternalLevel`); a node that does not say them (older) leaves the board's own in use. `levelStopPercent` is greyed out on a board without the sensor, like the other tank levels.

## Login (HTTP, no HTTPS yet)
- The page shows Status and Manual (and the pump switch) to anyone; a Log in button (top right) opens a dialog and brings Settings, Log and Firmware. `Core::Auth` (`core/Auth.*`, `IPasswordHasher`): one user, default `admin`/`admin` (nothing stored), after a change `auth.user`, `auth.salt`, `auth.hash` in the store (PBKDF2-HMAC-SHA256, 5000 rounds, mbedTLS in `EspPasswordHasher`); sessions are random 16-byte tokens in memory (30 min idle, max 4, end at restart or when the credentials change), 5 failures lock the login for 60 s. Optional change (a bar reminds while default).
- Enforced on the device: `HttpServer::Authorized` (`Authorization: Bearer`) on PUT settings/wifi/remote, POST restart/firmware, GET log, POST password; GET state/settings/info/wifi/remote and POST pump stay open (the Status page needs them; the sensor node poll uses GET state). WebSocket: `settings.set` needs `?token=`; `state.get`, `settings.get`, `pump.set` stay open. New errors `UNAUTHORIZED` (401) and `TOO_MANY_ATTEMPTS` (429). Login bodies and tokens are never logged.
- HTTPS is on hold (the user's decision): a browser-trusted certificate on a LAN device needs a real domain or a private CA, and flash is at about 92 %.
- The compact OpenAPI document is at 40,767 of the 40,960 bytes the test allows: the next addition has to trim it.

## Documentation brought up to date (December 2026)
- The web page's **Manual** tab is now **Guide** (`#guide`; an old `#manual` link still works). The public part explains the LED, the Status page values, how the pump decides and what to do when the device is not reachable; after login more sections appear in the same tab: the Settings page, every setting one by one (built from the device's own OpenAPI description and the Spanish texts, so it cannot drift), the account, updating, the log and troubleshooting. The LED table keeps a narrow name column and wide text on a phone. No wiring, PWM/UART or protocol details in the Guide.
- `README.md` rewritten to match the firmware (pump modes, night, sensor node, battery, profiles and their pins, login, mDNS names, the generated settings table, updating, troubleshooting). `constitution.md` updated (profiles in use, the login replacing "no authentication", `utcOffsetHours`, the real architecture, new rules from what we learned: exact-size JSON, bounded answers, route and settings capacity, the OpenAPI size, flash budget). New `specs.md` from the SDD template (user stories, business rules, data model, key API contract, out of scope, decision log from the git history). `docs/protocol.md` and `docs/rest-api.md` got the battery and the full settings table.
- `tools/ota.ps1` and `tools/rest-stress.ps1` log in first (`-User`, `-Password`, `admin` / `admin` by default): an update and a settings write need a session. The C# example client has no login and can only read.

## The tank's scale is synced, not sent (December 2026)
- The level readings (`tank.level`, `GET /state`) carry only `cm` and `distanceCm`. `heightCm`, `maxCm`, `minCm`, `criticalCm` and `stopPercent` are gone from them; the page computes 100 % as `heightCm - sensor.minDistanceCm - distanceMarginCm` from the settings of the device that has the sensor (its own, or the node's through the board) and the state's `sensor` block.
- A pump board keeps a copy of the node's 10 sensor settings (`core/RemoteSettings`, `IsSensorSetting`): read from the node's `GET /api/v1/settings` at start, when the Settings page opens (`GET /api/v1/remote/settings?refresh=1`) and when the node's `settingsRev` (a hash of all its settings, in its state) changes; kept in flash (`node.*` keys); the level modes use it (`Tank::SetExternalLevel` gets the scale and the levels from it); each new copy is the event `remote.settings`. A failed read is retried at the next poll and said once in the log.
- The page: greyed settings show the owner's value (the node's, read-only, with a note that says whether it may be old) or are empty when nothing owns them; the Settings tab re-reads the device's settings and asks the board to re-read the node's each time it opens.
- The OpenAPI document is at 40,306 of the 40,960 bytes its test allows (long descriptions were shortened).

## Size and power (December 2026)
- The web page and the OpenAPI description are embedded gzip-compressed (`scripts/build_info.py` writes `web/index.html.gz`, with the build marker put in at build time, and `web/openapi.json.gz` from `docs/openapi.json`; `board_build.embed_files`; served with `Content-Encoding: gzip`). `adapters/codec/OpenApi.cpp` is no longer part of the firmware (only the tests), which also frees the 40 KB the boot-time document held in RAM. The SuperMini and the example node are built without the sensor-node polling code (`WPC_NO_REMOTE_CLIENT`, a stub with the same interface). The SuperMini builds with `CORE_DEBUG_LEVEL=3`.
- Flash: SuperMini 95.9 % to 80.7 % (1,257,296 to 1,057,578 bytes), ESP-32U 96.4 % to 86.0 %.
- Power, per profile: `wifiModemSleep` (radio sleeps between beacons) and `cpuMhz` (80 on the SuperMini); the router is pinged for the page's latency only while a page asks (15 s window). Not measured on hardware: the current figures are datasheet estimates.

## Decisions at the end
- The 2-second heap check in `Firmware.cpp` (`kHeapCheckEveryLoops`) stays for a few days of normal use, then it can be
  set to 0 or removed.
- Not done on purpose: a token for control commands, a snapshot on WebSocket connect, MQTT, UART distance sensor test.
- REST and the WebSocket have no authentication (decided by the project owner): keep the device on a trusted network.

## Rejection Log
None.

- Idle/active pace: `Core::PaceMs`, `RemoteTimeoutMs`, `ActivityHold` (core/Pace.h, test_pace); Firmware::UpdatePace sets `_active` (pump on or asked); `RemoteClient::SetPumpOn` puts `?active=<3 polls>` (0 when off) in the node request and polls at once on a change; `RestApi::SetActivityAsk` on the node. Not tested on a device. The OpenAPI generator limit is now 48 KB (the device carries the compressed file).
- Storage moved from SPIFFS (`/store.json`) to NVS (`NvsStore`, namespace `wpc`; keys over 15 characters become `#` + FNV-1a hex, `Core::NvsKey`). The first start copies the old file once (`store.v` = 1 marks it done) and leaves it in place. Not tested on a device.
- XKC and level (`pumpMode` 3) reworked: the XKC sensors and the level act together (either stops, either starts by day, both at night) with the new settings `xkcLowCm` / `xkcHighCm` as the level thresholds; mode 3 is refused until both are set, and a stored mode 3 without them loads as mode 1. See specs.md DEC-019.
