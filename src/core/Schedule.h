#pragma once

#include <cstdint>

namespace CE::Core
{
    /// How long to wait before the next reading of a sensor: its normal period, or the shorter retry period while its
    /// last reading failed (so that a fault clears quickly once the sensor works again). The normal period is never
    /// made longer.
    inline uint32_t NextReadingPeriodMs(const bool lastReadingOk, const uint32_t normalMs, const uint32_t retryMs)
    {
        return lastReadingOk || retryMs >= normalMs ? normalMs : retryMs;
    }

    /// True when at least `periodMs` have passed since `lastMs`. Works across the wrap-around of a 32-bit
    /// millisecond counter (about every 49 days) as long as the period is under about 24 days.
    inline bool PeriodElapsed(const uint32_t nowMs, const uint32_t lastMs, const uint32_t periodMs)
    {
        return static_cast<uint32_t>(nowMs - lastMs) >= periodMs;
    }
}
