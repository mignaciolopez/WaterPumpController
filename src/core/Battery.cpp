#include "core/Battery.h"

namespace CE::Core
{
    namespace
    {
        struct Point
        {
            int32_t mv;
            int32_t percent;
        };

        // From the full cell down.
        constexpr Point kCurve[] = {{4200, 100}, {3950, 75}, {3800, 50}, {3700, 25}, {3500, 5}, {3300, 0}};
        constexpr size_t kPoints = sizeof(kCurve) / sizeof(kCurve[0]);
    }

    const char* BatteryStatusName(const BatteryStatus status)
    {
        switch (status)
        {
            case BatteryStatus::Unknown:      return "unknown";
            case BatteryStatus::NotConnected: return "none";
            case BatteryStatus::Ok:           return "ok";
            case BatteryStatus::Low:          return "low";
            case BatteryStatus::Critical:     return "critical";
        }
        return "unknown";
    }

    int32_t LiIonPercent(const int32_t mv)
    {
        if (mv >= kCurve[0].mv) return 100;
        if (mv <= kCurve[kPoints - 1].mv) return 0;

        for (size_t i = 1; i < kPoints; ++i)
        {
            if (mv >= kCurve[i].mv)
            {
                const Point& high = kCurve[i - 1];
                const Point& low = kCurve[i];
                // Linear between the two points, rounded to the nearest percent.
                const int32_t span = high.mv - low.mv;
                const int32_t rise = (mv - low.mv) * (high.percent - low.percent);
                return low.percent + (rise + span / 2) / span;
            }
        }
        return 0;
    }

    BatteryState EvaluateBattery(const int32_t rawMv, const Settings& settings)
    {
        BatteryState state;
        state.known = true;
        state.mv = rawMv + settings.batteryCalibrationMv;
        state.connected = state.mv >= kNoBatteryBelowMv && state.mv <= kNoBatteryAboveMv;

        if (!state.connected)
        {
            state.status = BatteryStatus::NotConnected;
            return state;
        }

        state.percent = LiIonPercent(state.mv);
        if (state.percent <= settings.batteryCriticalPercent) state.status = BatteryStatus::Critical;
        else if (state.percent <= settings.batteryLowPercent) state.status = BatteryStatus::Low;
        else state.status = BatteryStatus::Ok;
        return state;
    }
}
