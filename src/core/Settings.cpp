#include "core/Settings.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace CE::Core
{
    namespace
    {
        constexpr SettingField kSettingFields[] = {
            {"heightCm",                 &Settings::heightCm,                   20,  450,  "Distance from the distance sensor down to the bottom of the empty tank, in cm. The reported level is heightCm minus the measured distance."},
            {"minLevelCm",               &Settings::minLevelCm,                 0,   450,  "Level at or below which the pump starts by day (level modes). Must stay above criticalLevelCm."},
            {"criticalLevelCm",          &Settings::criticalLevelCm,            0,   450,  "Level at or below which the pump starts at night (level modes, needs pumpAtNight = 1). Must stay below minLevelCm."},
            {"distanceMarginCm",         &Settings::distanceMarginCm,           0,   50,   "Distance kept from the sensor's closest limit (3 cm for the A02YYUW). The tank is 100 % full at heightCm minus that minus this margin."},
            {"filteredDistanceOffsetCm", &Settings::filteredDistanceOffsetCm,   0,   100,  "Added to the measured distance before the level is computed, in cm."},
            {"radarDelayS",              &Settings::radarDelayS,                1,   3600, "Seconds between distance readings."},
            {"medianWindow",             &Settings::medianWindow,               1,   15,   "Number of distance readings the median is taken over."},
            {"weatherDelayS",            &Settings::weatherDelayS,              2,   3600, "Seconds between temperature and humidity readings (a DHT sensor needs at least 2)."},
            {"pumpMinRunS",              &Settings::pumpMinRunS,                0,   600,  "Minimum seconds the pump runs before a stop request is accepted."},
            {"pumpMinRestartS",          &Settings::pumpMinRestartS,            0,   600,  "Minimum seconds the pump stays off before it may start again."},
            {"pumpMaxTimeOnM",           &Settings::pumpMaxTimeOnM,             1,   240,  "Longest continuous run in minutes; then the pump is stopped and put on cooldown."},
            {"pumpCooldownTimeM",        &Settings::pumpCooldownTimeM,          1,   1440, "Minutes the pump is locked out after a maximum-run stop."},
            {"pumpMode",                 &Settings::pumpMode,                   0,   3,    "0 = by hand only, 1 = XKC sensors, 2 = water level (XKC ignored), 3 = XKC sensors and level together (needs xkcLowCm and xkcHighCm)."},
            {"xkcLowCm",                 &Settings::xkcLowCm,                   0,   450,  "Mode 3: height of the XKC low sensor, cm from the bottom (day start level). 0 = not set."},
            {"xkcHighCm",                &Settings::xkcHighCm,                  0,   450,  "Mode 3: height of the XKC high sensor, cm from the bottom (stop level). 0 = not set."},
            {"pumpAtNight",              &Settings::pumpAtNight,                0,   1,    "1 = the pump may start by itself at night; 0 = it never does (by hand it still can)."},
            {"levelStopPercent",         &Settings::levelStopPercent,           1,   100,  "Level modes: stop at or above this percent of the full tank."},
            {"levelLostStopS",           &Settings::levelLostStopS,             5,   3600, "Level modes: seconds without a level before a running pump is stopped."},
            {"levelConfirmS",            &Settings::levelConfirmS,              0,   600,  "Level modes: seconds the start or stop level must hold before the pump acts. 0 = at once."},
            {"nightStartHour",           &Settings::nightStartHour,             0,   23,   "Local hour the night starts (see pumpAtNight)."},
            {"nightEndHour",             &Settings::nightEndHour,               0,   23,   "Local hour the night ends (see pumpAtNight)."},
            {"utcOffsetHours",           &Settings::utcOffsetHours,             -12, 14,   "Local time = UTC + this offset, in whole hours (-3 = Argentina). No daylight saving."},
            {"xkcConfirmS",              &Settings::xkcConfirmS,                0,   60,   "Seconds an XKC sensor must read the same before the pump reacts. 0 = at once."},
            {"remoteTimeoutS",           &Settings::remoteTimeoutS,             2,   120,  "Seconds without fresh data from the sensor node before its sensors count as lost: the pump is stopped and kept off."},
            {"remotePollS",              &Settings::remotePollS,                1,   120,  "Seconds between the requests to the sensor node. Must stay below remoteTimeoutS."},
            {"watchdogDelayS",           &Settings::watchdogDelayS,             10,  3600, "Seconds between network checks (a ping to the router)."},
            {"maxReconnects",            &Settings::maxReconnects,              1,   100,  "Failed reconnect rounds in a row before the board restarts."},
            {"batteryCalibrationMv",     &Settings::batteryCalibrationMv,       -500, 500, "Millivolts added to the measured battery voltage, to make it match a multimeter."},
            {"batteryReadS",             &Settings::batteryReadS,               1,   3600, "Seconds between battery measurements (each is the average of several samples)."},
            {"batteryLowPercent",        &Settings::batteryLowPercent,          2,   99,   "A battery at or below this percent is low. Must stay above batteryCriticalPercent."},
            {"batteryCriticalPercent",   &Settings::batteryCriticalPercent,     1,   98,   "A battery at or below this percent is critical. Must stay below batteryLowPercent."},
            {"cpuMhz",                   &Settings::cpuMhz,                     0,   240,  "CPU speed in MHz, applied at the next restart: 0 = the device's default, 80, 160 or 240 (ESP32-C3: 80 or 160). Lower uses less power."},
            {"logRoutineRequests",       &Settings::logRoutineRequests,         0,   1,    "1 = log the web page's routine reads (GET info, state, settings, wifi, log). Off by default."},
            {"logLibraryLines",          &Settings::logLibraryLines,            0,   1,    "1 = the serial monitor and web log also carry library and ESP-IDF lines; 0 = left out. The firmware's own lines always appear."},
        };

        constexpr size_t kFieldCount = sizeof(kSettingFields) / sizeof(kSettingFields[0]);

        bool BuildKey(char* buffer, const size_t size, const char* name)
        {
            const int written = std::snprintf(buffer, size, "set.%s", name);
            return written > 0 && static_cast<size_t>(written) < size;
        }
    }

    size_t SettingFieldCount()
    {
        return kFieldCount;
    }

    const SettingField& SettingFieldAt(const size_t index)
    {
        return kSettingFields[index];
    }

    const SettingField* FindSettingField(const char* name)
    {
        if (name == nullptr) return nullptr;

        for (const auto& field : kSettingFields)
            if (std::strcmp(field.name, name) == 0) return &field;

        return nullptr;
    }

    bool GetSetting(const Settings& settings, const char* name, int64_t& value)
    {
        const SettingField* field = FindSettingField(name);
        if (field == nullptr) return false;

        value = settings.*(field->member);
        return true;
    }

    bool IsConsistent(const Settings& settings)
    {
        return settings.criticalLevelCm < settings.minLevelCm &&
               settings.minLevelCm < settings.heightCm &&
               settings.remotePollS < settings.remoteTimeoutS &&
               settings.batteryCriticalPercent < settings.batteryLowPercent &&
               (settings.cpuMhz == 0 || settings.cpuMhz == 80 || settings.cpuMhz == 160 || settings.cpuMhz == 240) &&
               (settings.pumpMode != PumpDrive::XkcAndLevel || (settings.xkcLowCm > 0 && settings.xkcLowCm < settings.xkcHighCm));
    }

    bool AssignSetting(Settings& settings, const char* name, const int64_t value)
    {
        const SettingField* field = FindSettingField(name);
        if (field == nullptr || value < field->min || value > field->max) return false;
        settings.*(field->member) = static_cast<int32_t>(value);
        return true;
    }

    uint32_t SettingsRevision(const Settings& settings)
    {
        uint32_t hash = 2166136261u;            // FNV-1a over every value, in table order
        for (const auto& field : kSettingFields)
        {
            const uint32_t value = static_cast<uint32_t>(settings.*(field.member));
            for (int shift = 0; shift < 32; shift += 8)
            {
                hash ^= (value >> shift) & 0xFFu;
                hash *= 16777619u;
            }
        }
        return hash == 0 ? 1 : hash;
    }

    SettingResult SetSettings(Settings& settings, const SettingUpdate* updates, const size_t count)
    {
        Settings candidate = settings;

        for (size_t i = 0; i < count; ++i)
        {
            const SettingField* field = FindSettingField(updates[i].name);
            if (field == nullptr) return SettingResult::UnknownField;
            if (updates[i].value < field->min || updates[i].value > field->max) return SettingResult::OutOfRange;

            candidate.*(field->member) = static_cast<int32_t>(updates[i].value);
        }

        if (!IsConsistent(candidate)) return SettingResult::Inconsistent;

        settings = candidate;
        return SettingResult::Ok;
    }

    SettingResult SetSetting(Settings& settings, const char* name, const int64_t value)
    {
        const SettingUpdate update{name, value};
        return SetSettings(settings, &update, 1);
    }

    bool SaveSettings(IStore& store, const Settings& settings)
    {
        bool ok = true;
        char key[48];

        for (const auto& field : kSettingFields)
        {
            if (!BuildKey(key, sizeof(key), field.name) || !store.SetI64(key, settings.*(field.member)))
                ok = false;
        }

        return ok && store.Commit();
    }

    void LoadSettings(const IStore& store, Settings& settings)
    {
        Settings candidate = settings;
        char key[48];

        for (const auto& field : kSettingFields)
        {
            int64_t value = 0;
            if (!BuildKey(key, sizeof(key), field.name) || !store.GetI64(key, value)) continue;
            if (value < field.min || value > field.max) continue;

            candidate.*(field.member) = static_cast<int32_t>(value);
        }

        // A device that saved the old on/off setting keeps what it chose: automatic was the XKC sensors.
        int64_t chosen = 0, legacy = 0;
        if (!store.GetI64("set.pumpMode", chosen) && store.GetI64("set.pumpAutomatic", legacy))
            candidate.pumpMode = legacy != 0 ? PumpDrive::Xkc : PumpDrive::Manual;

        // A device that saved a short remoteTimeoutS before remotePollS existed must not lose all its settings for it.
        if (candidate.remotePollS >= candidate.remoteTimeoutS) candidate.remotePollS = std::max<int32_t>(1, candidate.remoteTimeoutS - 1);

        // A device that saved the XKC and Level mode before the XKC heights existed goes back to the XKC mode (what it did before) until they are set.
        if (candidate.pumpMode == PumpDrive::XkcAndLevel && !(candidate.xkcLowCm > 0 && candidate.xkcLowCm < candidate.xkcHighCm))
            candidate.pumpMode = PumpDrive::Xkc;

        if (IsConsistent(candidate)) settings = candidate;
    }

    PumpConfig PumpConfigFrom(const Settings& settings)
    {
        PumpConfig config;
        config.minRunTimeS         = settings.pumpMinRunS;
        config.minRestartIntervalS = settings.pumpMinRestartS;
        config.maxOnTimeS          = static_cast<uint32_t>(settings.pumpMaxTimeOnM) * 60;
        config.cooldownS           = static_cast<uint32_t>(settings.pumpCooldownTimeM) * 60;
        return config;
    }

    float MaxLevelCm(const Settings& settings, const SensorRange& range)
    {
        const float closest = range.minDistanceCm + static_cast<float>(settings.distanceMarginCm);
        return std::max(0.0f, static_cast<float>(settings.heightCm) - closest);
    }

    float LevelFromDistanceCm(const float distanceCm, const Settings& settings, const SensorRange& range)
    {
        const float level = static_cast<float>(settings.heightCm) - (distanceCm + settings.filteredDistanceOffsetCm);
        return std::clamp(level, 0.0f, MaxLevelCm(settings, range));
    }
}
