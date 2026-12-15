#pragma once

#include <atomic>
#include <cstdint>

namespace CE::Core
{
    /// How often something is done: the idle pace while the pump is off, the active one while it is on (in seconds, as the settings say them),
    /// in milliseconds.
    inline uint32_t PaceMs(const bool active, const int32_t idleS, const int32_t activeS)
    {
        return static_cast<uint32_t>(active ? activeS : idleS) * 1000u;
    }

    /// How long the sensor node may stay silent before it counts as lost. The short, pump-on timeout applies only once an answer has come
    /// in since the pump went on: the last answer is as old as the idle pace allows, and the pump has not had the chance to be answered
    /// at the faster one yet.
    inline uint32_t RemoteTimeoutMs(const bool active, const bool answeredSinceActive, const int32_t idleS, const int32_t activeS)
    {
        return static_cast<uint32_t>(active && answeredSinceActive ? activeS : idleS) * 1000u;
    }

    /// A device that does not have the pump, but is asked by one that does (the sensor node), reads at the pump-on pace for as long as it
    /// keeps being asked. Each ask says for how long; 0 means the pump is off, back to idle at once; no ask for that long means the pump
    /// board is gone, and the device goes back to idle on its own. Safe to use from several tasks.
    class ActivityHold
    {
    public:
        void Ask(const uint32_t nowMs, const uint32_t holdMs)
        {
            _until = nowMs + holdMs;
            _on = holdMs != 0;
        }

        [[nodiscard]] bool Active(const uint32_t nowMs) const
        {
            return _on && static_cast<int32_t>(_until.load() - nowMs) > 0;     // the subtraction survives the timer wrapping around
        }

    private:
        std::atomic<uint32_t> _until{0};
        std::atomic<bool> _on{false};
    };
}
