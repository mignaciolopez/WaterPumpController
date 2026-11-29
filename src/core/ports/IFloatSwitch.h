#pragma once

namespace CE::Core
{
    /// A binary water-presence sensor (float switch, XKC_Y23...).
    class IFloatSwitch
    {
    public:
        virtual ~IFloatSwitch() = default;

        /// The device's own name, used in its log lines.
        virtual const char* Name() const = 0;

        /// True when the sensor is submerged / detects water.
        virtual bool IsDetectingWater() const = 0;
    };
}
