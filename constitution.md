# Project Constitution: WaterPumpController

Firmware for ESP32 boards that monitor water-tank level and control a pump: a pump board (relay) and a sensor node (level, weather,
battery), each described by a device profile. `specs.md` says what the firmware does; this document says how it is built.
This document is the source of truth for architecture and rules. Changes to it need explicit approval.

## Tech Stack
- **Target:** ESP32 and ESP32-C3 boards (any with FreeRTOS via a device profile). Profiles in use: `esp32u-devkit` and `esp32-devkit-v1`
  (pump boards) and `esp32-c3-supermini` (the sensor node).
- **Build:** PlatformIO, official `espressif32` platform (6.13, Arduino core 2.0.17, GCC 8.4), Arduino framework.
  Language standard: **C++17** (`-std=gnu++17`), the same for the ESP32 build and the native tests.
  Moving to a newer standard requires switching platform (pioarduino) and needs approval.
- **Test:** PlatformIO `native` env + GoogleTest (runs on the PC, no hardware). Unity is not used.
- **Libraries:** ArduinoJson, ESP32Ping (watchdog rule). The HTTP server is the `esp_http_server` that ships with the ESP32
  core (REST and WebSocket); ESPAsyncWebServer and AsyncTCP were removed because they corrupted the heap when connections closed.
  Adafruit DHT sensor library and Adafruit Unified Sensor are used by the DHT weather adapter. From the ESP32 core: ESPmDNS (the
  `<name>.local` names), Update and HTTPClient (firmware updates, polling the sensor node) and mbedTLS (the password hash).
  Removed: WiFiManager, NewPing (the old HC-SR04 driver is gone; A02YYUW_PWM/A02YYUW_UART replace it).
- **Storage:** NVS (the flash key/value partition), behind the `IStore` port; keys over 15 characters are shortened by `Core::NvsKey`
- **Time:** SNTP (ESP-IDF), behind the `IClock` port
- **Supported profiles:** ESP32 (`esp32u-devkit`, `esp32-devkit-v1`) and ESP32-C3 (`esp32-c3-supermini`, the sensor node). One profile
  per environment, chosen with a `PROFILE_*` flag (`app/ActiveProfile.h`); every part of a profile is optional (`kNoPin` / `None`).
- **Time zone:** the `utcOffsetHours` setting (local = UTC + offset, whole hours, no daylight saving).
- **Flash budget:** the pump boards use about 86 % of the update slot and the SuperMini sensor node about 81 %. A new feature that needs flash must say what it removes.
- **Power:** the SuperMini sensor node runs on a battery and a solar panel: its profile has the WiFi radio sleeping between beacons and the CPU at 80 MHz (`wifiModemSleep`, `cpuMhz`). A change that adds periodic radio traffic or CPU work on the node says what it costs.

## Architecture Principles
Ports and adapters (hexagonal) with an event bus.

