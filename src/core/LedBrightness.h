#pragma once

#include <cstdint>

#include "core/Settings.h"
#include "core/rules/Rules.h"

namespace CE::Core
{
    /// How bright the RGB LED is, in percent: `percent` for everything it shows, `alertPercent` for the red of a fault (see LedColor::Red).
    struct LedLevels
    {
        uint8_t percent = 100;
        uint8_t alertPercent = 100;
    };

    /// The day brightness (ledDayPercent), or the night one (ledNightPercent) during the pump's night hours (nightStartHour..nightEndHour,
    /// local time). While the clock is not set it is day. A fault is never hidden: it is shown at the day brightness, and at full brightness
    /// when the day brightness is 0.
    inline LedLevels LedLevelsFor(const Settings& settings, const bool clockSynced, const int localHour)
    {
        const bool night = clockSynced && IsNightHour(localHour, settings.nightStartHour, settings.nightEndHour);

        LedLevels levels;
        levels.percent = static_cast<uint8_t>(night ? settings.ledNightPercent : settings.ledDayPercent);
        levels.alertPercent = static_cast<uint8_t>(settings.ledDayPercent == 0 ? 100 : settings.ledDayPercent);
        return levels;
    }
}
