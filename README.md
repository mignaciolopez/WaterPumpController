# WaterPumpController

Firmware for **ESP32** boards that keep a water tank filled. One kind of board switches the pump through a relay; another kind
is a **sensor node** next to the tank that measures the water level, the weather and the level switches. Both serve a web
page, a **REST API** and a **WebSocket** over WiFi, and update themselves over WiFi.

> **Safety.** This controls a pump, possibly on mains voltage. Have the mains side wired by a qualified person,
> and do not rely on this firmware as your only protection against overflow or a dry-running pump. See
> [Safety and security](#safety-and-security).

## Contents

- [What it does](#what-it-does)
- [The devices](#the-devices)
- [Idle and active pace](#idle-and-active-pace)
- [How the pump is controlled](#how-the-pump-is-controlled)
- [The sensor node](#the-sensor-node)
- [The battery](#the-battery)
- [Hardware](#hardware)
  - [Tested parts](#tested-parts)
  - [Pictures](#pictures)
  - [Wiring](#wiring)
  - [ExternalBox](#externalbox)
  - [The boards (KiCad)](#the-boards-kicad)
  - [Status LED](#status-led)
- [Getting started](#getting-started)
- [Using it](#using-it)
  - [The web page](#the-web-page)
  - [REST API](#rest-api)
  - [WebSocket](#websocket)
  - [Settings](#settings)
  - [What the serial console shows](#what-the-serial-console-shows)
- [Updating the firmware](#updating-the-firmware)
- [Troubleshooting](#troubleshooting)
- [Safety and security](#safety-and-security)
- [Development](#development)
- [Limitations](#limitations)
- [More documentation](#more-documentation)

## What it does

- **Controls a pump** from the two XKC_Y23 level switches, from the water level, or from both, or only by hand (setting
  `pumpMode`), with night hours, confirmation times and the pump's own safety limits.
- **Measures the water level** with an A02YYUW ultrasonic sensor (median-filtered) and shows it as a percentage of the full tank,
  with marks for the start and stop levels. It also reports air temperature and humidity (DHT11/DHT22) and, on a device that has
  one, the **battery** charge.
- **Splits the work between two boards:** a *sensor node* with the sensors, and a *pump board* with the relay that takes the node's
  readings over WiFi. A board with everything on it also works.
- **Serves a web page** (Status, Settings, Guide, Log, Firmware) in English and Spanish, a **REST API** and a **WebSocket** with live
  events. Reading and switching the pump need no login; changing settings, reading the log and updating need one.
- **Updates over WiFi** with a test period and an automatic return to the previous firmware if the new one fails.
- **Stores** its settings and the pump state in flash, so the cooldown survives a reboot.
- **Watches the network:** it pings the router, reconnects WiFi and restarts the board as a last resort. The pump logic does not
  depend on the network, except that the time limits need the clock.
- **Answers to a name** (`Pump.local`, `WaterTank.local`, ...) with mDNS, so the address does not have to be remembered. The name can be changed in Settings > Network.

### Overview

The Status page of each board, as served by the device itself. Left: the pump board, with the tank (its marks and the two XKC sensors), the
pump and its last run and rest. Right: the sensor node, with the weather and the battery.

| Pump board | Sensor node |
| --- | --- |
| <img src="docs/screenshot-pump-board.png" alt="Status page of the pump board" width="480"> | <img src="docs/screenshot-sensor-node.png" alt="Status page of the sensor node" width="480"> |

## The devices

Each PlatformIO environment builds one **profile** (`src/app/profiles/`): which parts a board has, on which pins, and its name.

| Environment | Role | Name | What it has |
|---|---|---|---|
| `esp32u-devkit` | Pump board | `Pump.local` | Relay (GPIO 25), status LED (32 / 33 / 22). Takes the sensors from the node |
| `esp32-c3-supermini` | Sensor node | `WaterTank.local` | XKC_Y23 low / high (GPIO 3 / 4), A02YYUW (trigger 6, echo 7), DHT11 (GPIO 5), battery on GPIO 1 (divider ratio 2). No relay |

Every part is optional in a profile: a pin of `kNoPin` (or a sensor type of `None`) means the board does not have it, and everything
that depends on it is left out (see [Profiles](#profiles-choosing-what-a-board-has)). `GET /api/v1/info` carries a `features`
object, so the web page shows only what exists.

## Idle and active pace

Reading sensors and asking the sensor node cost power and WiFi traffic, so they go slower while the pump is off and faster while it is on.
Each has an idle and an active setting (`radarDelayIdleS` / `radarDelayActiveS` for the distance sensor, `xkcReadIdleS` / `xkcReadActiveS`
for the XKC sensors, `remotePollIdleS` / `remotePollActiveS` for the questions to the node):

- A device follows its own pump: active while it is on, idle while it is off.
- A pump board tells the sensor node in every request (`GET /api/v1/state?active=<seconds>`); the node then reads its sensors at the active
  pace for that long, and goes back to idle by itself when the requests stop. When the pump goes on or off the board asks the node at once,
  and sends `active=0` when the pump goes off, so the node returns to idle right away. The node is active if any pump board asks.
- The sensor node counts as lost after `remoteTimeoutIdleS` (pump off) or `remoteTimeoutActiveS` (pump on). The short one applies only
  once an answer has arrived since the pump went on, so a start never counts the idle gap against the node.
- A slower pace delays a reaction by up to that long: an XKC change is seen within `xkcReadIdleS`, and the level within `radarDelayIdleS`.

## How the pump is controlled

The setting **`pumpMode`** (also a selector in Settings > Pump) says who starts and stops the pump:

| Mode | Starts | Stops |
|---|---|---|
| 0 Manual | only by hand | the XKC high sensor, the time limits |
| 1 XKC | the low sensor stops seeing water | the high sensor sees water |
| 2 Level | the level is at or below `minLevelCm` (at night, `criticalLevelCm`) | the level is at or above `levelStopPercent` of the full tank; the XKC sensors are ignored |
| 3 XKC and level | either one: the XKC low sensor stops seeing water, or the level is at or below `xkcLowCm`. At night, both: the level at or below `criticalLevelCm` and the low sensor dry | either one: the XKC high sensor sees water, or the level is at or above `xkcHighCm` |

- **XKC and level needs the heights of the XKC sensors:** `xkcLowCm` and `xkcHighCm` (cm from the bottom of the tank to each sensor, low below high)
  must be set before the mode can be chosen. They replace `minLevelCm` and `levelStopPercent` in this mode. While the XKC sensors are
  unavailable (node lost, not confirmed yet) the level works alone with the same heights (at night, `criticalLevelCm`).
- **Confirmation:** an XKC reading must hold for `xkcConfirmS` seconds, and in the level modes the level must stay past the start or
  stop level for `levelConfirmS` seconds, before the pump acts. A shorter glitch does nothing.
- **Night:** between `nightStartHour` and `nightEndHour` (local time, `utcOffsetHours`), **every automatic start** needs
  `pumpAtNight = 1`. By hand the pump can always be started. In the level modes the start level at night is `criticalLevelCm`
  instead of `minLevelCm`.
- **Level modes need a level:** a level missing for more than `levelLostStopS` seconds (the distance sensor or the node does not
  answer) stops a running pump. A pump board without a distance sensor takes the level from the sensor node.
- **Safety limits, in every mode:**

| Situation | What happens |
|---|---|
| Pump has run `pumpMaxTimeOnM` minutes (default 20) | Forced stop, then **cooldown** for `pumpCooldownTimeM` minutes (default 60): no start until it ends. Also in manual mode |
| Any stop of the pump (level reached, manual, forced) | A **rest** that depends on how long it ran: 0 for no run, `pumpCooldownTimeM` for a run of `pumpMaxTimeOnM`, and a smooth curve in between (half the maximum run rests half the time; a quarter rests only about 16 %). It starts again only when the rest is over. The Status page shows the last run, the last rest and the time left |
| Stop requested within `pumpHoldS` (10 s) of starting | Refused (`PUMP_TOO_SOON`) so the pump does not cycle. Safety stops are never delayed |
| Start requested within `pumpHoldS` (10 s) of stopping | Refused (`PUMP_TOO_SOON`) |
| The high sensor sees water | Start refused (`HIGH_LEVEL`) and a running pump stops |
| High sensor wet while the low one is dry | **Fault `sensorInconsistent`**: pump off. Usually the two sensors are swapped or one is broken. Clears by itself when the readings make sense |
| The pump starts and, in the next `pumpProveReadings` level readings (3), none is higher than the level before the start (needs a level: the radar, or the sensor node's) | The pump is **stopped**: the 1st failure in a row rests 60 s and the pump tries again, the 2nd rests the whole `pumpCooldownTimeM` and tries again, the 3rd is the **fault `pumpDry`** (red steady, a start is refused). It stays, even after a restart, until a logged-in person presses *Clear the fault* (`POST /api/v1/pump/clear`). A reading that is higher resets the count. 0 turns the test off |
| Water level mode (2) and no level for `levelLostStopS` seconds (60 by default) | **Fault `noLevel`**: pump off, a start is refused. Clears by itself when the level is back. In XKC and level mode there is no fault (the XKC sensors still work), only the green and red light |
| Clock not synced yet (first ~30 s after boot) | **Fault `noTime`**: pump off. Clears by itself when the time arrives |
| The sensor node does not answer for `remoteTimeoutActiveS` (pump on) or `remoteTimeoutIdleS` (pump off) seconds | Pump **stopped and kept off**, even in manual mode, until it answers again |
| A firmware update is being installed | Pump switched off and locked out for 5 minutes (counts as a cooldown) |
| Restart | The relay is off first thing at boot; the pump counts as stopped, so the restart delay and any cooldown still apply |

`pumpMaxTimeOnM` and `pumpCooldownTimeM` have a minimum of 1, so the cooldown cannot be switched off.

### The level scale

The level is `heightCm - (distance + filteredDistanceOffsetCm)`, clamped. The tank is **100 % full at the closest the sensor can
read plus `distanceMarginCm`**: 100 % is `heightCm - 3 - distanceMarginCm` for the A02YYUW (it cannot read closer than 3 cm or farther
than 450 cm). The page shows the level as a percentage of that, with marks for the critical, minimum and stop levels.

The level readings carry only the reading (`cm`, `distanceCm`): the tank's scale is **not sent with every reading**. It is in the
settings of the device that has the distance sensor (`heightCm`, `distanceMarginCm`, `minLevelCm`, `criticalLevelCm`,
`levelStopPercent`), and the sensor's range comes with the state (`sensor`). A client reads the settings when it starts and when the
Settings page opens. A pump board that takes its level from a sensor node gets those values from the node (see
[The sensor node](#the-sensor-node)) and uses them, for the marks and for the level modes.

When the sensor measures a distance larger than `heightCm` (compared in whole centimetres), `heightCm` does not fit the tank: the
level shows 0 % and the page warns. A level above `heightCm` is allowed, with that warning.

### Blind zone

The A02YYUW cannot measure closer than 3 cm: it just gives no echo. So the firmware watches the readings **before** that happens. A
reading within 2 cm of the limit (5 cm or less) is kept as a normal measurement, and if the sensor then goes silent, the water is
taken to be inside the blind zone: the distance is reported as 3 cm (a full tank) and stays so while the silence lasts. This is
believed only while the **low** XKC sensor sees water; if that one is dry, silence is a failure and the level is unknown. If the
board restarts while the water is already in the blind zone there is no earlier reading, so silence while the **high** XKC sensor
sees water is also read as "blind zone". Silence after an ordinary reading (say 90 cm) is always a failure. If the distance sensor
fails, the level becomes unknown (`null`); in the XKC mode the pump keeps working from the XKC sensors.

## The sensor node

A board whose profile has `remoteSensors` (the pump boards do) can take the **water level, the weather and the XKC states** from
another device, the *sensor node*. In **Settings > Sensors > Sensor node** enter the node's IPv4 address or its name
(`WaterTank.local`) and press Save. The address is kept in flash.

- The board asks the node's `GET /api/v1/state` every `remotePollIdleS` seconds while the pump is off (default 30) and every `remotePollActiveS` while it is on (default 5). The level, weather and XKC cards appear on
  its Status page as soon as the node has answered and behave like local ones: when a value is unknown they keep the last one, dimmed,
  with a spinner.
- The XKC states are the node's *confirmed* ones (the node applies `xkcConfirmS` itself), and the pump follows them in automatic mode.
- **If the node stops answering** for longer than `remoteTimeoutActiveS` while the pump is on (10 s by default; above `remotePollActiveS`), or `remoteTimeoutIdleS` while it is off (40 s;
  above `remotePollIdleS`), the pump is
  **stopped and kept off**, even in manual mode, and runs again by itself once the node answers. With an address set the pump needs the
  node's sensors: it cannot be started by hand while they are unknown. Clear the address to use the pump by hand alone.
- Polling pauses while the board installs a firmware.
- Each device keeps **its own settings**. The sensors' settings (`heightCm`, `minLevelCm`, `criticalLevelCm`, `levelStopPercent`,
  `distanceMarginCm`, `filteredDistanceOffsetCm`, `radarDelayIdleS`, `radarDelayActiveS`, `medianWindow`, `weatherDelayS`, `xkcConfirmS`, `xkcReadIdleS`,
  `xkcReadActiveS`) belong to the node and
  are changed there. On the board they are greyed out, **show the node's real values** (the page links to the node) and are read-only.
  A setting that nothing owns (the pump settings on the node, the battery settings on a board without a battery) is greyed out and
  empty. Settings that do not apply to a device are greyed out, never hidden.
- **How the board gets the node's settings:** it reads them from the node's `GET /api/v1/settings` (a) when it starts and until a read
  succeeds, (b) when the Settings page opens (`GET /api/v1/remote/settings?refresh=1`), and (c) when the node says they changed: the
  node's state carries `settingsRev`, a number that changes whenever the node's settings change, and the board reads them again when it
  sees a new one (within one poll). The board keeps the last copy **in flash**, so after a restart it uses it (as old) until
  the node answers; the level modes use that copy. Each new copy is announced to the pages connected to the board as the event
  `remote.settings`.
- A sensor a board has itself is never replaced by the node's.

## The battery

A device whose profile has a battery pin (`batteryPin`, with `batteryDividerRatio`) measures a **1S cell** (LiPo / Li-ion, LiFePO4 or a custom curve: Settings > Battery > *Battery type*) on an ADC1 pin
through a voltage divider. It shows a **Battery** card on its Status page (percent, voltage and a bar from red to yellow to green) and a
**Battery** tab in Settings. The SuperMini sensor node (GPIO 1) has it; the other profiles do not.

- **Circuit:** battery + - R1 - **pin** - R2 - GND, with a 100 nF capacitor from the pin to GND and the battery's negative on the board's
  GND. Two equal 100 kOhm resistors give a ratio of 2 (`batteryDividerRatio`): the pin sees at most 2.1 V at 4.2 V. Use an ADC1 pin (the
  second ADC does not work with WiFi on). Take the voltage at the battery's terminals, never at a charger's 5 V input. On the SuperMini
  the pin is GPIO 1: not a strapping pin, so a missing battery (the pin reads about 0 V) cannot affect booting. GPIO 2 would, which is why it
  is not used.
- **Measurement:** every `batteryReadS` seconds the average of `batterySamples` ADC samples (16 by default) times the divider ratio, plus `batteryCalibrationMv` (to make
  it match a multimeter; a fixed offset, not a ratio).
- **Percent:** from the curve of the *Battery type* (setting `batteryType`), straight lines between its points: **LiPo / Li-ion** 4.20 V = 100 %, 3.95 = 75, 3.80 = 50,
  3.70 = 25, 3.50 = 5, 3.30 = 0; **LiFePO4** 3.60 V = 100 %, 3.33 = 75, 3.30 = 50, 3.25 = 25, 3.10 = 5, 2.80 = 0 (typical resting values: the curve is very flat, so the
  percent is rough); **Custom**: the six voltages `batteryCustomMv100` ... `batteryCustomMv0` of the settings (they must go down), shown in the page only when the type is
  Custom. It is the charge of a resting cell: while charging the reading is higher than the real charge, and charging itself is not
  detected.
- **Status:** `ok`, `low` (at or below `batteryLowPercent`), `critical` (at or below `batteryCriticalPercent`), `none` (below 2 V or above 4.8 V: no
  battery connected; a pin left floating reads high) or `unknown` (no reading yet). The state carries it in a `battery` block and the `tank.battery` event.

## Hardware

- **Pump board:** an ESP32 development board (tested: the ESP-32U DevKit, `esp32dev`) and a **relay module** driving the pump (the
  firmware drives it **active HIGH**: GPIO high = pump on).
- **Sensor node:** an ESP32 (tested: the ESP32-C3 SuperMini, HW-466AB) with **two XKC_Y23 contactless level sensors** (low and high),
  **one A02YYUW ultrasonic distance sensor** and optionally **a DHT11 (or DHT22)**.
- Optional: an RGB status LED on the pump board, a battery with a voltage divider.
- A 2.4 GHz WiFi network and internet access for the time (NTP).

### Tested parts

| Part | Role | Status |
|---|---|---|
| ESP-32U DevKit (`esp32u-devkit`) | Pump board | Tested |
| ESP32-C3 SuperMini (`esp32-c3-supermini`) | Sensor node | In use |
| XKC_Y23 (contactless liquid level) x2 | Low and high level | Tested |
| A02YYUW ultrasonic, pulse (trigger/echo) mode | Water level by distance | Tested (default in the profiles) |
| A02YYUW ultrasonic, UART mode | Same, over a serial port | Implemented, frame parser unit tested, **not tested on hardware** |
| DHT11 temperature/humidity (DHT22 also supported) | Air temperature and humidity | In use on the sensor node |
| Battery divider on an ADC pin | Battery voltage | Tested |

### Pictures

The photos in `Pictures/` are the reference for the real parts (pin labels, wiring, sizes). What each one shows:

| File | What it shows | What it settles |
|---|---|---|
| `ESP32 U.jpg` | The ESP-32U DevKit from above, USB at the bottom, the printed pin names of both header rows | Pin order (left, top to bottom: 3V3 EN VP VN 34 35 32 33 25 26 27 14 12 GND 13 D2 D3 CMD 5V; right: GND 23 22 TX RX 21 GND 19 18 5 17 16 4 0 2 15 D1 D0 CLK). About 49 x 30 mm. The profile and the placement drawing follow it |
| `Relay 3.3 on High.jpg` | A BESTEP JQC3F-03VDC-C relay module: 3 V coil, optocouplers, a trigger jumper, the 3-position signal terminal on the right with purple, white and brown wires, the mains terminals on the left | It works at 3.3 V; the jumper is on **High** (the firmware needs active HIGH). The labels of the three signal screws are not readable in the photo |
| `TP4056.jpg` | The USB-C TP4056 charger: B+, B-, OUT+ and OUT- pads on the end opposite the USB-C, the + and - pads (IN) beside it | The pad order of the charger socket |
| `MT3608.jpg` | The step-up module with VOUT+ and VOUT- on one end and VIN+ and VIN- on the other, and its trim pot | The pad order of the step-up socket (about 32 x 12 mm, estimated) |
| `Mini560 Front.jpg` | The step-down module from the components side, with a tape measure; the + marks of the two pad pairs | The orientation of the pads from the top side |
| `Mini560 Back.jpg` | The same module from the back: OUT+, OUT-, IN+, IN-, an arrow from IN to OUT, and EN | Which pad is which: with this side up, IN+ top right, IN- bottom right, OUT+ top left, OUT- bottom left |
| `XKC-Y23.jpg` | The XKC-Y23 sensor, with OUT printed on its body | The sensor and its marking |
| `XKC-Y23 Cable and connector.jpg` | The XKC-Y23 with its three-wire cable (brown, green, yellow) ending in a 3-pin white connector, with Dupont adapters | Three terminal positions for an XKC. The photo does not say which wire is which |
| `A02YYUW_PWM.jpg` | The sealed A02YYUW ultrasonic sensor, two transducers and two mounting tabs | The sensor in pulse (PWM) mode |
| `A02YYUW_PWM Cable and Connector.jpg` | The A02YYUW with its cable ending in a 4-pin white connector, with four Dupont leads | Four terminal positions for the radar. The photo does not say which wire is which |
| `DHT11.jpg` | A DHT11 on its small board with three pins, on a breadboard | Three terminal positions for the DHT |

The photos used to have camera names (`IMG_20261129_...`); the files were renamed. The same photos are in the git history under the old names.

### Wiring

Pins come from the profiles in `src/app/profiles/`.

Diagrams (drawn from the profiles by `tools/wiring_svg.py`): the pump board ([wiring-esp32u.svg](docs/wiring-esp32u.svg)) and the
sensor node ([wiring-c3-supermini.svg](docs/wiring-c3-supermini.svg)).

![Pump board wiring](docs/wiring-esp32u.svg)

![Sensor node wiring](docs/wiring-c3-supermini.svg)

**Pump board** (`Esp32UDevKit.h`):

| Function | GPIO | Connects to | Notes |
|---|---|---|---|
| Pump relay | **25** | Relay module input | Active HIGH. Off at boot |
| Status LED **red** | **32** | LED red leg, through **150 Ohm** | Common cathode: the LED's long leg to GND |
| Status LED **green** | **33** | LED green leg, through **100 Ohm** | |
| Status LED **blue** | **22** | LED blue leg, through **100 Ohm** | |

**Sensor node** (`Esp32C3SuperMini.h`):

| Function | GPIO | Notes |
|---|---|---|
| XKC_Y23 low / high | 3 / 4 | Input with pull-up; the firmware reads **LOW = water detected** |
| A02YYUW trigger (ESP TX) / echo (ESP RX) | 6 / 7 | Pulse mode |
| DHT11 data | 5 | The module needs a pull-up on the data line (most breakout boards have one; a bare sensor needs about 4.7-10 kOhm to 3.3 V) |
| Battery | 1 | ADC1, not a strapping pin (see [The battery](#the-battery)) |

Avoid GPIO 8 and 9 (strapping; 9 is the BOOT button, 8 the on-board LED) and 18 and 19 (USB). The console is the USB serial port. To
flash it the first time, hold BOOT while plugging in the USB cable.

**Distance sensor mode (PWM or UART).** The A02YYUW is wired the same way in both modes (its TX to the ESP's RX pin, its RX to the ESP's
TX pin). The mode is fixed inside the module (a resistor on its board). UART was tried on the sealed unit and it answers the trigger
pulse instead, so the profiles use `A02YYUW_PWM`; set `A02YYUW_UART` (and `distanceSerial`, 1 or 2) to try a module that streams. In
UART mode the sensor sends a frame (`0xFF`, high, low, checksum; millimetres) about ten times a second at 9600 baud 8N1. Every 10
seconds the log shows how many bytes and frames arrived. If bytes arrive but no frame is valid, or nothing arrives, set `A02YYUW_PWM`
back.

**In a sealed box (M12 ports).** Each sensor plugs into its own panel-mount **M12, A-coded, 4-pin** connector, named by the sensor
(see [ExternalBox](#externalbox)). Pins: 1 **3V3**, 2 **GND**, then the signals. The XKC_Y23 and the DHT11 / DHT22 use three (OUT or DATA on
pin 3); the A02YYUW uses four (pin 3 TRIG/RX, pin 4 ECHO/TX, named as the sensor's own wires). Everything runs at **3.3 V**: never 5 V on a
sensor port. Power comes in through an M8 2-pin connector or a barrel plug, and the relay lead uses an M8 3-pin.

**Placement and signals:**

- **Low sensor:** at the water level where the pump should **start**. **High sensor:** where it should **stop**. The low sensor must
  always be at or below the high one. If they are swapped the pump reports a `sensorInconsistent` fault and stays off.
- **Distance sensor:** on top of the tank, looking down at the water.
- **Signal levels:** ESP32 GPIOs are **3.3 V** and are not 5 V tolerant. Check what voltage each module powers on and outputs, and use
  a level shifter or divider where needed. **VIN** on a DevKit is the 5 V pin; **3V3** is the regulator's output, never feed 5 V to it.
- **XKC_Y23 polarity:** variants differ. This firmware expects the output to go **LOW when it detects water**. If yours is the opposite,
  the change belongs in `src/adapters/sensors/XKC_Y23.cpp`.
- **Relay:** the module must switch on when the GPIO is **HIGH**. If yours is active LOW, change `src/adapters/actuators/RelaySwitch.cpp`.

### ExternalBox

- Use an IP65-67 enclosure in ABS or polycarbonate with a gasketed lid. Don't use metal, because it blocks WiFi. The antenna stays inside.
- Fit a breather vent (an M12 Gore-type membrane plug). It lets pressure and condensation out while keeping water out. This matters on the battery and solar node, which heats and cools every day.
- Put all connectors on the bottom face, so water runs away from the seals. Add a drip loop to every cable.

**On the PCB: pluggable green screw terminals, 5.08 mm pitch.** Every wire of every port ends in a pluggable terminal block: a **header**
soldered on the PCB and a **plug** with the screws that carries the wires (the plug can be pulled out without unscrewing anything). The
panel-mount M12 and M8 connectors are bought with **flying leads** (a pigtail), and the leads screw into the plugs; no cable leaves the box
except through a sealed connector. Blocks of 2, 3 or 4 positions sit side by side at the same pitch.

Placement drawings (made by `tools/pcb_layout_svg.py`; module and part sizes are approximate, nothing is routed yet):
[sensor node, SuperMini variant](docs/pcb-c3-supermini.svg) and [pump board, ESP32-U variant](docs/pcb-esp32u.svg).

![Sensor node board, SuperMini variant](docs/pcb-c3-supermini.svg)

![Pump board, ESP32-U variant](docs/pcb-esp32u.svg)

**The ports, named by the sensor.** One PCB design in two sizes, one per module. Both have the same ports; the pins follow the profiles:

| Port | Terminal positions | SuperMini | ESP32-U |
|---|---|---|---|
| XKC low | 3: 3V3, GND, OUT | GPIO 3 | GPIO 26 |
| XKC high | 3: 3V3, GND, OUT | GPIO 4 | GPIO 27 |
| Radar (A02YYUW) | 4: 3V3, GND, TRIG/RX, ECHO/TX (the sensor's RX and TX) | TRIG/RX GPIO 6 (ESP TX), ECHO/TX GPIO 7 (ESP RX) | TRIG/RX GPIO 18 (ESP TX), ECHO/TX GPIO 19 (ESP RX) |
| DHT11 / DHT22 | 3: 3V3, GND, DATA | GPIO 5 | GPIO 21 |
| Relay (M8 3-pin) | 3: 3V3, GND, signal | none | GPIO 25 |
| RGB status LED | 4: R, G, B, common (GND) | none | R GPIO 32, G GPIO 33, B GPIO 22 |
| Battery (ADC1) | 2, plus a Micro JST 1.25 mm 2-pin socket (use one) | GPIO 1 | GPIO 34 (input only) |
| Power in | 2 (M8) or a barrel jack (solder one): 5 V into the TP4056 | yes | yes |

- **DHT22:** it needs one data pin, like the DHT11 (the firmware already supports both with `WeatherSensorType`), so no extra GPIO and no
  profile change are needed: the DHT port is a 3-position terminal.
- **The pins are the ones of today's profiles:** nothing changes in the code. The LED has its own terminal and its resistors (150 and two 100 ohm) on the board.
- **Avoided:** the strapping pins (SuperMini 2, 8, 9; ESP32 0, 2, 12, 15), the USB lines (SuperMini 18, 19), the flash pins (ESP32 6 to 11) and,
  for the battery, ADC2 (it does not work with WiFi). SuperMini GPIO 5 is on ADC2, which is fine for a digital sensor.
- **The power chain, on both boards, in sockets (female headers) inside the board so nothing hangs off it:** a **TP4056** charger module, an
  **MT3608** step-up (set to 5 V) and a **Mini560** step-down (5 V in, 3.3 V out). 5 V comes in through the Power in terminal (or the
  TP4056's own USB) to the TP4056 input pads; the battery is on its B+ and B- pads; its OUT pads feed the MT3608, which feeds the Mini560, and
  the Mini560's 3.3 V output feeds every circuit. Two capacitors (100 uF and 100 nF) sit on the 3.3 V rail. A profile that needs no part of
  the chain leaves that module out.
- **The modules, read from the photos in [Pictures](#pictures):** the **TP4056** is the USB-C version, about 26 x 17 mm: IN+ and IN- at the
  USB end, and OUT+, B+, B- and OUT- on the other end. The **MT3608** is about 32 x 12 mm: VOUT+ and VOUT- on one end, VIN+ and VIN- on the
  other (turned so VIN is on the left, VIN- above VIN+). The **Mini560** is about 17 x 10 mm: its back says IN+ and IN- on one end and OUT+ and
  OUT- on the other (the arrow points from IN to OUT); with its components up and IN on the left, IN+ is above IN- and OUT+ above OUT-.
  The sizes of the MT3608 and the Mini560 are estimated from the size of the parts on them (the tape in the photos is not in the same plane):
  measure them with a caliper before drawing the copper. The pads are not on a 2.54 mm grid, so each module gets pin headers on its pads and
  the board has one socket per pad at that position.
- **3.3 V:** the ESP, the sensors and the relay run at 3.3 V (the relay module must be one that switches with a 3.3 V supply and signal).
- **Battery:** the screw terminal and a Micro JST 1.25 mm 2-pin socket are in parallel on the board: connect only one battery.
- Mains never goes on the PCB: the relay is a module outside the box.

### The boards (KiCad)

The two boards are drawn and routed in KiCad (`pcb/`, generated by `tools/pcb_kicad.py`): the sensor node on a 94 x 88 mm board and the
pump board on a 102 x 100 mm one. Both pass the KiCad design-rule check, and the Gerber files for PCBWay are in the zips. Nothing has been
ordered or tested with real modules: read the checklist in [pcb/README.md](pcb/README.md) first.

![Sensor node board, top](docs/pcb-c3-supermini-top.png)

![Pump board, top](docs/pcb-esp32u-top.png)

### Status LED

| Pattern | Meaning |
|---|---|
| **Red, steady** | A fault: the level sensors disagree (`sensorInconsistent`), the Water level mode has no level (`noLevel`), the water did not rise three times in a row after a start (`pumpDry`), storage / memory failed, or the **sensor node is lost** (no answer for longer than the node timeout (`remoteTimeoutIdleS` or `remoteTimeoutActiveS`)) |
| **Yellow, blinking fast** (4 per second) | A firmware file is being uploaded |
| **Yellow, blinking** (1 per second) | The firmware is installed and the device is restarting into it |
| **Yellow, breathing** (slow fade in and out) | The new firmware is being tested |
| **Yellow, steady** | Not ready: starting, no WiFi, or the clock is not set yet |
| **Green and red, breathing fast** | A sensor has no data: the weather or an XKC sensor has no valid reading, the **sensor node** has not given a value yet (at once), or the water level has been missing for `levelLostStopS` seconds (in the Water level mode that is the red fault) |
| **Green and blue, breathing** | All fine and the **pump is running**: the light fades slowly from green to blue and back |
| **Green, steady** | All fine |

Higher rows win. Missing sensor data is not reported during the startup grace period (30 s plus the time the first readings take), and
not while the LED is yellow because there is no WiFi. A device without a weather sensor never shows the weather fault. The three
colours are dimmed with PWM so they can be mixed and faded: yellow is full red plus some green (`ledYellowGreen` in the profile, 0 to
255; lower it if the yellow looks green) and the pump's breathing is a cross-fade from green to blue. The resistors differ per colour
because the LED chips differ (red drops about 2 V, green and blue about 3 V): keep every channel under about 10 mA. For a common-anode
LED set `ledCommonAnode` to `true`; to leave the LED out set the three pins to `kNoPin`. The Guide tab of the web page shows this table.

**Brightness:** the settings `ledDayPercent` (100 by default) and `ledNightPercent` (20) set how bright everything is, by day and during the pump's night hours (`nightStartHour` to `nightEndHour`, local time; while the clock is not set it counts as day). They are two sliders in Settings > **RGB**, a tab that appears only on a device with the LED. The red of a **fault** is never dimmed by the night: it is shown at the day brightness, and at full brightness when the day brightness is 0 (so a problem is never hidden). The brightness is a straight scale of the PWM level: 50 % is half of the duty.

### Power use

Each profile says how the board uses power: `wifiModemSleep` (the WiFi radio sleeps between the router's beacons, about 100 ms, instead
of listening all the time: far less current, and a request can wait up to a beacon for its answer) and `cpuMhz` (the CPU speed the device
starts with, 0 = the core's default). The setting `cpuMhz` (Settings > General) overrides the profile's speed **at the next restart**
(0 = the profile's; 80, 160 or 240; the ESP32-C3 has 80 and 160 only, and logs a warning if asked for more). The SuperMini sensor node, which runs on a battery and a solar panel, has the radio sleeping and the CPU at 80 MHz; the
mains-powered pump boards keep the radio always listening, which answers fastest. The SuperMini build also uses info-level library
logging (`CORE_DEBUG_LEVEL=3`) and leaves out the code that polls a sensor node (`WPC_NO_REMOTE_CLIENT`). The router is pinged for the
latency shown on the page only while a page is asking for it. What the sensors themselves draw (the A02YYUW and the XKC sensors are on all
the time) is not reduced by the firmware.

## Getting started

### 1. Requirements

- [PlatformIO](https://platformio.org/) (CLI or the VS Code / CLion plugin).
- A USB cable to the board (a bad cable causes brownouts and failed updates).
- Optional, for the unit tests on your PC: a C++ compiler on the PATH. On Windows, `winget install BrechtSanders.WinLibs.POSIX.UCRT`
  works.

### 2. WiFi credentials

Copy the template and fill it in. The real file is git-ignored.

```
copy include\secrets.h.template include\secrets.h      (Windows)
cp include/secrets.h.template include/secrets.h        (Linux / macOS)
```

```cpp
#define WIFI_SSID "your_wifi_ssid_here"
#define WIFI_PASS "your_wifi_password_here"
```

### 3. Build and upload

```
pio run -e esp32u-devkit -t upload          # or esp32-c3-supermini
pio device monitor                          # 115200 baud, to watch the log
```

`platformio.ini` can fix the serial port of an environment (`upload_port`, `monitor_port`) so the right board is used for the profile
you are on.

### 4. First boot

- The relay is switched off, the sensors are read and WiFi connects (a few seconds; an `AUTH_EXPIRE` line during the first reconnects
  is normal).
- The pump stays in a `noTime` fault for about 30 seconds until the clock is synchronized. Then you see `Fault cleared`.
- The board's IP address appears in the log (`STA IP: 192.168.x.y`), or use its name: `Pump.local`, `WaterTank.local`
  (mDNS: Windows, macOS, iOS and recent Android resolve `.local` names; if a device does not, use the IP address and reserve it in the
  router so it stays the same).
- Open the page, press **Log in** (`admin` / `admin`) and change the password in *Settings > General > Account*. Set your time zone with
  `utcOffsetHours` (default -3).

## Using it

### The web page

Open `http://<device-ip>/` (or `http://Pump.local/`) in any browser.

- **Status**: the water level (with the start and stop marks), the XKC sensors, the pump (with an **on/off switch**), temperature and
  humidity, the **battery**, the device, and the **WiFi** widget (network, address, latency to the router every 5 s, signal). It
  updates live. A card appears only if the device has that part.
- **Guide**: what the LED means, what each value on Status is, how the pump decides; after login also the settings explained one by
  one, the account, updating, the log and troubleshooting. English and Spanish.
- **Login** (top right): the first user is `admin` with the password `admin`. After login **Settings**, **Log** and **Firmware**
  appear. Reading the state and switching the pump need no login.
- **Settings**, in sub tabs: **Pump** (the pump control, mode, night box and pump settings), **Sensors** (the sensor node and the sensors'
  settings), **Battery** and **RGB** (only on a device that has them), **Network** (WiFi and the watchdog) and **General** (time zone, log, language
  and the account). The form is built from `/api/v1/openapi.json`; one button saves all of it.
- **Firmware**: choose a firmware file and install it, and restart the device.
- **Log**: the device's latest messages, updated every 2 seconds, each with the date and time of day in the device's local time (`2026-12-03 14:32:07`; `+00:00:05`, the time since start, for lines written before the clock was set). `GET /api/v1/log` carries `ms` (uptime) and, once the clock is set, `time` (Unix seconds, UTC). It carries the same lines as the serial monitor: the firmware's own and
  those of the Arduino libraries and the ESP-IDF (marked `"system": true`); not the boot ROM's text or a crash report. Debug lines, REST
  calls and library lines can each be hidden; the last two are device settings (`logRoutineRequests`, `logLibraryLines`), so with them
  off the device does not write those lines at all, to the serial monitor either.

The top bar stays visible while scrolling. The page checks the device every second; without an answer it shows a large red **Not
connected** bar and greys out the last values, and reconnects by itself. After a firmware update the page notices that its build differs
from the device's and reloads. The page starts in the browser's language; change it in *Settings > General*. To add a language, add its
texts to the `ES` table at the top of the script in `web/index.html` and a choice to the selector.

**WiFi from the Settings tab:** `include/secrets.h` holds the network the firmware starts with. *Settings > Network* (or
`PUT /api/v1/wifi`) joins another one: the device tries it for 30 seconds; if it connects, it is saved and survives restarts, otherwise
the device returns to the previous network, so a typo cannot cut it off. The password is never shown again or written to the log.

### REST API

Replace `192.168.100.247` with your board's address. Both interfaces use port **80**. The full list, bodies and errors are in
[docs/rest-api.md](docs/rest-api.md); the device describes itself at `/api/v1/openapi.json` (copy in
[docs/openapi.json](docs/openapi.json)).

| Method | Path | Login | Purpose |
|---|---|---|---|
| `GET` | `/api/v1/state` | no | Pump state, water level, weather, XKC sensors, battery |
| `GET` | `/api/v1/settings` | no | All settings |
| `POST` | `/api/v1/pump` | no | Body `{"on":true}` switches the pump (safety rules still apply) |
| `POST` | `/api/v1/pump/clear` | **yes** | Body `{}`: ends the latched fault `pumpDry` (a person has looked at the pump) |
| `PUT` | `/api/v1/settings` | **yes** | Changes settings (all or nothing) |
| `GET` | `/api/v1/info` | no | Firmware, features, update state, uptime, memory |
| `GET` / `PUT` | `/api/v1/wifi` | read: no, write: **yes** | The WiFi connection; join another network |
| `GET` / `PUT` | `/api/v1/remote` | read: no, write: **yes** | The sensor node the device takes its sensors from |
| `PUT` | `/api/v1/hostname` | **yes** | The name the device answers to as `<name>.local`, used after the next restart |
| `GET` | `/api/v1/remote/settings` | no | The sensor node's settings as this board holds them (`?refresh=1` reads them again from the node) |
| `GET` | `/api/v1/log?after=N` | **yes** | Recent log lines |
| `POST` | `/api/v1/restart` | **yes** | Restarts the device |
| `POST` | `/api/v1/firmware` | **yes** | Installs a firmware file (raw body) |
| `POST` | `/api/v1/login`, `/logout`, `/password`; `GET` `/session` | see text | Session: `{"user":..,"password":..}` gives a token for `Authorization: Bearer <token>` |
| `GET` | `/api/v1/openapi.json` | no | The API describes itself (OpenAPI 3) |

Windows PowerShell (note: plain `curl` is an alias for `Invoke-WebRequest` there):

```powershell
Invoke-RestMethod http://192.168.100.247/api/v1/state
Invoke-RestMethod -Method Post -Uri http://192.168.100.247/api/v1/pump -ContentType 'application/json' -Body '{"on":true}'
$r = Invoke-RestMethod -Method Post -Uri http://192.168.100.247/api/v1/login -ContentType 'application/json' -Body '{"user":"admin","password":"admin"}'
Invoke-RestMethod -Method Put -Uri http://192.168.100.247/api/v1/settings -ContentType 'application/json' -Headers @{Authorization="Bearer $($r.token)"} -Body '{"pumpMaxTimeOnM":15}'
```

`GET /api/v1/state` looks like this (`level.cm` is `null` while the level is unknown; blocks appear only for what the device has;
`weather` and `battery` values are `null` until the first valid reading; `settingsRev` changes whenever the device's settings change):

```json
{"pump":{"mode":"running","on":true,"cooldown":false,"fault":"none","onAt":1795875075,"offAt":1795874874,"cooldownAt":0},"level":{"cm":72.2,"distanceCm":67.8},"sensor":{"minDistanceCm":3,"maxDistanceCm":450},"weather":{"temperatureC":23.4,"humidity":61.0,"heatIndexC":24.0},"battery":{"connected":true,"volts":3.92,"percent":70,"status":"ok"},"settingsRev":2917424305}
```

A refused request gets an HTTP error and a code, for example `409` `{"ok":false,"err":"PUMP_COOLDOWN"}`, or `401` `{"ok":false,"err":"UNAUTHORIZED"}`.
Writes must send `Content-Type: application/json`. For other programs (C#, JavaScript...) the OpenAPI description lets a client load the
API at run time or generate a typed client; `tools/csharp-client` is a small example (it has no login, so it can only read).

### WebSocket

messages carry no version field.

```json
{"cmd":"state.get","id":1}                         ->  {"id":1,"ok":true,"data":{...}}
{"cmd":"pump.set","id":2,"data":{"on":false}}      ->  {"id":2,"ok":true}
{"cmd":"settings.set","id":3,"data":{"minLevelCm":60}}
```

The device also **pushes events**: `pump.state`, `tank.level`, `tank.xkc`, `tank.weather`, `tank.battery` when those change,
`settings.changed` after a settings change and, on a board with a sensor node, `remote.settings` when it has a new copy of the node's settings. A client gets nothing on connect, so send `state.get` first. Full protocol:
[docs/protocol.md](docs/protocol.md). A quick test from Windows PowerShell: `.\tools\ws-check.ps1 -Ip 192.168.100.247 -Seconds 30`.

### Settings

Change any of these with `PUT /api/v1/settings` (or `settings.set` over the WebSocket), or in the Settings tab. They are saved in flash.
Rules: `criticalLevelCm < minLevelCm < heightCm`, each poll below its own timeout (`remotePollIdleS < remoteTimeoutIdleS`, `remotePollActiveS < remoteTimeoutActiveS`) and every active delay at or below its idle one, `batteryCriticalPercent < batteryLowPercent`, `cpuMhz` one of 0, 80, 160, 240, and `pumpMode` 3 needs `0 < xkcLowCm < xkcHighCm`.
This table is generated from the firmware's own list.

**Pump** (Settings > Pump)

| Name | Default | Range | Meaning |
|---|---|---|---|
| `pumpMode` | 1 | 0..3 | 0 = by hand only, 1 = XKC sensors, 2 = water level (XKC ignored), 3 = XKC sensors and level together (needs xkcLowCm and xkcHighCm). |
| `pumpAtNight` | 1 | 0..1 | 1 = the pump may start by itself at night; 0 = it never does (by hand it still can). |
| `xkcLowCm` | 0 | 0..450 | Mode 3: height of the XKC low sensor, cm from the bottom (day start level). 0 = not set. |
| `xkcHighCm` | 0 | 0..450 | Mode 3: height of the XKC high sensor, cm from the bottom (stop level). 0 = not set. |
| `minLevelCm` | 50 | 0..450 | Level at or below which the pump starts by day (level modes). Must stay above criticalLevelCm. |
| `criticalLevelCm` | 20 | 0..450 | Level at or below which the pump starts at night (level modes, needs pumpAtNight = 1). Must stay below minLevelCm. |
| `levelStopPercent` | 95 | 1..100 | Level modes: stop at or above this percent of the full tank. |
| `levelLostStopS` | 60 | 5..3600 | Seconds without a level before a running pump is stopped (level modes). Then the Water level mode is in fault, and every mode shows the green and red light. |
| `levelConfirmS` | 10 | 0..600 | Level modes: seconds the start or stop level must hold before the pump acts. 0 = at once. |
| `nightStartHour` | 22 | 0..23 | Local hour the night starts (see pumpAtNight). |
| `nightEndHour` | 8 | 0..23 | Local hour the night ends (see pumpAtNight). |
| `pumpHoldS` | 10 | 0..600 | Minimum seconds the pump stays in its state (on or off) before a request to change it is accepted. Safety stops are never delayed. |
| `pumpProveReadings` | 3 | 0..20 | After the pump starts, how many level readings are looked at: at least one must be higher than the level before the start, or the water is not rising (PUMP_DRY, see the Guide). 0 = no test. |
| `pumpMaxTimeOnM` | 20 | 1..240 | Longest continuous run in minutes; then the pump is stopped and rests for `pumpCooldownTimeM`. |
| `pumpCooldownTimeM` | 60 | 1..1440 | Minutes of rest after a run of `pumpMaxTimeOnM`; a shorter run rests less, on a smooth curve. |

**Sensors** (Settings > Sensors)

| Name | Default | Range | Meaning |
|---|---|---|---|
| `heightCm` | 140 | 20..450 | Distance from the distance sensor down to the bottom of the empty tank, in cm. The reported level is heightCm minus the measured distance. |
| `distanceMarginCm` | 2 | 0..50 | Distance kept from the sensor's closest limit (3 cm for the A02YYUW). The tank is 100 % full at heightCm minus that minus this margin. |
| `filteredDistanceOffsetCm` | 0 | 0..100 | Added to the measured distance before the level is computed, in cm. |
| `radarDelayIdleS` | 10 | 1..3600 | Seconds between distance readings while the pump is off. At least radarDelayActiveS. |
| `radarDelayActiveS` | 1 | 1..3600 | Seconds between distance readings while the pump is on. At most radarDelayIdleS. |
| `xkcReadIdleS` | 2 | 1..60 | Seconds between XKC sensor readings while the pump is off. At least xkcReadActiveS. |
| `xkcReadActiveS` | 1 | 1..60 | Seconds between XKC sensor readings while the pump is on. At most xkcReadIdleS. |
| `medianWindow` | 5 | 1..15 | Number of distance readings the median is taken over. |
| `weatherDelayS` | 30 | 2..3600 | Seconds between temperature and humidity readings (a DHT sensor needs at least 2). |
| `xkcConfirmS` | 5 | 0..60 | Seconds an XKC sensor must read the same before the pump reacts. 0 = at once. |
| `remoteTimeoutIdleS` | 40 | 2..120 | Pump off: seconds without fresh data from the sensor node before it counts as lost. Above remotePollIdleS. |
| `remoteTimeoutActiveS` | 10 | 2..120 | Pump on: seconds without fresh data before the node counts as lost, and the pump is stopped. Above remotePollActiveS. |
| `remotePollIdleS` | 30 | 1..120 | Pump off: seconds between the requests to the sensor node. At least remotePollActiveS, below remoteTimeoutIdleS. |
| `remotePollActiveS` | 5 | 1..120 | Pump on: seconds between the requests to the sensor node. At most remotePollIdleS, below remoteTimeoutActiveS. |

**RGB LED** (Settings > RGB, only on a device with the LED)

| Name | Default | Range | Meaning |
|---|---|---|---|
| `ledDayPercent` | 100 | 0..100 | Brightness of the RGB LED by day, in percent. 0 = off (a fault, in red, is still shown, at full brightness). |
| `ledNightPercent` | 20 | 0..100 | Brightness of the RGB LED during the night hours (nightStartHour to nightEndHour), in percent. 0 = off (a fault is still shown, at the day brightness). |

**Battery** (Settings > Battery)

| Name | Default | Range | Meaning |
|---|---|---|---|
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

**Network** (Settings > Network). It also has the **Name on the network**: the device answers to `<name>.local` (the default is `Pump` on the pump board and
`WaterTank` on the sensor node). Type another name (1 to 63 letters, digits or hyphens) and save it: it is kept in flash and used after a restart (the page
offers a *Restart now* button). Empty goes back to the default.

| Name | Default | Range | Meaning |
|---|---|---|---|
| `watchdogDelayS` | 60 | 10..3600 | Seconds between network checks (a ping to the router). |
| `maxReconnects` | 10 | 1..100 | Failed reconnect rounds in a row before the board restarts. |

**General** (Settings > General)

| Name | Default | Range | Meaning |
|---|---|---|---|
| `utcOffsetHours` | -3 | -12..14 | Local time = UTC + this offset, in whole hours (-3 = Argentina). No daylight saving. |
| `cpuMhz` | 0 | 0..240 | CPU speed in MHz, applied at the next restart: 0 = the device's default, 80, 160 or 240 (ESP32-C3: 80 or 160). Lower uses less power. |
| `logRoutineRequests` | 0 | 0..1 | 1 = log the web page's routine reads (GET info, state, settings, wifi, log). Off by default. |
| `logLibraryLines` | 1 | 0..1 | 1 = the serial monitor and web log also carry library and ESP-IDF lines; 0 = left out. The firmware's own lines always appear. |

### What the serial console shows

At 115200 baud, the same lines as the Log tab. Tags tell you where a line comes from:

```
[Firmware] Profile esp32-c3-supermini: pump no, XKC low yes, ...      what this board has, at start
[XKC_Y23] Low: no water                       sensor state at start, then on every change
[A02YYUW] New median: 67.4 cm (water level 72.6 cm) (67, 67, 68, ... 67 cm)
                                              every 10 s: median distance, level, last 15 medians
[DHTDevice] 23.4 C, 61 % humidity (heat index 24.0 C)   every weatherDelayS
[PumpController] Pump ON / Pump OFF           every pump change
[PumpController] Fault: clock not synced      pump held off; clears by itself
[REST] POST /api/v1/pump -> 200 {"ok":true}   every REST call that is not a routine read (see logRoutineRequests)
[WS] Client #54 connected from 192.168.100.3  WebSocket clients, commands and answers
[NetworkWatchdog] Network check failed: ...   says whether the link is down or the ping failed
```

The log level is verbose (`CORE_DEBUG_LEVEL=5` in `platformio.ini`), so the libraries' lines also appear; `logLibraryLines = 0` hides them
in the serial monitor and the web log.

## Updating the firmware

1. Build: `pio run -e <environment>`. The file is `.pio/build/<environment>/firmware.bin`.
2. Log in, open the **Firmware** tab and choose the file: the page reads it in your browser and shows its **version, build time and
   target** (the PlatformIO environment it was built for), compares it with the installed firmware (same, newer or older) and flags a
   file built for another kind of device. Then press *Upload and install*, or use `tools/ota.ps1 -Device <ip>` (it asks the device for
   a session with `-User` and `-Password`, `admin` / `admin` by default).
3. The device switches the pump off and keeps it off for **5 minutes**, receives the file into the other flash slot, restarts into it,
   and **tests it for about 2 minutes**: WiFi must connect, the clock must synchronize, the control loop must keep running and memory
   must stay healthy. Then it keeps the new firmware. A sensor node stops being polled while this happens.
4. If the test fails, or the new firmware crashes or restarts before passing, the bootloader returns to the previous firmware. The page
   shows it in red (and a red dot on the Firmware tab), and `GET /api/v1/info` shows `update.last = rolledBack` and why.
5. Open the page again to check the version.

The first firmware with this feature must be flashed over USB once. The web page and the API description are embedded in the firmware compressed (gzip): the build makes `web/index.html.gz` and `web/openapi.json.gz` (git-ignored) from `web/index.html` and the committed `docs/openapi.json`, so regenerate `docs/openapi.json` (`OPENAPI_UPDATE=1 pio test -e native -f test_openapi`) before building a firmware after the API changed. While a file is arriving the device answers no other request (one
HTTP task), so the page pauses; the pump is already off by then. A weak USB cable or supply makes the board brown out and roll back:
that is not a firmware fault.

## Troubleshooting

| Symptom | Likely cause and what to do |
|---|---|
| Pump never starts, `fault: "noTime"` | The clock has not synced. Wait about 30 s; check the board has internet access to `pool.ntp.org` |
| `fault: "pumpDry"` | The pump started three times in a row and the water did not rise (a closed valve, an empty source, a pump that does not prime, a dead radar reading): look at the pump, then clear the fault on the Pump card (login needed) |
| `fault: "noLevel"` | The Water level mode has had no level for `levelLostStopS` seconds: check the distance sensor, or the sensor node's link and its sensor |
| `fault: "sensorInconsistent"` | High sensor is wet while the low one is dry: the two are swapped or one is faulty. Check wiring and sensor heights |
| The pump does not start by itself | Check the mode (`pumpMode`), whether it is night with `pumpAtNight = 0`, a cooldown, a fault, and (on a pump board) that the sensor node answers |
| `POST /api/v1/pump` answers `HIGH_LEVEL` | The high sensor reports water: the tank is full |
| ... answers `PUMP_COOLDOWN` | The pump ran too long; wait for the cooldown (`pumpCooldownTimeM`). The log shows `Pump on cooldown: N min left` |
| ... answers `PUMP_TOO_SOON` | Stop/start requested too soon after the last change; wait `pumpHoldS` seconds |
| Red LED, node lost | The sensor node does not answer: check its power, WiFi and the address in Settings > Sensors |
| Level shows `null` | Not enough valid distance readings yet (needs `medianWindow` readings), or the sensor is not wired / out of range (3-450 cm), or it goes silent after an ordinary reading. See the blind zone note |
| `weather` values are `null` | The DHT gave no valid reading yet (it needs about 2 s after power-up) or its last reading failed. Check the data wire and pull-up; the log shows `Weather read invalid` |
| Battery says no battery | The pin sees less than 2 V: check the divider (the lower resistor must go to **GND**, not 3V3), the common GND and the battery |
| Battery reads low or wrong | Measure the pin: it must be half the battery voltage with equal resistors. Add a 100 nF capacitor from the pin to GND, check `batteryDividerRatio` in the profile, then match a multimeter with `batteryCalibrationMv` |
| `401 UNAUTHORIZED` | Log in again (a session lasts 30 minutes without use); on `/login` a wrong user or password; after 5 failures wait a minute |
| Can't reach the board | Look for the IP in the log, or use its name. Same network? `ping <ip>`. In PowerShell use `Invoke-RestMethod`, not `curl` |
| Update failed / rolled back | Look at the Log tab and `update.reason`; try another USB cable or supply before blaming the firmware |
| Board restarts in a loop | Keep the serial log. `HTTP server failed to start` or an `abort()` backtrace can be decoded with `xtensa-esp32-elf-addr2line` against `.pio/build/<env>/firmware.elf` |

## Safety and security

- **Not a certified safety device.** The firmware stops the pump when the high sensor reports water, and limits run time, but a stuck
  sensor, a stuck relay or a software fault can still leave it running. Use an **independent overflow or dry-run protection** (for example
  a mechanical float valve or a separate cutoff) where a failure would cause damage.
- **Fail-safe defaults:** the relay is off at boot; faults turn the pump off; the pump logic does not need the network.
- **Mains wiring:** have it done by a qualified person.
- **Login, but no encryption.** Reading the state and switching the pump need no login; changing settings, the WiFi or the sensor node,
  restarting, updating the firmware and reading the log do (REST and WebSocket alike). The first user is `admin` / `admin`: change it.
  The password is kept as a salted PBKDF2-HMAC-SHA256 hash, a session ends after 30 minutes unused, there are at most 4 sessions, and 5
  wrong attempts lock the login for a minute. The connection is **plain HTTP**: the password and the session token can be read by anyone
  who listens on the network, so keep the boards on a trusted network and **never expose port 80 to the internet** (HTTPS with a
  certificate the browsers accept is not done). A forgotten password is cleared by erasing the flash (`pio run -t erase`, which also
  removes the WiFi settings) and uploading again. Write requests must send `Content-Type: application/json` and the board sends no CORS
  headers, which stops a web page on another site from using REST, but does not stop tools or other devices on your network.
- **WiFi password** lives in `include/secrets.h` (git-ignored). Do not commit it.

## Development

### Project layout

The code follows ports and adapters: the rules live in plain C++ that does not know about the hardware, and the hardware sits behind
small interfaces. The full rules are in [constitution.md](constitution.md).

```
src/
  core/        Pump rules, filter, settings, tank, battery, login, rules, command handling, network watchdog.
               No Arduino or ESP code; tested on the PC.
    ports/       Interfaces: clock, switch, sensors, battery meter, password hasher, store, log, network, message sink
  adapters/    Implementations of those interfaces
    sensors/     XKC_Y23, A02YYUW_PWM, A02YYUW_UART (+ frame parser), DHTDevice, AdcBattery
    actuators/   RelaySwitch, RgbLed
    storage/     SpiffsStore (settings and pump state in flash)
    platform/    WiFi (and mDNS), SNTP clock, logging, restart, password hashing
    net/         HttpServer, RestApi, WebSocketServer, OtaApi, WebUi, RemoteClient (the sensor node)
    codec/       JSON formats of the WebSocket (v1) and REST, and the OpenAPI description
  app/         Controller (application logic, tested), Firmware (tasks), profiles/ (pins per board)
web/           index.html: the whole web page (embedded in the firmware)
test/          Unit tests (GoogleTest, run on the PC)
tools/         PowerShell scripts to update and stress the board, and a C# example client (csharp-client)
docs/          protocol.md (WebSocket), rest-api.md (REST), openapi.json (the REST description)
```

At run time a **control task** owns all pump logic, a **sensor task** measures the distance and the weather, a **network task** runs the
watchdog, and the HTTP server runs in its own task and hands commands to the control task through a queue. The battery is read in the
control task.

### Tests

```
pio test -e native                          # unit tests on your PC (needs a C++ compiler)
OPENAPI_UPDATE=1 pio test -e native -f test_openapi    # regenerates docs/openapi.json after the API changed
.\tools\ws-stress.ps1 -Cycles 100 -Abrupt   # connect/disconnect the WebSocket many times
.\tools\rest-stress.ps1 -Requests 500       # many REST requests
```

The unit tests cover the pump rules, the level modes, settings, the median filter, the battery curve, the login, the watchdog, the command
handling, the JSON formats, the OpenAPI description (including its size) and the sensor frame parser. The stress scripts need a board
and report whether it still answers afterwards.

### Profiles: choosing what a board has

A profile (`src/app/profiles/*.h`) lists every part of a board, and **every part is optional**:

| Not in the profile | What happens |
|---|---|
| Relay | No pump: no pump card, no pump buttons, `pump.set` answers `NOT_AVAILABLE`, the state has no `pump` block |
| XKC sensors | The pump (if there is a relay) can only be started and stopped by hand. With only the high sensor it still stops the pump when the tank is full |
| Distance sensor | No level: no level card, no `level` block (a pump board can take it from a sensor node) |
| DHT | No weather: no weather card, no `weather` block |
| Battery pin | No battery: no card, no Battery tab, no `battery` block |
| LED pins | No status LED |

`network` is all or nothing: WiFi, the clock, the web page, the WebSocket, the REST API, updates and the network watchdog. A pump needs the
network (its limits use the clock). The firmware checks the profile at start (`CheckProfile`: no two parts on one pin, a pump needs the
network, a sensor needs its pins, the hostname must be one DNS label, the divider ratio must be 1 or more) and refuses to start with an
invalid one; warnings, such as a pump without sensors, are logged. The first log line says what the board has. Each PlatformIO
environment picks one profile with a `PROFILE_*` flag (`src/app/ActiveProfile.h`).

### Adapting it

- **Another board or other pins:** add a header like `src/app/profiles/Esp32UDevKit.h`, add it to `src/app/ActiveProfile.h` and give it an
  environment in `platformio.ini`.
- **Another sensor or actuator:** implement the matching interface in `src/core/ports/` as a new adapter. The core does not change.
- **New rule:** add a class implementing `IRule` (see `src/core/rules/Rules.h`) and register it in `src/app/Controller.cpp`.
- **More interfaces (MQTT, ...):** write a new adapter; commands and events already exist in `core`.
- **Adding routes or settings:** the HTTP server has a fixed number of route slots (`max_uri_handlers`) and the settings table has a fixed
  capacity (`Command::kMaxSettingValues`); tests fail when they are exceeded. The compact OpenAPI document must stay under the size its
  test allows, because it is built in memory.

## Limitations

- One tank and one pump per board.
- Local time uses a fixed offset (`utcOffsetHours`): **no daylight saving**.
- The connection is plain HTTP (no HTTPS) and there is one user.
- At most 6 simultaneous connections (REST and WebSocket together); the one idle the longest is dropped when more arrive. REST bodies are
  limited to 1536 bytes, WebSocket messages to 1536 bytes.
- A WebSocket client receives nothing when it connects; it has to ask with `state.get`.
- The battery is one cell (LiPo / Li-ion, LiFePO4 or a custom curve); charging is not detected.
- Flash is nearly full (about 95 % of the update slot): a new feature may need something removed.
- Settings saved by older firmware versions are not migrated, except `pumpAutomatic` (now `pumpMode`).
- No license file has been added yet.

## More documentation

- [changelog.md](changelog.md): what changed in each version.
- [specs.md](specs.md): what the firmware does, as a product specification (user stories, rules, data model, API, decisions).
- [docs/rest-api.md](docs/rest-api.md): REST endpoints, errors, PowerShell examples.
- [docs/protocol.md](docs/protocol.md): WebSocket protocol, events, settings, error codes.
- [constitution.md](constitution.md): architecture rules and conventions for working on this code.
- [progress.md](progress.md): how the project was built, what was verified on the board, and the bugs found on the way.
