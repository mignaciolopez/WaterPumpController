#pragma once

namespace CE::Core
{
    /// A binary water-presence sensor (float switch, XKC_Y23...).
    class IFloatSwitch
    {
    public:
        virtual ~IFloatSwitch() = default;

        /// The device's own name, used in its log lines.
        [[nodiscard]] virtual const char* Name() const = 0;

        /// False while the state is not yet confirmed (see ConfirmedFloatSwitch): nothing may act on it then.
        /// No default on purpose: every sensor says for itself whether what it reports can be acted on.
        [[nodiscard]] virtual bool IsKnown() const = 0;

        /// True while the sensor already sees water but has not held it for the confirmation time yet (see
        /// ConfirmedFloatSwitch): the water is approaching, and the state has not changed. No default on purpose.
        [[nodiscard]] virtual bool IsWaterApproaching() const = 0;

        /// True while the sensor no longer sees water but has not held that for the confirmation time yet: the water is
        /// leaving, and the state ("water") has not changed. No default on purpose.
        [[nodiscard]] virtual bool IsWaterLeaving() const = 0;

        /// True when the sensor is submerged / detects water.
        [[nodiscard]] virtual bool IsDetectingWater() const = 0;
    };
}
