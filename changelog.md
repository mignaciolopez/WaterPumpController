# Changelog

All notable changes to WaterPumpController are written here, newest first. The format follows [Keep a Changelog](https://keepachangelog.com/),
and the versions follow [Semantic Versioning](https://semver.org/). A release is a git tag (`v1.0.0`). The rules for writing it are in
[constitution.md](constitution.md) (Changelog).

## [Unreleased]

## [1.1.0] - 2026-12-06

### Added
- The pump is tested after every start: the next `pumpProveReadings` level readings (3 by default, 0 = off; the radar's, or the sensor node's) must include one higher than the level before the start. If not, the pump is stopped; the first failure in a row rests a minute, the second the whole cooldown, and the third is the fault `pumpDry` (red steady), kept in flash until a logged-in person presses *Clear the fault* on the Pump card (`POST /api/v1/pump/clear`). New setting `pumpProveReadings`.
- RGB LED brightness: two sliders in the new Settings > RGB tab (`ledDayPercent`, `ledNightPercent`, 0 to 100): by day and during the pump's night hours. A fault, in red, keeps the day brightness (full when that is 0). The tab only shows on a device with the LED (`features.led` in `GET /api/v1/info`).
- The REST request limit is 1024 bytes (it was 768) and a settings command may carry 48 values (it was 40): the settings no longer fit in the old limits.

### Fixed
- Status page, Pump card: *Last run* now counts from the moment the pump starts and stops counting the moment it stops (it used to show the previous run until the pump stopped). *Last rest* counts from the moment the pump stops (the rest begins there) and stops when it starts again.

## [1.0.0] - 2026-12-04

First release. What the firmware does is in [README.md](README.md) and [specs.md](specs.md); the history before this version is in git.
