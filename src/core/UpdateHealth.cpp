#include "core/UpdateHealth.h"

namespace CE::Core
{
    const char* HealthFailureText(const HealthFailure failure)
    {
        switch (failure)
        {
            case HealthFailure::None:        return "";
            case HealthFailure::NoWifi:      return "WiFi did not connect";
            case HealthFailure::NoClock:     return "the clock did not synchronize";
            case HealthFailure::WifiLost:    return "WiFi was lost and did not come back";
            case HealthFailure::LoopStalled: return "the control task stopped running";
            case HealthFailure::LowMemory:   return "free memory ran too low";
            case HealthFailure::Crashed:     return "it crashed or restarted before it passed its tests";
        }
        return "";
    }

    HealthVerdict UpdateHealth::Tick(const HealthInputs& in)
    {
        ++_elapsed;

        const auto fail = [](const HealthFailure why) { return HealthVerdict{HealthResult::Failed, why}; };

        if (in.loopStalledS > _config.loopStallLimitS) return fail(HealthFailure::LoopStalled);
        if (in.freeHeap < _config.minFreeHeap) return fail(HealthFailure::LowMemory);

        if (in.wifiUp)
        {
            _wifiWasUp = true;
            _wifiDownS = 0;
        }
        else if (_wifiWasUp && ++_wifiDownS > _config.wifiLostLimitS)
        {
            return fail(HealthFailure::WifiLost);
        }

        if (in.clockSynced) _clockWasSynced = true;

        if (_elapsed >= _config.connectDeadlineS)
        {
            if (!_wifiWasUp) return fail(HealthFailure::NoWifi);
            if (!_clockWasSynced) return fail(HealthFailure::NoClock);
        }

        if (_elapsed >= _config.testSeconds && _wifiWasUp && _clockWasSynced && in.wifiUp)
            return {HealthResult::Healthy, HealthFailure::None};

        return {};
    }
}
