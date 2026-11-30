#include "core/Settings.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace CE::Core
{
    namespace
    {
        constexpr SettingField kSettingFields[] = {
            {"heightCm",                  &Settings::heightCm,                 20,  450,  "Distance from the distance sensor down to the bottom of the empty tank, in cm. The reported level is heightCm minus the measured distance."},
            {"criticalLevelCm",           &Settings::criticalLevelCm,          0,   450,  "Currently unused (night mode is off). Must stay below minLevelCm."},
            {"minLevelCm",                &Settings::minLevelCm,               0,   450,  "Currently unused. Must stay above criticalLevelCm."},
            {"distanceMarginCm",          &Settings::distanceMarginCm,         0,   15,   "Distance to keep from the closest distance the sensor can read (3 cm for the A02YYUW), so it still reads before reaching its limit. The tank is 100 % full at heightCm minus that distance minus this margin."},
            {"filteredDistanceOffsetCm",  &Settings::filteredDistanceOffsetCm, 0,   100,  "Added to the measured distance before the level is computed, in cm."},
            {"radarDelayS",               &Settings::radarDelayS,              1,   3600, "Seconds between distance readings."},
            {"medianWindow",              &Settings::medianWindow,             1,   15,   "Number of distance readings the median is taken over."},
            {"weatherDelayS",             &Settings::weatherDelayS,            2,   3600, "Seconds between temperature and humidity readings (a DHT sensor needs at least 2)."},
            {"pumpMinRunS",               &Settings::pumpMinRunS,              0,   600,  "Minimum seconds the pump runs before a stop request is accepted."},
            {"pumpMinRestartS",           &Settings::pumpMinRestartS,          0,   600,  "Minimum seconds the pump stays off before it may start again."},
            {"pumpMaxTimeOnM",            &Settings::pumpMaxTimeOnM,           1,   240,  "Longest continuous run in minutes; then the pump is stopped and put on cooldown."},
            {"pumpCooldownTimeM",         &Settings::pumpCooldownTimeM,        1,   1440, "Minutes the pump is locked out after a maximum-run stop."},
            {"pumpAutomatic",             &Settings::pumpAutomatic,            0,   1,    "1 = the XKC level sensors start and stop the pump by themselves; 0 = the pump is started only by hand (the high sensor and the time limits still stop it). Without both sensors the pump is manual whatever this says."},
            {"nightStartHour",            &Settings::nightStartHour,           0,   23,   "Currently unused (night mode is off). Local hour."},
            {"nightEndHour",              &Settings::nightEndHour,             0,   23,   "Currently unused (night mode is off). Local hour."},
            {"utcOffsetHours",            &Settings::utcOffsetHours,           -12, 14,   "Local time = UTC + this offset, in whole hours (-3 = Argentina). No daylight saving."},
            {"xkcConfirmS",               &Settings::xkcConfirmS,              0,   60,   "Seconds a level sensor (XKC_Y23) must read the same before the pump reacts: a shorter glitch is ignored. 0 = react at once."},
            {"remoteTimeoutS",            &Settings::remoteTimeoutS,           2,   120,  "Seconds without fresh data from the sensor node before its sensors count as lost: the pump is stopped and kept off, and the widgets show the last values with a spinner."},
            {"watchdogDelayS",            &Settings::watchdogDelayS,           10,  3600, "Seconds between network checks (a ping to the router)."},
            {"maxReconnects",             &Settings::maxReconnects,            1,   100,  "Failed reconnect rounds in a row before the board restarts."},
            {"logRoutineRequests",        &Settings::logRoutineRequests,       0,   1,    "1 = write a log line for the web page's routine reads (GET info, state, settings, wifi and log, repeated every few seconds), so it is off by default."},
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
               settings.minLevelCm < settings.heightCm;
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
