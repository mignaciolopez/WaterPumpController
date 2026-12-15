#include "core/Battery.h"

namespace CE::Core
{
    namespace
    {
        constexpr int32_t kPercents[6] = {100, 75, 50, 25, 5, 0};
        constexpr BatteryCurve kLiPo = {{4200, 3950, 3800, 3700, 3500, 3300}};
        constexpr BatteryCurve kLiFePO4 = {{3600, 3330, 3300, 3250, 3100, 2800}};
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

    BatteryCurve CurveFor(const Settings& settings)
    {
        switch (settings.batteryType)
        {
            case BatteryType::LiFePO4:
                return kLiFePO4;
            case BatteryType::Custom:
                return {{settings.batteryCustomMv100, settings.batteryCustomMv75, settings.batteryCustomMv50, settings.batteryCustomMv25,
                         settings.batteryCustomMv5, settings.batteryCustomMv0}};
            default:
                return kLiPo;
        }
    }

    int32_t BatteryPercent(const int32_t mv, const BatteryCurve& curve)
    {
        constexpr size_t kPoints = 6;
        if (mv >= curve.mv[0]) return 100;
        if (mv <= curve.mv[kPoints - 1]) return 0;

        for (size_t i = 1; i < kPoints; ++i)
        {
            if (mv >= curve.mv[i])
            {
                // Linear between the two points, rounded to the nearest percent.
                const int32_t span = curve.mv[i - 1] - curve.mv[i];
                const int32_t rise = (mv - curve.mv[i]) * (kPercents[i - 1] - kPercents[i]);
                return kPercents[i] + (rise + span / 2) / span;
            }
        }
        return 0;
    }

    int32_t LiIonPercent(const int32_t mv)
    {
        return BatteryPercent(mv, kLiPo);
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

        state.percent = BatteryPercent(state.mv, CurveFor(settings));
        if (state.percent <= settings.batteryCriticalPercent) state.status = BatteryStatus::Critical;
        else if (state.percent <= settings.batteryLowPercent) state.status = BatteryStatus::Low;
        else state.status = BatteryStatus::Ok;
        return state;
    }
}
