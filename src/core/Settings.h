#pragma once

#include <cstddef>
#include <cstdint>

#include "core/SensorRange.h"

#include "core/PumpController.h"
#include "core/ports/IStore.h"

namespace CE::Core
{
    /// What drives the pump (the setting pumpMode). The high limits and the time limits apply in every mode.
    namespace PumpDrive
    {
        constexpr int32_t Manual = 0;        // only by hand; the XKC high sensor still stops it
        constexpr int32_t Xkc = 1;           // the XKC sensors start and stop it
        constexpr int32_t Level = 2;         // the water level starts and stops it; the XKC sensors are ignored
        constexpr int32_t XkcAndLevel = 3;   // the XKC sensors and the level work together (either stops it, either starts it by day); the level alone while the XKC sensors are unavailable
    }

    /// Which cell the battery is (the setting batteryType): the voltage that means 100 %, 75 %, 50 %, 25 %, 5 % and 0 % (see Battery.h).
    namespace BatteryType
    {
        constexpr int32_t LiPo = 0;          // a 1S Li-ion or LiPo cell: 4.20 V full, 3.30 V empty
        constexpr int32_t LiFePO4 = 1;       // a 1S LiFePO4 cell: about 3.60 V full, 2.80 V empty, very flat in between
        constexpr int32_t Custom = 2;        // the six voltages of the settings batteryCustomMv100 ... batteryCustomMv0
    }

    /// All user-tunable settings. Every field is described once in kSettingFields (Settings.cpp),
    /// which drives validation, persistence and (later) the network protocol.
    struct Settings
    {
        // Tank levels, measured from the bottom of the tank (cm)
        int32_t heightCm                 = 140;  // tank height = max distance to measure
        int32_t criticalLevelCm          = 20;   // start pumping even at night at or below this level
        int32_t minLevelCm               = 50;   // start pumping at or below this level
        int32_t distanceMarginCm         = 2;    // stay this far from the closest distance the sensor can read: the level never goes above height - (min + margin)
        int32_t filteredDistanceOffsetCm = 0;    // distance sensor offset

        // Sampling
        int32_t radarDelayIdleS          = 10;   // delay between distance measurements while the pump is off
        int32_t radarDelayActiveS        = 1;    // ... and while it is on (or the pump board that asked this node says so)
        int32_t xkcReadIdleS             = 2;    // delay between the readings of the XKC sensors while the pump is off
        int32_t xkcReadActiveS           = 1;    // ... and while it is on
        int32_t medianWindow             = 5;    // samples used for the median (1..15)
        int32_t weatherDelayS            = 30;   // seconds between temperature/humidity readings

        // Pump
        int32_t pumpHoldS                = 10;   // minimum time ON before a stop is accepted, and OFF before the next start
        int32_t pumpMaxTimeOnM           = 20;   // max continuous run, then forced stop + cooldown
        int32_t pumpCooldownTimeM        = 60;   // lockout after a max on-time stop
        int32_t pumpProveReadings        = 3;    // level readings after a start in which the water must rise (0 = the test is off)
        int32_t pumpMode                 = 1;    // how the pump is driven: see PumpDrive (0 by hand, 1 XKC, 2 level, 3 XKC with the level as backup)
        int32_t pumpAtNight              = 1;    // 1 = the pump may start by itself during the night hours; 0 = it does not (by hand it still can)
        int32_t levelStopPercent         = 95;   // level modes: stop at or above this percent of the full tank
        int32_t xkcLowCm                 = 0;    // XKC and Level mode: height of the XKC low sensor, cm from the bottom (0 = not set); the day start level
        int32_t xkcHighCm                = 0;    // XKC and Level mode: height of the XKC high sensor, cm from the bottom (0 = not set); the stop level
        int32_t levelLostStopS           = 60;  // level modes: seconds without a level before a running pump is stopped
        int32_t levelConfirmS            = 10;   // level modes: seconds a start or stop condition must hold before the pump acts

        // Night hours: with pumpAtNight = 1 the level modes start at criticalLevelCm instead of minLevelCm; with 0 nothing starts by itself
        int32_t nightStartHour           = 22;
        int32_t nightEndHour             = 8;

        // Time zone: local time = UTC + offset in whole hours (no daylight saving). Default -3 = UTC-3 (Argentina)
        int32_t utcOffsetHours           = -3;

        // The RGB LED (only on a device that has one): how bright it is by day and during the night hours (nightStartHour..nightEndHour)
        int32_t ledDayPercent            = 100;  // 0..100; 0 = off by day (a fault is still shown)
        int32_t ledNightPercent          = 20;   // 0..100; 0 = off at night (a fault is still shown)

        // Network watchdog
        int32_t watchdogDelayS           = 60;   // seconds between network checks
        int32_t maxReconnects            = 10;   // failed reconnect rounds before the device restarts

        // Level sensors (XKC_Y23): a reading must last this long before the pump reacts to it
        int32_t xkcConfirmS              = 5;

