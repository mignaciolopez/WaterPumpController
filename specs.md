# WaterPumpController Product Specification

> Written from what the firmware does today (December 2026). Parts marked **(to review)** are proposals for the project owner to
> confirm or change: target users, success metrics and the out-of-scope list. Dates in the Decision Log come from the git history.

## 1. Overview

**Problem Statement:** A water tank on a roof or a hill has to stay filled without anyone watching it: the pump must start when the water
is low and stop before the tank overflows or the pump runs dry or overheats, and the owner wants to see the level, the weather and the
state of the equipment from a phone, and change the behaviour without climbing to the tank or taking out a cable.

**Target Users (to review):**
- The owner of one tank and one pump, with basic electronics skills, who builds and flashes the boards.
- The people of the household, who only look at the Status page and sometimes switch the pump.

**Success Metrics (to review):**
- The pump never runs longer than `pumpMaxTimeOnM` in one go, never runs with the tank full or the clock unknown, and is off after any fault.
- The water level, the pump state and the battery are visible on a phone within one second of a change, with no software installed.
- A firmware update completes from the web page without a cable, and a bad one returns to the previous version by itself.
- A setting changed on the page is in effect and survives a restart.
- A board that loses WiFi or its sensor node ends in a safe state (pump off) and recovers by itself.

## 2. User Stories

### US-001: Keep the tank filled
**As a** tank owner
**I want** the pump to start when the water is low and stop when the tank is full
**So that** I do not have to watch the tank
**Acceptance Criteria:**
- The pump mode (Manual, XKC, Level, XKC and level) decides who starts and stops the pump (BR-001)
- In the XKC mode the pump starts when the low level sensor stops seeing water and stops when the high one sees it
- In the Level mode the pump starts at or below the minimum level (the critical level at night) and stops at or above the stop percent
- In the XKC and level mode the XKC sensors and the level work together: either one stops the pump and either one starts it by day; at night both must agree. The heights of the XKC sensors (`xkcLowCm`, `xkcHighCm`) are the day start and the stop levels
- A reading must hold for the confirmation time before the pump acts (BR-002)

### US-002: Protect the pump
**As a** tank owner
**I want** the pump to respect safety limits whatever the mode
**So that** it does not burn out, cycle or flood the tank
**Acceptance Criteria:**
- A minimum run time and a minimum rest time apply (BR-003)
- A maximum continuous run is followed by a cooldown (BR-004)
- The pump is off at boot, after a fault and while the clock is unknown (BR-005)
- The high level sensor always stops the pump and refuses a start
- A fault never leaves the pump running

### US-003: See the water level
**As a** household member
**I want** to see how full the tank is
**So that** I know if there is water without going to the tank
**Acceptance Criteria:**
- The level is shown as a percentage of the full tank (large) and in cm, with marks for the critical, minimum and stop levels
- While the sensor has no reading the last level stays dimmed with a spinner
- If the sensor measures a larger distance than the tank height, the page warns that the height setting does not fit (BR-009)
- The level is 100 % at the closest distance the sensor can read plus a configurable margin (BR-009)

### US-004: Switch the pump by hand
**As a** tank owner
**I want** to switch the pump on or off from the page
**So that** I can fill the tank or stop the pump at any time
**Acceptance Criteria:**
- The switch needs no login
- The safety rules still apply: a refused request answers why (`PUMP_COOLDOWN`, `PUMP_TOO_SOON`, `HIGH_LEVEL`, `PUMP_FAULT`)
- By hand the pump can start at night even with `pumpAtNight` off

### US-005: Control when the pump may start by itself
**As a** tank owner
**I want** to forbid automatic starts at night
**So that** the pump does not wake the house
**Acceptance Criteria:**
- Night is between `nightStartHour` and `nightEndHour` in local time (`utcOffsetHours`)
- With `pumpAtNight` = 0 no automatic start happens at night, in any mode (BR-006)
- With the clock unknown the pump does not run (US-002)

### US-006: Split the sensors from the pump
**As a** tank owner
**I want** the sensors next to the tank and the relay somewhere else
**So that** each board sits where its parts are
**Acceptance Criteria:**
- A pump board takes the level, the weather and the XKC states from a sensor node, by IP address or name
- The node is asked every `remotePollIdleS` seconds while the pump is off and every `remotePollActiveS` while it is on; its loss stops the pump and keeps it off (BR-007)
- Sensors are read at an idle pace while the pump is off and an active one while it is on, and a pump board tells the node which (BR-016)
- The sensors' settings are changed on the node; on the pump board they are greyed out, read-only, show the node's real values and link to the node (BR-015)
- The tank's scale and levels are not sent with every level reading: they are in the settings, which a board reads from the node (BR-015) and every page reads at start and when Settings opens
- Settings that nothing owns (the pump settings on the sensor node) are greyed out and empty
- A sensor a board has itself is never replaced by the node's

### US-007: Know the battery
**As a** tank owner
**I want** the battery charge on the page
**So that** I can replace or charge it before the node stops
**Acceptance Criteria:**
- Only a device whose profile has a battery pin shows the Battery card and the Battery settings tab
- The card shows the percent (large), the voltage and a bar from red (0 %) through yellow (50 %) to green (100 %)
- Low and critical charge are flagged under the configured percentages; no battery connected is said (BR-010)
- The voltage can be matched to a multimeter with a calibration offset