```
src/
  core/            Pure C++17. NO Arduino, ESP-IDF, FreeRTOS or ArduinoJson includes.
    ports/           IDistanceSensor, IWeatherSensor, IFloatSwitch, ISwitch, IBatteryMeter, IPasswordHasher, IClock, IStore, ILog,
                     INetwork, IRestarter, IStatusLed, IMessageSink
    PumpController   state machine: Idle -> Running -> Cooldown -> Fault
    Battery          Li-ion percent from the voltage, status (ok / low / critical / none)
    Auth             the login: one user, salted hash, in-memory sessions, lockout after repeated failures
    RemoteSensors    the sensor node's readings as this device sees them (age, timeout)
    LogBuffer        the log kept in memory for the Log tab (bounded answers)
    LevelFilter      median filter
    Tank             one sensor + one pump + rules; repeatable unit. Pump modes: Manual, XKC, Level, XKC and Level
    rules/           Rule interface + rules (level, max on-time, night mode, network watchdog)
    Settings         field table (name, ptr, min, max, default); drives validation and (de)serialization
  adapters/        Implement the ports. May use Arduino/ESP-IDF.
    sensors/         A02YYUW_PWM, A02YYUW_UART (+ frame parser), XKC_Y23, DHTDevice (temperature/humidity), AdcBattery
    actuators/       Relay, RgbLed
    storage/         SpiffsStore
    platform/        SntpClock, WifiNetwork (+ mDNS), EspLog and LogCapture, EspPasswordHasher, restart, firmware info
    net/             HttpServer (esp_http_server), WebSocketServer (/ws/v1), RestApi (/api/v1), OtaApi, WebUi, RemoteClient (polls the
                     sensor node), shared CommandQueue and SnapshotCache (later: MQTT)
    codec/           Wire formats: CodecV1 (WebSocket), RestCodec (REST), CodecCommon (shared JSON shapes), OpenApi (the REST description)
  app/             Composition root and application logic.
    Controller       wires core pieces, turns commands/state changes into protocol messages (testable)
    Firmware         builds the adapters, owns the tasks (control, sensor, network)
    Profile          per-device pins, distance sensor type (A02YYUW_PWM or A02YYUW_UART), battery pin and divider, hostname,
                     credentials, network setup; ProfileCheck refuses an invalid one at start
    profiles/        one header per device (Esp32UDevKit.h, Esp32DevKitV1.h, Esp32C3SuperMini.h); pins are
                     commented with the part they belong to
    (main.cpp creates Firmware with a profile)
web/index.html     The whole web page (embedded in the firmware; English and Spanish)
test/              Native tests for core/, codec/ and the controller
specs.md           What the firmware does: user stories, rules, data model, API, decisions
changelog.md       What changed in each version (see Changelog below)
docs/              protocol.md (WebSocket), rest-api.md (REST), openapi.json (generated; see below)
```

Rules of the dependency direction:
- `core` depends on nothing outside `core`. `adapters` depend on `core`. `app` depends on both.
- Interfaces (WebSocket, REST, MQTT, ...) never call services directly. They send **commands** and subscribe to **events** on the bus.
- Hardware, time, storage and logging are reached only through ports, so `core` can be tested with fakes.
- No global or singleton objects. Dependencies are passed through constructors.
- Task model: one sampling task (sensors) and one control task (rules, pump), connected by a queue.
  Shared state is owned by one task; other tasks send messages instead of sharing mutable data.
- Adding a sensor, actuator, interface, rule or tank must not require editing `core` logic
  (a new rule or port implementation is the extension point).

## REST interface
Specified in `docs/rest-api.md` (state, settings, pump, info, log, wifi, remote, restart, firmware, login, logout, session, password, openapi). It uses
the same commands, data shapes and error codes as the WebSocket protocol. Reads come from a cache refreshed by the control task; writes
go through the same command queue and wait for the control task's result. Write requests require `Content-Type: application/json` and the
device sends no CORS headers.

### Access and login
- **Open, no login:** the reads (`state`, `settings`, `info`, `wifi`, `remote`, `openapi.json`) and switching the pump (`POST /pump`,
  WebSocket `pump.set`). The Status page and the sensor node poll need them.
- **Login required:** `PUT` settings / wifi / remote, `POST` restart / firmware / password, `GET /log`, and WebSocket `settings.set`. Every **new**
  write endpoint needs the login (`HttpServer::Authorized`) unless the project owner says otherwise here.
- **The login** (`core/Auth`): one user, `admin` / `admin` until changed; the password is kept only as a salted PBKDF2-HMAC-SHA256 hash
  (never as text); sessions are random tokens in memory (`Authorization: Bearer`, `/ws/v1?token=`), 30 minutes idle, at most 4; 5 wrong
  attempts in a row lock the login for a minute. Passwords and tokens are never written to the log.
- **Plain HTTP** (a decision of the project owner): HTTPS is not implemented, so the device must stay on a trusted network and port 80
  must never be exposed to the internet.

## Keeping the REST description honest
`GET /api/v1/openapi.json` (`adapters/codec/OpenApi.cpp`) is built from the firmware's own tables (settings, error codes,
pump modes). Adding or changing an endpoint, a state field or a setting means updating the description in the same change;
`test_openapi` checks it against the tables (every endpoint is described there) and its size, and `docs/openapi.json` must be regenerated (see `docs/rest-api.md`). The firmware does not build the document: it embeds the committed `docs/openapi.json` compressed (`scripts/build_info.py`), so that
file must be regenerated before building a firmware after the API changed. (The test limits the generator to 64 KB: it is only run by the tests, and the firmware carries the document compressed.)

