# Changelog

All notable changes to WaterPumpController are written here, newest first. The format follows [Keep a Changelog](https://keepachangelog.com/),
and the versions follow [Semantic Versioning](https://semver.org/). A release is a git tag (`v1.0.0`). The rules for writing it are in
[constitution.md](constitution.md) (Changelog).

## [Unreleased]

### Added
- Settings `xkcLowCm` and `xkcHighCm` (Settings, Pump): the height in cm of the XKC low and high sensors from the bottom. They replace `minLevelCm` and `levelStopPercent` in mode 3, and both must be set to choose it.

### Changed
- The settings `pumpMinRunS` and `pumpMinRestartS` are one setting, `pumpHoldS` (default 10 s): the time the pump stays on before a stop is accepted, and off before a start. The two old names are removed from the API and a request that sends them is refused as an unknown field. A device that saved them starts with the default 10 s.
- Settings, the pump's state, the login, the WiFi and the sensor node's copy are stored in NVS instead of a SPIFFS file: a write is one small flash entry, not a rewrite of the whole file. The first start after the update moves what the old file held (nothing is lost, and the file is left in place); no USB flash is needed. A power loss in the middle of saving several settings can now leave some saved and some not.
- The XKC and level pump mode (`pumpMode` 3): the XKC sensors and the level now work together. Either one stops the pump, either one starts it by day, and at night it starts only with the level at or below `criticalLevelCm` and the XKC low sensor dry. The level works alone while the XKC sensors are unavailable.
- A device that saved mode 3 goes back to mode 1 (XKC) at start until the two new heights are set.

### Fixed
- Shorter descriptions of a few settings in the API description, to keep it inside its size limit.

## [1.0.0] - 2026-12-03

First release. What the firmware does is in [README.md](README.md) and [specs.md](specs.md); the history before this version is in git.
