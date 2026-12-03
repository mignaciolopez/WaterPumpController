#pragma once

#include <cstdint>

namespace CE::Core
{
    /// Measures the voltage of the battery.
    class IBatteryMeter
    {
    public:
        virtual ~IBatteryMeter() = default;

        /// The battery voltage in millivolts (the divider already accounted for, no calibration). False when it cannot be read.
        virtual bool ReadMv(int32_t& mv) = 0;
    };
}
