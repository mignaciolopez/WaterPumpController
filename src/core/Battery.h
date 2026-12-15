#pragma once

#include <cstdint>

#include "core/Settings.h"

namespace CE::Core
{
    enum class BatteryStatus : uint8_t
    {
        Unknown,        // no reading yet
        NotConnected,   // the voltage is too low or too high for a cell: nothing is wired to the pin (a pin left floating reads high)
        Ok,
        Low,            // at or below batteryLowPercent
        Critical        // at or below batteryCriticalPercent
    };

    /// Wire name: "unknown", "none", "ok", "low", "critical".
    const char* BatteryStatusName(BatteryStatus status);

    /// What the device knows about its battery (one cell: LiPo, LiFePO4 or a custom curve).
    struct BatteryState
    {
        bool known = false;              // a reading exists
        bool connected = false;          // the voltage looks like a battery (from kNoBatteryBelowMv to kNoBatteryAboveMv)
        int32_t mv = 0;                  // the battery voltage in millivolts, calibration included
        int32_t percent = 0;             // 0..100, from the curve of the battery type (0 while not connected)
        BatteryStatus status = BatteryStatus::Unknown;
    };

    /// Below this a pin wired to a divider with no battery behind it, or one that floats, reads: there is no battery.
    inline constexpr int32_t kNoBatteryBelowMv = 2000;

    /// Above this no 1S Li-ion cell can be: a pin left floating (the chip's own pull-up holds it high), or a pin wired to the wrong place.
    inline constexpr int32_t kNoBatteryAboveMv = 4800;

    /// The voltage (mV) at 100 %, 75 %, 50 %, 25 %, 5 % and 0 % of a cell resting at that voltage. Between the points the charge goes in straight
    /// lines, which is closer to the real charge than one straight line from empty to full.
    struct BatteryCurve
    {
        int32_t mv[6];
    };

    /// The curve of the setting batteryType: LiPo (4.20 V = 100 %, 3.95 = 75, 3.80 = 50, 3.70 = 25, 3.50 = 5, 3.30 = 0), LiFePO4 (3.60, 3.33, 3.30,
    /// 3.25, 3.10, 2.80: typical resting values, the curve is very flat) or the six custom voltages of the settings.
    BatteryCurve CurveFor(const Settings& settings);

    /// Charge in percent (0..100) of a cell resting at this voltage, on that curve.
    int32_t BatteryPercent(int32_t mv, const BatteryCurve& curve);

    /// The same for a 1S Li-ion/LiPo cell (the LiPo curve).
    int32_t LiIonPercent(int32_t mv);

    /// A reading (the voltage before the calibration) turned into the state, using the calibration and the thresholds of the settings.
    BatteryState EvaluateBattery(int32_t rawMv, const Settings& settings);
}