### US-008: Use it from any phone or PC
**As a** household member
**I want** to open a page by a name
**So that** I need no app and no IP address
**Acceptance Criteria:**
- The page is served by the board; Status and Guide are visible without login; the top bar stays visible while scrolling
- Each board answers to a name (`Pump.local`, `WaterTank.local`, ...) that the owner can change (BR-020)
- The page is in English and Spanish and shows only what the device has
- Values update live; with no answer for a second a large red bar says the device is not connected, and the page reconnects by itself

### US-009: Protect changes with a login
**As a** tank owner
**I want** changes to need a user and password
**So that** a visitor on the network can look and switch the pump but not reconfigure it
**Acceptance Criteria:**
- Without login: read the state, settings, info and WiFi; switch the pump (BR-011)
- With login: change settings, WiFi and the sensor node, restart, update the firmware, read the log, change the password
- The first user is `admin` / `admin`; changing it is optional and a bar reminds while it is the default
- The password is stored only as a salted hash; a wrong password five times locks the login for a minute (BR-012)

### US-010: Change settings
**As a** tank owner
**I want** to adjust the behaviour from the page
**So that** I can tune the pump without reflashing
**Acceptance Criteria:**
- Settings are grouped in sub tabs (Pump, Sensors, Battery, Network, General) and saved together with one button
- Values are checked against their range and the rules between settings; an invalid change is refused and nothing changes (BR-013)
- Settings survive a restart
- Settings that do not apply to the device are greyed out, with the reason

### US-011: Update the firmware over WiFi
**As a** tank owner
**I want** to install a new firmware from the page
**So that** I do not need a cable at the tank
**Acceptance Criteria:**
- The page reads the file's version, build time and target and compares it with the installed one
- The pump is switched off and locked out for 5 minutes during the update (BR-014)
- The new firmware is tested for about 2 minutes; if it fails or restarts, the previous version returns and the page says so in red
- The sensor node is not polled while a firmware arrives

### US-012: Find out what happened
**As a** tank owner
**I want** the device's log on the page
**So that** I can diagnose a problem without a serial cable
**Acceptance Criteria:**
- The Log tab shows the same lines as the serial monitor, updated every 2 seconds, each with its date and time of day in local time (the uptime before the clock is set), with debug, REST and library lines switchable
- Library and REST lines are device settings: off means the device does not write them anywhere
- An answer is bounded in size; the page continues where the last one ended

### US-013: Read the status LED
**As a** household member
**I want** a light that says if all is well
**So that** I can tell from a distance
**Acceptance Criteria:**
- Red steady is a fault; yellow means not ready or firmware work; green and red breathing means a sensor has no data; green and blue breathing means the pump runs; green steady means all fine
- Higher priority patterns win; the Guide tab shows the table

### US-015: Build a sealed box
**As** the owner **I want** each board in a weatherproof box with sealed connectors **So that** I can plug in or swap a sensor without opening the box and keep its rating
**Acceptance Criteria:**
- Every sensor plugs into a panel-mount M12 connector, all with the same pinout (BR-018)
- Power and the relay have their own connectors that cannot be mixed up with a sensor port (BR-019)
- One PCB design covers every profile, in two sizes (the SuperMini and the ESP32-U)

### US-014: Survive network trouble
**As a** tank owner
**I want** the board to recover from a lost network
**So that** I do not have to go and restart it
**Acceptance Criteria:**
- The board pings the router every `watchdogDelayS`, reconnects WiFi and restarts after `maxReconnects` failed rounds
- The pump rules do not depend on the network, except the clock they need

## 3. Business Rules

### BR-001: Pump drive
**Given** the setting `pumpMode`
**When** the pump may start or stop
**Then** mode 0 (Manual) starts only by hand, and the XKC high sensor and the time limits still stop it
**And** mode 1 (XKC) starts when the low sensor is dry and stops when the high sensor sees water
**And** mode 2 (Level) starts at or below `minLevelCm` (`criticalLevelCm` at night) and stops at or above `levelStopPercent` of the full tank, ignoring the XKC sensors
**And** mode 3 (XKC and level) needs `xkcLowCm` and `xkcHighCm` (cm from the bottom, low below high); either the XKC high sensor or the level at or above `xkcHighCm` stops the pump; by day either the XKC low sensor or the level at or below `xkcLowCm` starts it; at night it starts only with the level at or below `criticalLevelCm` and the XKC low sensor dry
**And** in mode 3 the level works alone, with the same heights, while the XKC sensors are unavailable (node lost, not confirmed yet)

### BR-002: Confirmation
**Given** an XKC reading or a level past the start or stop point
**When** it stays unchanged for `xkcConfirmS` (XKC) or `levelConfirmS` (level modes) seconds
**Then** the pump acts
**And** a shorter glitch is ignored; 0 means at once

### BR-003: Minimum times
**Given** a pump that has just started or stopped
**When** a stop is requested within `pumpHoldS` seconds of starting, or a start within `pumpHoldS` seconds of stopping
**Then** the request is refused with `PUMP_TOO_SOON`
**And** a safety stop is never delayed

### BR-004: Maximum run and cooldown
**Given** a pump that has run `pumpMaxTimeOnM` minutes continuously, in any mode
**When** the limit is reached
**Then** it is stopped and locked out for `pumpCooldownTimeM` minutes
**And** after every stop (not only this one) the pump rests for a time that grows smoothly with how long it ran: 0 for no run, `pumpCooldownTimeM` for `pumpMaxTimeOnM`, and `cooldown × x²(3 − 2x)` in between (x = run / `pumpMaxTimeOnM`); the state shows `lastRunS`, `lastRestS` and `restS` (BR-021)
**And** a start request during the cooldown is refused with `PUMP_COOLDOWN`
**And** neither setting can be 0, so the cooldown cannot be switched off

