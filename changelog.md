# Changelog

All notable changes to WaterPumpController are written here, newest first. The format follows [Keep a Changelog](https://keepachangelog.com/),
and the versions follow [Semantic Versioning](https://semver.org/). A release is a git tag (`v1.0.0`). The rules for writing it are in
[constitution.md](constitution.md) (Changelog).

## [Unreleased]

### Changed
- The pump now rests after every stop for a time that grows smoothly with how long it ran (0 for no run, `pumpCooldownTimeM` for a run of `pumpMaxTimeOnM`, a smoothstep curve in between), so running almost the maximum no longer allows another full run at once. `GET /state` and the Status page show the last run, the last rest and the length of the current rest (`lastRunS`, `lastRestS`, `restS`).

### Changed
- The Status page: the water tank is wider, with its title on top and the percentage on its right; the two XKC sensors are marks on the tank (at xkcHighCm and xkcLowCm) labelled with their state (Water Present, No Water, Water Approaching, Water Leaving). The separate Level sensors card is gone. The tank is drawn like a real cistern (neck, sloped shoulders, straight body); 100% is the line where the shoulder starts. On a phone the percentage is on the left of the tank (fixed 2:3 proportions) and the other texts are below it.

### Added
- The name the device answers to can be changed: Settings > Network, *Name on the network* (or `PUT /api/v1/hostname`, with a login). It is kept in flash and used after a restart; `GET /api/v1/info` shows `device.hostnameDefault` and, while a new name waits for the restart, `device.hostnameNext`.

### Changed
- The default names are now `Pump.local` (pump board, was `Bomba.local`) and `WaterTank.local` (sensor node, was `Tanque.local`). A device that has a name saved is not affected; a pump board that has the sensor node as `Tanque.local` must be told the new name (Settings > Sensors).

### Removed
- The `example-sensor-node` environment and its profile (`ExampleSensorNode.h`).

## [1.1.1] - 2026-12-04

### Changed
- The SuperMini sensor node measures its battery on GPIO 1 instead of GPIO 2, a strapping pin that a missing battery pulled low. Move the divider's middle wire to GPIO 1.

## [1.1.0] - 2026-12-04

### Added
- Fault `noLevel`: in the Water level mode (`pumpMode` 2), a level missing for `levelLostStopS` seconds puts the pump in a fault (off, a start is refused, red steady LED) until the level is back. In every other mode a level missing for that time shows the green and red breathing light instead of a fault.
- Settings `xkcReadIdleS` and `xkcReadActiveS`, and the node-owned list grows from 10 to 13 sensor settings.
- Settings `xkcLowCm` and `xkcHighCm` (Settings, Pump): the height in cm of the XKC low and high sensors from the bottom. They replace `minLevelCm` and `levelStopPercent` in mode 3, and both must be set to choose it.

### Changed
- A level missing (the sensor's or the sensor node's) now shows the green and red light only after `levelLostStopS` seconds, in every mode; before it showed at once.
- Sensors and the sensor node are read at an idle pace while the pump is off and an active pace while it is on. The settings `radarDelayS`, `remotePollS` and `remoteTimeoutS` are replaced by `radarDelayIdleS` / `radarDelayActiveS` (10 / 1 s), `remotePollIdleS` / `remotePollActiveS` (30 / 5 s) and `remoteTimeoutIdleS` / `remoteTimeoutActiveS` (40 / 10 s); the three old names are removed from the API, and a device that saved them starts with the new defaults.
- A pump board tells the sensor node in every poll (`GET /api/v1/state?active=<seconds>`) whether the pump is on, and polls it at once when the pump goes on or off. The node reads its sensors at the active pace while asked, and returns to idle by itself.
- The XKC sensors are read every `xkcReadIdleS` (2 s) or `xkcReadActiveS` (1 s) seconds instead of every 250 ms.
- A sensor node counts as lost after the short timeout only once an answer has arrived since the pump went on.
- The settings `pumpMinRunS` and `pumpMinRestartS` are one setting, `pumpHoldS` (default 10 s): the time the pump stays on before a stop is accepted, and off before a start. The two old names are removed from the API and a request that sends them is refused as an unknown field. A device that saved them starts with the default 10 s.
- Settings, the pump's state, the login, the WiFi and the sensor node's copy are stored in NVS instead of a SPIFFS file: a write is one small flash entry, not a rewrite of the whole file. The first start after the update moves what the old file held (nothing is lost, and the file is left in place); no USB flash is needed. A power loss in the middle of saving several settings can now leave some saved and some not.
- The XKC and level pump mode (`pumpMode` 3): the XKC sensors and the level now work together. Either one stops the pump, either one starts it by day, and at night it starts only with the level at or below `criticalLevelCm` and the XKC low sensor dry. The level works alone while the XKC sensors are unavailable.
- A device that saved mode 3 goes back to mode 1 (XKC) at start until the two new heights are set.

### Fixed
- Shorter descriptions of a few settings in the API description, to keep it inside its size limit.

## [1.0.0] - 2026-12-03

First release. What the firmware does is in [README.md](README.md) and [specs.md](specs.md); the history before this version is in git.