## Protocol (versioned JSON)
Full specification lives in `docs/protocol.md`.
- **The version is part of the endpoint, not of each message.** The WebSocket path is `/ws/v1`.
  A client connecting to an unsupported path (e.g. `/ws/v9`) is refused at connect time. Messages carry no `v`.
- A future `/ws/v2` may run alongside `/ws/v1`; both are translated by the codec to the same internal events and commands.
- Message shape is identified by its first key, with short descriptive names:
```json
{"event":"pump.state","data":{"on":true,"cooldown":false}}
{"cmd":"pump.set","id":7,"data":{"on":true}}
{"id":7,"ok":true}
{"id":7,"ok":false,"err":"PUMP_COOLDOWN"}
```
- Every command gets exactly one response with the same `id` (a small integer chosen by the client).
- Events: `pump.state`, `tank.level`, `tank.xkc`, `tank.weather`, `tank.battery`, `settings.changed`, and on a board with a sensor node `remote.settings`.
- Events carry no timestamp by default; state payloads include times only when they are part of the state
  (e.g. `onSince`, Unix seconds UTC). Clients may request a full snapshot with `{"cmd":"state.get","id":1}`.
- Breaking changes need a new path version; additive fields do not.
- Field names are camelCase.
- Optional later: MessagePack encoding on a `/ws/v1/bin` path if payload size ever matters.

## Changelog
`changelog.md` (project root) is the record of what changed, starting at version 1.0.0.
- **Format:** Keep a Changelog. An `Unreleased` block on top, then one block per version with its date (`## [1.0.1] - 2027-01-15`), newest
  first. Each block uses only the headings that apply: **Added**, **Changed**, **Fixed**, **Removed**, **Security**. One line per change,
  written for the person who uses the device (what is different), not for the code.
- **When:** in the same commit as the change. A commit that changes behaviour, the REST or WebSocket API, a setting, the stored data, a
  profile or the hardware it needs, the web page, the build or the tools adds its line under `Unreleased`. A commit that only changes
  documentation or tests may skip it.
- **Versions:** Semantic Versioning, `MAJOR.MINOR.PATCH`. A breaking change to the API or to the stored data is a major version, a new
  feature is a minor one, a fix is a patch.
- **Releasing:** the project owner decides when. The `Unreleased` entries move into a new version block with the date, and the commit is
  tagged `vMAJOR.MINOR.PATCH` in git. The firmware's version string comes from `git describe`, so it shows the tag. The REST API has its own
  version (`kApiVersion`, in the OpenAPI description) and changes only for a breaking change to the API, not at every release.

## Boundaries
### ALWAYS DO:
- Put business and safety logic in `core` and cover it with native tests before finishing a task
- Keep the pump safety rules in `PumpController` (min switch interval, max on-time, cooldown, high-level cutoff), never in adapters or interfaces
- Fail safe: on sensor failure, lost time sync, or corrupt state, the pump goes OFF and the controller enters `Fault`
- Validate all external input (commands, settings, stored files) against the Settings field table
- Check and propagate return values of every `Setup()`/IO call (`[[nodiscard]]`)
- Document every public interface (port, event topic, command) with a short comment
- Keep the code compiling (`pio run` for every environment and `pio test -e native`) at every commit
- Add a line to `changelog.md` (Unreleased) in the same commit as any change that is not only documentation or tests (see Changelog)
- Build every JSON answer in one allocation of its exact size (`reserve(measureJson(doc))`) and keep answers bounded (the log answer
  is capped at about 6 KB): a long-running device has the memory, but not in one big block
- Catch `std::bad_alloc` where a large answer is built inside an HTTP handler, and answer 503 instead of aborting
- When adding a route, count the routes: `HttpServer`'s `max_uri_handlers` must stay above them (too few and the server does not start)
- When adding a setting, keep the settings table under `Command::kMaxSettingValues` (64), the full settings object under `RestCodec::kMaxBodyBytes` and
  `CodecV1::kMaxMessageBytes` (1536; the tests check all three), and update the OpenAPI description, the Spanish texts
  and the docs in the same change

