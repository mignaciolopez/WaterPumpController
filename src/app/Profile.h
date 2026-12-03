#pragma once

#include <cstdint>

namespace CE::App
{
    inline constexpr uint8_t kNoPin = 255;

    /// Which distance sensor (and mode) a device uses.
    enum class DistanceSensorType : uint8_t
    {
        None,          // no distance sensor: the device has no level
        A02YYUW_PWM,   // trigger pulse out, echo pulse in
        A02YYUW_UART   // sensor streams frames over a serial port
    };

    /// Which temperature/humidity sensor a device has. (Not named DHT11/DHT22: the DHT library defines those as macros.)
    enum class WeatherSensorType : uint8_t
    {
        None,
        Dht11,
        Dht22
    };

    /// Everything that differs between devices: which parts exist, their pins, credentials and network setup.
    /// One header per device lives in app/profiles/, and each PlatformIO environment picks one (see ActiveProfile.h).
    ///
    /// Every device is optional: kNoPin (or None) means "this board does not have it", and everything that depends on it
    /// is left out: no relay = no pump, no distance sensor = no level, no DHT = no weather, no LED pins = no LED.
    struct Profile
    {
        const char* name;           // "esp32u-devkit": shown in the log and in /api/v1/info

        uint8_t pumpRelayPin;       // kNoPin = no pump (the pump is started and stopped by hand, or by the XKC sensors)

        uint8_t xkcLowPin;          // XKC_Y23 Low   (kNoPin = none)
        uint8_t xkcHighPin;         // XKC_Y23 High  (kNoPin = none)

        DistanceSensorType distanceSensor;
        uint8_t distanceRxPin;      // ESP32 RX pin (wired to the A02YYUW TX)
        uint8_t distanceTxPin;      // ESP32 TX pin (wired to the A02YYUW RX)
        uint8_t distanceSerial;     // A02YYUW_UART only: serial port number, 1 or 2 (0 is the console)

        WeatherSensorType weatherSensor;
        uint8_t weatherPin;         // DHT data pin (ignored when weatherSensor is None)

        // Status LED (RGB). Set all three pins to kNoPin for no LED.
        uint8_t ledRedPin;
        uint8_t ledGreenPin;
        uint8_t ledBluePin;
        bool    ledCommonAnode;     // true: the LED's common pin goes to 3.3 V instead of GND
        uint8_t ledYellowGreen;     // 0..255: green mixed into red to make yellow (lower it if the yellow looks green)

        /// WiFi, the clock, the web page, the WebSocket, the REST API, over-the-air updates and the network watchdog:
        /// all or none, because none of them works without WiFi.
        bool network;

        /// The device may take the level, weather and XKC states of a sensor node (the address is set from the web page).
        /// Needs the network. Whatever the device has itself is never replaced.
        bool remoteSensors;

        const char* wifiSsid;
        const char* wifiPassword;
        const char* ntpServer;
        uint16_t    httpPort;       // serves the web page, the WebSocket (/ws/v1) and the REST API (/api/v1)
        const char* hostname;       // announced on the LAN by mDNS as <hostname>.local (letters, digits, hyphen); "" = no name

        /// The battery feature: a 1S Li-ion cell measured on an ADC pin through a voltage divider (kNoPin = no battery).
        /// The pin must be an ADC1 pin (ADC2 does not work with WiFi on). `batteryDividerRatio` is (R1 + R2) / R2.
        uint8_t batteryPin;
        float   batteryDividerRatio;

        /// Power use. `wifiModemSleep`: the WiFi radio sleeps between the router's beacons (about 100 ms) instead of listening all the time:
        /// a few times less current, and a request can wait up to a beacon for its answer. `cpuMhz`: the CPU speed this device starts with
        /// (0 = the core's default; 80 and 160 on the ESP32-C3, 80, 160 and 240 on the ESP32). The setting cpuMhz (General) overrides it at the
        /// next restart.
        bool     wifiModemSleep;
        uint16_t cpuMhz;
    };

    constexpr bool HasPump(const Profile& p) { return p.pumpRelayPin != kNoPin; }
    constexpr bool HasXkcLow(const Profile& p) { return p.xkcLowPin != kNoPin; }
    constexpr bool HasXkcHigh(const Profile& p) { return p.xkcHighPin != kNoPin; }
    constexpr bool HasPumpSensors(const Profile& p) { return HasXkcLow(p) && HasXkcHigh(p); }
    constexpr bool HasDistance(const Profile& p) { return p.distanceSensor != DistanceSensorType::None; }
    constexpr bool HasWeather(const Profile& p) { return p.weatherSensor != WeatherSensorType::None; }
    constexpr bool HasBattery(const Profile& p) { return p.batteryPin != kNoPin; }
    constexpr bool HasLed(const Profile& p) { return p.ledRedPin != kNoPin || p.ledGreenPin != kNoPin || p.ledBluePin != kNoPin; }
}