### BR-005: Faults and fail-safe
**Given** the clock is not synchronized, or the high sensor is wet while the low one is dry, or storage or memory failed
**When** the condition holds
**Then** the pump is off and a start is refused with `PUMP_FAULT` (`noTime`, `sensorInconsistent`, `noLevel`, `pumpDry`)
**And** the fault clears by itself when the condition ends
**And** the relay is off at boot and the pump counts as stopped, so the waiting times and any cooldown still apply

### BR-006: Night
**Given** the local hour is between `nightStartHour` and `nightEndHour`
**When** an automatic start would happen in any mode
**Then** it happens only if `pumpAtNight` = 1
**And** in the level modes the start level at night is `criticalLevelCm`
**And** a start by hand is always possible

### BR-016: Idle and active pace
**Given** a device with sensors, or a pump board with a sensor node
**When** the pump is off (idle) or on (active)
**Then** the distance sensor is read every `radarDelayIdleS` or `radarDelayActiveS` seconds, the XKC sensors every `xkcReadIdleS` or `xkcReadActiveS`, and the node is asked every `remotePollIdleS` or `remotePollActiveS`
**And** a pump board tells the node in every request (`?active=<seconds>`) so the node reads at the active pace; it goes back to idle by itself when the requests stop, and at once when the board says the pump is off
**And** the board asks the node right away when its pump goes on or off
**So that** the devices use little power and WiFi while nothing happens, and watch closely while the pump runs
**Acceptance Criteria:**
- An active delay is at most its idle one
- The sensor node's two timeouts are above their polls; the short one applies only after an answer arrived since the pump went on

### BR-017: Level missing
**Given** a device that expects a water level (its own distance sensor, or a sensor node that has one)
**When** the level is missing for `levelLostStopS` seconds
**Then** in the Water level mode the pump is in the fault `noLevel` (off, a start is refused, red steady light) until the level is back
**And** in every other mode the light is green and red breathing fast, and there is no fault (in XKC and level the XKC sensors keep working)
**So that** a pump that depends on the level never runs blind, and a missing level is never silent
**Acceptance Criteria:**
- The time is measured on a timer, so it does not need the time of day
- The fault clears by itself