### ASK FIRST:
- Before releasing a version (moving the Unreleased entries into a version block and tagging it)
- Before adding any new third-party library
- Before changing a port interface in `core/ports`
- Before changing the protocol (any change to `docs/protocol.md`)
- Before changing the stored file format
- Before changing task layout, priorities or stack sizes
- Before changing this constitution

### NEVER DO:
- Never touch a network socket from more than one task: hand work to the HTTP server task (`httpd_queue_work`)
- Never include Arduino, ESP-IDF, FreeRTOS or ArduinoJson headers in `core/`
- Never use singletons or mutable globals
- Never hardcode secrets (WiFi credentials, tokens); use `secrets.h` (git-ignored) or provisioning
- Never block a task with long delays in the control loop (no `delay()` there)
- Never turn the pump on without checking the high-level sensor and the cooldown state
- Never add features outside the agreed spec (`specs.md`)
- Never write a password, a session token or the WiFi password to the log or to an answer
- Never commit generated `.pio/` content

## Code Style
- Namespace: `CE` (adapters in `CE::Adapters`, core in `CE::Core`)
- Types and methods: `PascalCase`; private members: `_camelCase`; constants: `kPascalCase`
- Interfaces start with `I` (`ISwitch`)
- Hardware adapters keep the name of the device they drive (`XKC_Y23`, `A02YYUW_PWM`, `A02YYUW_UART`)
- Header guards: `#pragma once`; headers `.h` for classes, `.hpp` for header-only
- Max function length: 50 lines; max file length: 300 lines
- Prefer `constexpr`, `enum class`, `std::function`/interfaces over macros
- Logging through `ILog` in `core`; `ESP_LOGx` only in adapters and `app`
- No dynamic allocation in the control loop after startup

## Error Handling Standards
- `core` returns explicit results (`bool` or a small `Result`/error-code enum); exceptions are not used (the only exception handling is
  `std::bad_alloc` at the edge, where an HTTP answer or the OpenAPI document is built)
- Protocol errors use the `err` field of the response with a stable code:
  `BAD_REQUEST`, `UNKNOWN_COMMAND`, `UNKNOWN_FIELD`, `INVALID_VALUE`,
  `PUMP_COOLDOWN`, `PUMP_TOO_SOON`, `HIGH_LEVEL`, `PUMP_FAULT`, `NOT_AVAILABLE`, `UNAUTHORIZED` (401), `TOO_MANY_ATTEMPTS` (429), `INTERNAL`
- Every error is logged once, at the layer that handles it
- A failed `Setup()` of a non-critical adapter (e.g. network) must not stop the pump logic from running safely

## Testing Requirements
- Native tests for all `core/` logic and the codec; target >= 80% line coverage of `core/`
- Test file naming: `test/test_<unit>/test_<unit>.cpp`
- AAA pattern: Arrange, Act, Assert
- Hardware, time, storage and network are replaced with fakes (`FakeClock`, `FakeSwitch`, `FakeStore`, `FakeSensor`)
- Required cases for `PumpController`: min switch interval, max on-time then cooldown, cooldown expiry,
  high-level cutoff, low-level start, sensor fault, state restore after reboot
- Required cases for `Tank`: every pump mode (including the night and confirmation rules), level lost, a level from the sensor node
- Required cases for `Auth`: default login, wrong password, lockout, session expiry, password change, nothing stored as text

## Settings Standards
- One field table describes every setting: name, type, default, min, max
- The same table drives validation, persistence and the protocol
- Invalid values are rejected with `INVALID_VALUE`; the previous value is kept
- Rules between settings are checked together (`criticalLevelCm < minLevelCm < heightCm`, each poll below its own timeout, each active delay at or below its idle one,
  `batteryCriticalPercent < batteryLowPercent`, the six `batteryCustomMv*` voltages going down from 100 % to 0 %)

## Migration Plan (completed)
1. Add `[env:native]`, `core/ports`, fakes, and `PumpController` with tests
2. `LevelFilter`, `Settings` field table, rules, `Tank`
3. Codec + `docs/protocol.md` with tests
4. Adapters (drivers, NVS, SNTP, network, WebSocket, ping watchdog rule)
5. Composition root and `profiles/esp32u-devkit`
6. Remove old `services/`, `os/`, `domain/` code and unused libraries
Each step is a separate commit on a dedicated branch.