        // Sensors on another device (the sensor node): how long without fresh data before they count as lost
        int32_t remoteTimeoutIdleS       = 40;   // lost after this long without an answer while the pump is off (above remotePollIdleS)
        int32_t remoteTimeoutActiveS     = 10;   // ... and while it is on (above remotePollActiveS): a running pump stops sooner
        int32_t remotePollIdleS          = 30;   // seconds between the requests to the sensor node while the pump is off
        int32_t remotePollActiveS        = 5;    // ... and while it is on

        // The battery (only on a device whose profile has one)
        int32_t batteryCalibrationMv     = 0;    // added to the measured voltage, to match a multimeter
        int32_t batteryReadS             = 10;   // seconds between measurements
        int32_t batterySamples           = 16;   // ADC samples averaged in each measurement
        int32_t batteryType              = 0;    // see BatteryType: 0 LiPo, 1 LiFePO4, 2 Custom
        int32_t batteryCustomMv100       = 4200; // Custom: the voltage (mV) at 100 %, 75 %, 50 %, 25 %, 5 % and 0 %; each lower than the one before
        int32_t batteryCustomMv75        = 3950;
        int32_t batteryCustomMv50        = 3800;
        int32_t batteryCustomMv25        = 3700;
        int32_t batteryCustomMv5         = 3500;
        int32_t batteryCustomMv0         = 3300;
        int32_t batteryLowPercent        = 20;   // at or below: a low battery
        int32_t batteryCriticalPercent   = 10;   // at or below: a critical battery (must be below the low one)

        // Power
        int32_t cpuMhz                   = 0;    // CPU speed, applied at the next restart: 0 = the device's default (its profile), else 80, 160 or 240

        // Logging
        int32_t logRoutineRequests       = 0;    // 1 = log the web page's routine GETs (info, state, settings, wifi)
        int32_t logLibraryLines          = 1;    // 1 = the serial monitor and the web log carry the libraries' and the ESP-IDF's lines too
    };

    struct SettingField
    {
        const char*    name;
        int32_t Settings::* member;
        int32_t       min;
        int32_t       max;
        const char*   description;   // shown in the OpenAPI document
    };

    struct SettingUpdate
    {
        const char* name;
        int64_t     value;
    };

    enum class SettingResult : uint8_t
    {
        Ok,
        UnknownField,
        OutOfRange,    // value outside the field's min/max
        Inconsistent   // violates a rule between fields (e.g. minLevel >= maxLevel)
    };

    /// Field table access.
    size_t SettingFieldCount();
    const SettingField& SettingFieldAt(size_t index);
    const SettingField* FindSettingField(const char* name);

    /// Reads one field by name. Returns false if the name is unknown.
    bool GetSetting(const Settings& settings, const char* name, int64_t& value);

    /// Sets one field by name from a value read elsewhere (the sensor node's copy): the range is checked, the rules between fields
    /// are not (the copy is one the node already accepted). False when the name is unknown or the value is out of range.
    bool AssignSetting(Settings& settings, const char* name, int64_t value);

    /// A number that changes whenever any setting changes (a hash of every value; never 0). It says "something changed", not what or
    /// in which direction; two devices with the same settings have the same number.
    uint32_t SettingsRevision(const Settings& settings);

    /// Cross-field consistency (field ranges are checked on write).
    /// Rules: critical < min < height, remotePollIdleS < remoteTimeoutIdleS, remotePollActiveS < remoteTimeoutActiveS, every active delay at or
    /// below its idle one (radar, XKC, poll), batteryCriticalPercent < batteryLowPercent, cpuMhz is 0, 80, 160 or 240, and in the XKC and
    /// Level mode both XKC heights are set with xkcLowCm < xkcHighCm.
    bool IsConsistent(const Settings& settings);

    /// Applies all updates to a copy, validates the result, and commits only if everything is valid.
    /// On failure `settings` is unchanged.
    SettingResult SetSettings(Settings& settings, const SettingUpdate* updates, size_t count);
    SettingResult SetSetting(Settings& settings, const char* name, int64_t value);

    /// Persistence through IStore (keys: "set.<name>"). Load keeps defaults for missing/invalid data.
    bool SaveSettings(IStore& store, const Settings& settings);
    void LoadSettings(const IStore& store, Settings& settings);

    /// Pump rule parameters derived from the settings.
    PumpConfig PumpConfigFrom(const Settings& settings);

    /// Water level above the tank bottom from a measured distance (sensor on top, looking down).
    /// level = height - (distance + offset), clamped to 0..MaxLevelCm.
    float LevelFromDistanceCm(float distanceCm, const Settings& settings, const SensorRange& range = {});

    /// The highest level the distance sensor can show: the tank height minus the sensor's closest distance and the margin
    /// (the margin keeps a reading in the sensor's range before it reaches the limit). 100 % of the tank.
    float MaxLevelCm(const Settings& settings, const SensorRange& range = {});
}
