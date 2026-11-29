#pragma once

#include <cstdint>

namespace CE::Core
{
    /// True when at least `periodMs` have passed since `lastMs`. Works across the wrap-around of a 32-bit
    /// millisecond counter (about every 49 days) as long as the period is under about 24 days.
    inline bool PeriodElapsed(const uint32_t nowMs, const uint32_t lastMs, const uint32_t periodMs)
    {
        return static_cast<uint32_t>(nowMs - lastMs) >= periodMs;
    }
}