### BR-018: Sensor ports
**Given** a box with sensor ports
**When** a sensor is plugged in
**Then** each sensor has its own named port, a panel-mount M12, A-coded, 4-pin, wired as pin 1 3V3, pin 2 GND and then its signals: XKC_Y23 low and high use three terminal positions (OUT), the DHT11 and DHT22 three (DATA), the A02YYUW four (TRIG/RX, ECHO/TX: the sensor's own wires)
**And** everything runs at 3.3 V and no port carries 5 V; every port is wired to the fixed GPIOs of its profile (no new GPIO is needed for the DHT22)
**And** the connector's flying leads end in pluggable green screw terminals (5.08 mm pitch: a header on the PCB and a plug with the screws), so the board has room for them
**So that** a sensor can be swapped without opening the box

### BR-019: Power, relay, LED and battery ports
**Given** a box
**When** it is powered, drives a pump or shows its status
**Then** power comes in through an M8 2-pin connector or a barrel plug (the PCB has both, one is soldered), the relay lead uses an M8 3-pin (3V3, GND, signal) and the RGB LED has a 4-position terminal (R, G, B, common)
**And** the battery connects to a 2-position terminal or to a Micro JST 1.25 mm 2-pin socket (both are on the board, only one is used)
**And** the ESP, the sensors and the relay are fed at 3.3 V
**And** both boards have sockets for a TP4056 charger, an MT3608 step-up (set to 5 V) and a Mini560 step-down (5 V to 3.3 V), chained in that order: power in or the charger USB, the TP4056 (battery on B+ and B-), the step-up, the step-down, and its 3.3 V feeds every circuit, with a 100 uF and a 100 nF capacitor on the rail
**And** Power in is 5 V only and goes through a fuse, a TVS diode and a Schottky diode to the charger; the ESP's 3V3 feed has a jumper to pull before plugging the ESP's USB in
**And** mains is never on the PCB: the relay is a module outside the box
**And** every unused port has a screw cap, the connectors are on the bottom face and there is a breather vent

### BR-020: Name on the network
**Given** a device with a network
**When** the owner saves a name in Settings > Network (or `PUT /api/v1/hostname`) while logged in
**Then** the device keeps it in flash and announces `<name>.local` after the next restart; until then it keeps the name in use, and `GET /api/v1/info` shows both (`hostname`, `hostnameNext`)
**And** the name is 1 to 63 letters, digits or hyphens, not starting or ending with a hyphen; empty goes back to the profile's default
**So that** two devices of the same kind can have different names

### BR-021: The rest grows with the run
**Given** a pump that stops for any reason except a fault
**When** it has run for `R` seconds
**Then** it rests `pumpCooldownTimeM × s(R / pumpMaxTimeOnM)` where `s(x) = x²(3 − 2x)` and x is at most 1, and a start is refused (`PUMP_COOLDOWN`) until the rest is over
**And** a new run after a short one is not made to wait for the full cooldown, but running almost the maximum time and starting again at once is no longer possible
**So that** the pump cannot run the maximum, stop just short of the limit and run the maximum again

### BR-023: The pump must move water
**Given** a pump that has just started (by itself or by hand) on a device that knows the water level (its own radar, or the sensor node's) from before the start
**When** none of the next `pumpProveReadings` level readings (3 by default; one reading = one median of the radar, or one answer of the node) is higher than the level before the start (higher = by at least 0.1 cm)
**Then** the pump is stopped at once, whatever the minimum run time
**And** the first failure in a row rests 60 s, after which the pump may start again by itself; the second rests the whole `pumpCooldownTimeM`; the third is the fault `pumpDry` (red steady light, a start is refused)
**And** one reading that is higher ends the test and starts the count of failures again; a stop before the readings come decides nothing
**And** `pumpDry` and the count are kept in flash, survive a restart and are cleared only by `POST /api/v1/pump/clear` (a login is needed)
**And** with `pumpProveReadings` 0, or with no level before the start (an XKC-only board, a lost level), nothing is tested
**So that** a pump that runs dry, against a closed valve or on an empty source, is stopped and a person looks at it

### BR-024: Brightness of the RGB LED
**Given** a device with an RGB status LED
**When** the owner sets `ledDayPercent` and `ledNightPercent` (0..100, Settings > RGB: two sliders)
**Then** every colour and effect of the LED is scaled to the day percentage by day and to the night percentage during the night hours (`nightStartHour` to `nightEndHour`, the same ones as the pump, local time); while the clock is not set it is day
**And** the red of a fault is not scaled by the night: it is shown at the day percentage, and at 100 % when the day percentage is 0
**And** the RGB tab is shown only when `GET /api/v1/info` says `features.led`
**So that** the LED does not light the room at night and a problem is still seen

### BR-025: Battery type
**Given** a device with a battery
**When** the owner picks the type in Settings > Battery (drop down, setting `batteryType`)
**Then** the percent comes from that type's curve: LiPo / Li-ion (the curve of BR-010), LiFePO4 (3.60 V = 100 %, 3.33 = 75, 3.30 = 50, 3.25 = 25, 3.10 = 5, 2.80 = 0) or Custom
**And** Custom uses the six settings `batteryCustomMv100`, `75`, `50`, `25`, `5` and `0` (millivolts at those percents, straight lines between them), which must go down from 100 % to 0 %; the page shows them only for Custom, and a curve that does not go down is refused (`INVALID_VALUE`)
**And** `batterySamples` (1..64, default 16) sets how many ADC samples each measurement averages
**So that** a LiFePO4 cell, or any other single cell, shows a sensible percent; the "no battery" window (below 2.0 V, above 4.8 V) and the thresholds do not change

### BR-007: Sensor node lost
**Given** a pump board with a sensor node address
**When** no fresh data arrives for `remoteTimeoutActiveS` seconds (pump on, once an answer has come in since it went on) or `remoteTimeoutIdleS` seconds (pump off)
**Then** the pump is stopped and kept off, even in manual mode, and the LED is red
**And** it works again by itself when the node answers
**And** the node's values stay on the page, dimmed, with a spinner
**And** each poll setting must stay below its own timeout

### BR-008: Level lost in the level modes
**Given** a running pump in a level mode
**When** no level is available (the distance sensor or the node does not answer) for `levelLostStopS` seconds
**Then** the pump is stopped

### BR-009: Level scale
**Given** the tank height `heightCm`, the sensor's closest reading (3 cm for the A02YYUW) and `distanceMarginCm`
**When** the level is computed
**Then** level = `heightCm` - (distance + `filteredDistanceOffsetCm`), clamped to 0 .. `maxCm`
**And** `maxCm` = `heightCm` - 3 - `distanceMarginCm` is 100 % of the tank
**And** a measured distance larger than `heightCm` (whole centimetres) shows a warning and a level of 0 %
**And** no echo right after a reading near the minimum range is taken as water in the blind zone (full) only while the low XKC sensor sees water, otherwise it is a failure and the level is unknown

### BR-010: Battery status
**Given** a battery reading (the measured voltage times the divider ratio plus `batteryCalibrationMv`)
**When** the voltage is below 2.0 V or above 4.8 V (a pin left floating reads high)
**Then** the status is `none` (no battery connected) and there is no percent
**And** otherwise the percent comes from the curve of `batteryType` (BR-025): LiPo (4.20 V = 100 %, 3.95 = 75, 3.80 = 50, 3.70 = 25, 3.50 = 5, 3.30 = 0), LiFePO4 or Custom
**And** the status is `critical` at or below `batteryCriticalPercent`, `low` at or below `batteryLowPercent`, else `ok`; `unknown` before the first reading
**And** `batteryCriticalPercent` must stay below `batteryLowPercent`

### BR-011: Access
**Given** a request to the device
**When** it only reads state, settings, info, WiFi or the sensor node, or switches the pump
**Then** no login is needed
**And** any other write, restart, firmware update, password change or reading the log needs a live session, otherwise `UNAUTHORIZED` (401)
**And** over the WebSocket, `settings.set` needs the connection to carry a live session token

### BR-012: Login
**Given** the user `admin` with the password `admin` until changed
**When** a user logs in or changes the password
**Then** the new password is 6 to 64 characters, the user name is letters, digits, `.`, `_` or `-` (up to 32), and the current password is asked again
**And** a change ends every other session; a session ends after 30 minutes unused; at most 4 sessions exist
**And** five wrong logins in a row answer `TOO_MANY_ATTEMPTS` (429) for a minute
**And** a password or a token is never written to the log

### BR-013: Settings validation
**Given** one or more settings in a request
**When** a value is not an integer, is out of range, or breaks `criticalLevelCm < minLevelCm < heightCm`, each poll below its own timeout, an active delay above its idle one or `batteryCriticalPercent < batteryLowPercent`
**Then** the whole request is refused with `INVALID_VALUE` and nothing changes
**And** a valid request is applied, saved in flash and announced with `settings.changed`

### BR-014: Firmware update
**Given** a firmware file is uploaded by a logged-in user
**When** it is received
**Then** the pump is switched off and locked out for 5 minutes, the file is written to the other slot and the device restarts into it
**And** the new firmware must connect WiFi, synchronize the clock, keep the control loop running and keep memory healthy for about 2 minutes
**And** otherwise, or after a crash or restart before passing, the previous firmware returns and the failure is reported (`update.last = rolledBack`, with the reason)

### BR-015: The sensor node's settings on a pump board
**Given** a pump board with a sensor node address
**When** the board starts, the Settings page opens, or the node's `settingsRev` (one number in the state the board already polls) changes
**Then** the board reads the node's `GET /api/v1/settings`, keeps the sensor settings in flash and announces them to its pages (`remote.settings`)
**And** if the node cannot be reached the last copy is used and shown as old, and the board tries again at the next poll
**And** the level modes use that copy for the scale and the start and stop levels; until a copy exists they use the board's own settings
**And** the settings the node owns are read-only on the board, whatever it holds

## 4. Data Model (Conceptual)

### Pump state
- `mode`: enum (idle | running | cooldown | fault)
- `on`: boolean
- `cooldown`: boolean
- `fault`: enum (none | noTime | sensorInconsistent | noLevel | pumpDry)
- `onAt`, `offAt`, `cooldownAt`: Unix time in seconds (0 = never)

### Level
- `cm`: number (0.1 resolution, null while unknown)
- `distanceCm`: number (what the sensor measured; absent while unknown)
- The tank's scale (`heightCm`, `distanceMarginCm`, `minLevelCm`, `criticalLevelCm`, `levelStopPercent`) is **not** part of the level: it is in the settings of the device that has the distance sensor, and 100 % is `heightCm - sensor.minDistanceCm - distanceMarginCm`

### Remote settings (a pump board's copy of the sensor node's settings)
- `known`: boolean (a copy exists); `fresh`: boolean (read from the node since the address was set or the device started); `ageS`: integer (when fresh)
- `settings`: the node's 13 sensor settings by name (`heightCm`, `minLevelCm`, `criticalLevelCm`, `levelStopPercent`, `distanceMarginCm`, `filteredDistanceOffsetCm`, `radarDelayIdleS`, `radarDelayActiveS`, `medianWindow`, `weatherDelayS`, `xkcConfirmS`, `xkcReadIdleS`, `xkcReadActiveS`)
- Kept in flash; the revision number of the node's settings (`settingsRev` in its state) at the time of the read is kept with it

### XKC state
- `low`, `high`: boolean or null (sees water); `approaching` per sensor (sees water but not confirmed yet)

### Weather
- `temperatureC`, `humidity`, `heatIndexC`: numbers (0.1 resolution), null while there is no valid reading

### Battery
- `connected`: boolean; `volts`: number (0.01) or null; `percent`: integer or null; `status`: enum (unknown | none | ok | low | critical)

### Settings (31 integers)
Defined once in the firmware's field table (name, default, minimum, maximum, meaning), which drives validation, storage, the protocol, the
OpenAPI description and the page's form. Groups: **Pump** (mode, night, level start and stop, confirmation, time limits),
**Sensors** (tank height and margin, offsets and delays, XKC confirmation, sensor node timeout and polling), **Battery** (calibration,
read period, low and critical percent), **Network** (check period, reconnect rounds) and **General** (time zone, log options). The
full table is in the README.

### Session
- `token`: random 128-bit value (32 hex characters), in memory only; `user`; time of last use

### Device features
- `pump`, `pumpSensors`, `pumpAutomatic`, `level`, `weather`, `xkc`, `xkcLocal`, `levelLocal`, `weatherLocal`, `remote`, `battery`: what the
  device has, so a client shows only what exists

### Device profile
- Which parts a board has and where (relay, XKC low / high, distance sensor and its pins or serial port, DHT, RGB LED, battery pin and divider
  ratio), `network`, `remoteSensors`, WiFi credentials, NTP server, HTTP port, hostname. Every part is optional; an invalid profile is refused at start.

## 5. API Contract

Full detail: [docs/rest-api.md](docs/rest-api.md), [docs/protocol.md](docs/protocol.md) and the device's own `/api/v1/openapi.json`
(copy: [docs/openapi.json](docs/openapi.json)). Writes need `Content-Type: application/json` and a body of at most 1536 bytes. Errors are
`{"ok":false,"err":"<CODE>"}`.

### GET /api/v1/state
**Purpose:** The pump, the level, the sensor range, the XKC sensors, the weather and the battery (each block only if the device has it)
**Login:** no
**Success Response (200):**
{
"pump": {"mode":"running","on":true,"cooldown":false,"fault":"none","onAt":1795875075,"offAt":1795874874,"cooldownAt":0},
"level": {"cm":72.2,"distanceCm":67.8},
"sensor": {"minDistanceCm":3,"maxDistanceCm":450},
"weather": {"temperatureC":23.4,"humidity":61.0,"heatIndexC":24.0},
"battery": {"connected":true,"volts":3.92,"percent":70,"status":"ok"},
"settingsRev": 2917424305
}

### POST /api/v1/pump
**Purpose:** Switch the pump on or off (the safety rules apply)
**Login:** no
**Request Body:** {"on": true}
**Success Response (200):** {"ok": true}
**Error Responses:**
- 400: BAD_REQUEST, UNKNOWN_FIELD
- 404: NOT_AVAILABLE (the device has no pump)
- 409: PUMP_COOLDOWN, PUMP_TOO_SOON, HIGH_LEVEL, PUMP_FAULT
- 415: Content-Type is not application/json

### GET /api/v1/settings and PUT /api/v1/settings
**Purpose:** Read all settings (no login); change one or more, all or nothing (login)
**Request Body (PUT):** {"minLevelCm": 60, "pumpMaxTimeOnM": 15}
**Success Response (200):** {"ok": true}
**Error Responses:**
- 400: BAD_REQUEST, UNKNOWN_FIELD
- 401: UNAUTHORIZED
- 422: INVALID_VALUE (not an integer, out of range, or a rule between settings broken)

### POST /api/v1/login
**Purpose:** Start a session
**Login:** no
**Request Body:** {"user": "admin", "password": "admin"}
**Success Response (200):** {"ok":true,"token":"<32 hex characters>","user":"admin","isDefault":true}
**Error Responses:**
- 401: UNAUTHORIZED (wrong user or password)
- 429: TOO_MANY_ATTEMPTS

### POST /api/v1/password
**Purpose:** Change the password (and optionally the user)
**Login:** yes (`Authorization: Bearer <token>`)
**Request Body:** {"current": "admin", "password": "a-new-password", "user": "admin"}
**Success Response (200):** {"ok": true}
**Error Responses:**
- 401: UNAUTHORIZED (no session, or the current password is wrong)
- 422: INVALID_VALUE (password not 6 to 64 characters, or a bad user name)
- 500: INTERNAL (it could not be saved)

### Other endpoints

| Method | Path | Login | Purpose |
|---|---|---|---|
| `GET` | `/api/v1/info` | no | Firmware version, slot and state, features, update result, uptime, memory |
| `GET` / `PUT` | `/api/v1/wifi` | write: yes | The WiFi connection; try another network (kept only if it connects within 30 s) |
| `GET` / `PUT` | `/api/v1/remote` | write: yes | The sensor node address (an IPv4 address or a name) and the link state |
| `GET` | `/api/v1/log?after=N` | yes | Log lines newer than N (bounded size) |
| `POST` | `/api/v1/restart` | yes | Restart the device (the pump is off while it restarts) |
| `POST` | `/api/v1/firmware` | yes | Install a firmware file (raw body) |
| `POST` | `/api/v1/logout` | no | End the session of the token sent |
| `GET` | `/api/v1/session` | no | Is the token a live session? |
| `GET` | `/api/v1/openapi.json` | no | The OpenAPI 3 description of this API |

### WebSocket `/ws/v1`

| Direction | Message | Login |
|---|---|---|
| client to device | `{"cmd":"state.get","id":1}`, `{"cmd":"settings.get","id":2}` | no |
| client to device | `{"cmd":"pump.set","id":3,"data":{"on":true}}` | no |
| client to device | `{"cmd":"settings.set","id":4,"data":{...}}` | yes (`/ws/v1?token=<token>`) |
| device to client | events `pump.state`, `tank.level`, `tank.xkc`, `tank.weather`, `tank.battery`, `settings.changed` | - |

Every command gets exactly one response with the same `id`: `{"id":3,"ok":true}` or `{"id":3,"ok":false,"err":"<CODE>"}`.

### Error codes
`BAD_REQUEST`, `UNKNOWN_COMMAND`, `UNKNOWN_FIELD`, `INVALID_VALUE`, `PUMP_COOLDOWN`, `PUMP_TOO_SOON`, `HIGH_LEVEL`, `PUMP_FAULT`,
`NOT_AVAILABLE`, `UNAUTHORIZED`, `TOO_MANY_ATTEMPTS`, `INTERNAL`.

## 6. Out of Scope (to review)

- ❌ HTTPS and certificates (the connection is plain HTTP; the device stays on a trusted network)
- ❌ Several users, roles or password recovery other than erasing the flash
- ❌ MQTT, cloud services, a phone app or push notifications
- ❌ Detecting that the battery is charging (a charger signal would be needed), or batteries of more than one cell (the type of the single cell is the setting `batteryType`, BR-025)
- ❌ Daylight saving time (the time zone is a fixed offset in whole hours)
- ❌ More than one tank or one pump per board
- ❌ Measuring the pump's current or detecting a dry-running pump from it
- ❌ Migrating settings saved by much older firmware versions (only `pumpAutomatic` becomes `pumpMode`)

## 7. Decision Log

### DEC-001: Ports and adapters, one HTTP server
**Date:** 11/28/2026
**Decision:** The rules live in `core/` with no hardware code; the hardware sits behind ports; REST and WebSocket share the ESP-IDF `esp_http_server` in one task
**Rationale:** The rules can be tested on a PC; the earlier async server corrupted the heap when connections closed (commit a07f6e4)

### DEC-002: Fail-safe pump
**Date:** 11/28/2026
**Decision:** The relay is off at boot; any fault, an unknown clock or a lost sensor node turns the pump off
**Rationale:** A pump left running is worse than a pump that is off

### DEC-003: PWM distance sensor
**Date:** 11/29/2026
**Decision:** The A02YYUW is used in pulse (trigger/echo) mode; UART mode stays implemented but untested on hardware
**Rationale:** The sealed module answered the trigger pulse instead of streaming; the UART attempt was reverted (commits fc931da, b23029a)

### DEC-004: XKC readings are confirmed
**Date:** 11/29/2026
**Decision:** A level sensor reading must hold for `xkcConfirmS` (default 5 s) before the pump reacts
**Rationale:** Splashes and brief glitches should not start or stop the pump (commit 610465c)

### DEC-005: Every part of a board is optional
**Date:** 11/30/2026
**Decision:** Profiles list the parts of a board with feature flags; the page shows only what exists
**Rationale:** One firmware serves boards with different parts (pump board, sensor node) (commit 27b66e4)

### DEC-006: A lost sensor node stops the pump
**Date:** 11/30/2026
**Decision:** If the node does not answer for `remoteTimeoutActiveS` (pump on) or `remoteTimeoutIdleS` (pump off), the pump is stopped and kept off, even in manual mode; the node's values stay on the page, dimmed
**Rationale:** The pump must not run on stale sensor data (commit 5afe1be)

### DEC-007: The tank is 100 % where the sensor can still read
**Date:** 11/30/2026
**Decision:** The sensor's limits are fixed in its adapter (3 cm to 450 cm); `distanceMarginCm` (default 2) replaces `maxLevelCm`
**Rationale:** A full tank must show 100 % even though the sensor cannot read the last 3 cm (commit 2cc109f)

### DEC-008: Pump modes
**Date:** 11/30/2026
**Decision:** `pumpMode` has four modes. In XKC and level the XKC sensors decide and the level is a backup; in Level the XKC sensors are ignored; every automatic start is gated by `pumpAtNight`; a missing level stops a running pump after `levelLostStopS` (60 s); a level condition must hold `levelConfirmS` (10 s)
**Rationale:** The owner wanted XKC-driven, level-driven and combined operation, with the XKC behaviour unchanged (commit e8ab225; replaces the earlier "the pump acts only on the XKC sensors", commit cf96fdd, 11/28/2026)

### DEC-009: The levels belong to the tank
**Date:** 11/30/2026
**Decision:** The levels (minimum, critical, stop percent) belong to the device that has the distance sensor, and a pump board uses those, not its own
**Rationale:** Two devices drew different marks for the same tank because each used its own settings (commit 0151b08). They first travelled with every level reading; see DEC-017

### DEC-010: One log
**Date:** 11/30/2026
**Decision:** The serial monitor and the web log show the same lines, including the libraries' and the ESP-IDF's, with `logRoutineRequests` and `logLibraryLines` as device settings
**Rationale:** What the owner sees on the page must match the serial monitor (commit d5635a9)

### DEC-011: Names instead of addresses
**Date:** 12/02/2026
**Decision:** Boards announce `<hostname>.local` with mDNS (by default `Pump` and `WaterTank`); the sensor node can be set by name
**Rationale:** No DNS server is needed and it works on phones and PCs (commit 5379865)

### DEC-012: Login without HTTPS
**Date:** 12/02/2026
**Decision:** Settings, log and firmware need a login (`admin` / `admin` until changed, optional change, salted hash); reads and the pump switch stay open; HTTPS is on hold
**Rationale:** A browser-trusted certificate on a LAN device needs a real domain or a private CA, and flash is nearly full; the device stays on a trusted network (commit 7e40343)

### DEC-013: Polling the sensor node
**Date:** 12/03/2026
**Decision:** `remotePollIdleS` (default 30) and `remotePollActiveS` (default 5), 1 to 120, set how often the node is asked while the pump is off and on; each stays below its own timeout (`remoteTimeoutIdleS` 40, `remoteTimeoutActiveS` 10)
**Rationale:** Once a second was needless traffic for slow-changing values (commit bfad26d)

### DEC-014: Battery
**Date:** 12/03/2026
**Decision:** A 1S Li-ion cell (other cell types were added later, DEC-027) measured on an ADC1 pin through a 2:1 divider, percent from a curve, shown on the node's own page, no charging detection, GPIO 2 on the SuperMini (moved to GPIO 1: see DEC-020) and GPIO 34 on the DevKit V1
**Rationale:** The simplest measurement that needs no extra chip; charging detection needs a wire from the charger (commit e99e2d9)

### DEC-015: Bounded answers
**Date:** 12/03/2026
**Decision:** JSON is built in one allocation of its exact size, the log answer is capped at about 6 KB and an out-of-memory error answers 503
**Rationale:** A device that has run for a while aborted with `std::bad_alloc` while building a large answer, although it had memory free (commits d5635a9, e99e2d9)

### DEC-016: Updates are tested and reversible
**Date:** 11/28/2026
**Decision:** An update switches the pump off for 5 minutes, is tested for about 2 minutes and rolls back by itself if it fails
**Rationale:** A bad firmware must not leave a tank without a working controller (commit 5c485c5)

### DEC-017: The tank's scale is in the settings, synced, not sent with every reading
**Date:** 12/03/2026
**Decision:** The level readings carry only `cm` and `distanceCm`. The scale and levels are settings of the device that has the sensor; a pump board reads the node's sensor settings at start, when the Settings page opens and when the node's `settingsRev` changes, keeps them in flash, and announces them with `remote.settings`. Settings a device does not own are read-only and show the owner's value, or are empty when nothing owns them
**Rationale:** Sending the same constants with every level update was waste; the revision number is one integer in a poll that already happens, so a change reaches the board within one poll without a second connection (flash is nearly full)

### DEC-018: Size and power on the battery node
**Date:** 12/03/2026
**Decision:** The page and the API description are embedded compressed; the SuperMini profile has the WiFi radio sleeping between beacons and the CPU at 80 MHz, builds without the node-polling code and logs library lines at info level; the pump boards keep the radio always listening; the router is pinged only while a page asks for the latency
**Rationale:** The sensor node runs on a battery and a solar panel, and the WiFi radio listening all the time was the largest consumer; flash was at 96 % (commit follows)

### DEC-019: XKC and level work together
**Date:** 12/03/2026
**Decision:** In `pumpMode` 3 the XKC sensors and the level both act: either one stops the pump, either one starts it by day, and at night both must agree (level at or below `criticalLevelCm` and the XKC low sensor dry). The heights of the XKC sensors, `xkcLowCm` and `xkcHighCm`, replace `minLevelCm` and `levelStopPercent` in this mode and are required to choose it; a device that saved mode 3 before they existed goes back to mode 1 at start
**Rationale:** The owner wanted the level and the XKC sensors to confirm each other instead of the level being only a backup (replaces the "level is a backup" part of DEC-008)

### DEC-020: Battery on GPIO 1 of the SuperMini
**Date:** 12/04/2026
**Decision:** The SuperMini measures its battery on GPIO 1, not GPIO 2. The pins 0, 1 and 10 are no longer kept for an RGB LED, which the board will not have
**Rationale:** GPIO 2 is a strapping pin, and with no battery connected the lower resistor of the divider holds it low, which can affect booting; GPIO 1 is an ADC1 pin with no boot function (replaces the pin in DEC-014)

### DEC-021: M12 connectors and one PCB design in two sizes
**Date:** 12/04/2026
**Decision:** Each sensor connects to the box through its own named panel-mount M12 A-coded 4-pin connector (3V3, GND, signals; 3 terminal positions for the XKC and the DHT, 4 for the radar), power through M8 2-pin or a barrel plug (both footprints, one soldered), the relay through an M8 3-pin, the RGB LED on a 4-position terminal, the battery on a 2-position terminal or a Micro JST 1.25 mm socket. Everything runs at 3.3 V: a TP4056, an MT3608 and a Mini560 plug into sockets on both boards and make the 3.3 V from the power input or the battery. One PCB design is made in two variants (SuperMini and ESP32-U), with the parts a profile does not need left unsoldered. The earlier RJ45 terminal link between two boards is dropped
**Rationale:** A sealed connector keeps the box rating and lets a sensor be swapped without opening it; a fixed pin to port map keeps the profiles simple (see the ExternalBox section of the README)

### DEC-022: The name is a stored text, used after a restart
**Date:** 12/04/2026
**Decision:** The profile's names are now `Pump` (pump board) and `WaterTank` (sensor node); the owner can choose another name in Settings > Network. It is not one of the numeric settings (it is text, like the WiFi and the sensor node address): it has its own endpoint, `PUT /api/v1/hostname`, and is kept in flash under `net.host`. It takes effect at the next restart, because the name is announced when WiFi starts
**Rationale:** Two devices of the same kind need different names, and a restart is acceptable; changing the name while running would mean restarting the mDNS responder under a client

### DEC-023: Smoothstep for the rest
**Date:** 12/04/2026
**Decision:** The rest after a run is `cooldown × x²(3 − 2x)` (smoothstep), fixed, with no setting for its shape; every stop earns one, and the unpaid rest of an earlier run is not carried over to the next
**Rationale:** A pump that ran 99 % of the maximum used to be free to run the maximum again; a smooth curve is gentle for short runs and steepest around half the maximum

### DEC-025: The pump is tested by the water it moves
**Date:** 12/06/2026
**Decision:** After every start the next `pumpProveReadings` level readings are looked at; the number of readings is the only setting (no time limit: the radar's own pace is the clock), one higher reading passes, and failures in a row go 1 minute rest, the whole cooldown, then a latched fault `pumpDry` kept in flash and cleared only by a person with the login. A test that cannot be made (no level) is skipped; both automatic and manual starts are tested
**Rationale:** A pump that runs dry, against a closed valve or from an empty source, can destroy itself; the radar already shows within seconds whether the tank rises. The owner chose the 60 s / whole cooldown / latch sequence and that a person has to look at the pump

### DEC-026: LED brightness is a straight percentage and follows the pump's night hours
**Date:** 12/06/2026
**Decision:** Two settings (`ledDayPercent`, `ledNightPercent`), no separate night hours for the LED and no gamma curve: the PWM level is scaled linearly. A fault in red keeps the day brightness (full when that is 0)
**Rationale:** The hardware already dims the three colours with 8-bit PWM, so brightness needs no new hardware. One set of night hours is easier to understand; a fault must not disappear because a night setting is low

### DEC-027: Battery curves are six voltages at fixed percents
**Date:** 12/15/2026
**Decision:** Every battery type is six voltages at 100, 75, 50, 25, 5 and 0 %, with straight lines between them; LiPo and LiFePO4 are built in and Custom is six settings. The LiFePO4 values are typical resting voltages, not measured on the owner's cell. The number of ADC samples became the setting `batterySamples`. The REST body and WebSocket message limits grew to 1536 bytes and a settings command to 64 values for the larger settings list
**Rationale:** One shape for all types keeps the code and the page simple; a cell with a very flat curve (LiFePO4) only needs different numbers. A free list of points (voltage and percent) would need twice the settings
