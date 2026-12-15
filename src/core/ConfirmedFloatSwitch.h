#pragma once

#include <cstdint>
#include <optional>

#include "core/ports/IFloatSwitch.h"
#include "core/ports/ILog.h"

namespace CE::Core
{
    /// Wraps a water switch so that a reading only counts once it has been the same for `confirmMs`: a glitch shorter
    /// than that changes nothing. Until the first reading has been confirmed, IsKnown() is false.
    ///
    /// The wrapper never invents a state: it only ever reports a reading the sensor really gave (while still unconfirmed,
    /// IsDetectingWater() passes the raw reading through, and IsKnown() says it is not to be acted on). Call Update()
    /// regularly with a millisecond counter; it reads the sensor once per call.
    class ConfirmedFloatSwitch final : public IFloatSwitch
    {
    public:
        ConfirmedFloatSwitch(IFloatSwitch& raw, ILog& log) : _raw(raw), _log(log) {}

        /// 0 = every reading counts at once.
        void SetConfirmMs(uint32_t confirmMs) { _confirmMs = confirmMs; }

        void Update(uint32_t nowMs);

        [[nodiscard]] const char* Name() const override { return _raw.Name(); }
        [[nodiscard]] bool IsKnown() const override { return _accepted.has_value(); }

        /// The confirmed state is "no water", but the sensor reads water now and is waiting out the confirmation time.
        [[nodiscard]] bool IsWaterApproaching() const override
        {
            return _accepted.has_value() && !*_accepted && _candidate.has_value() && *_candidate;
        }
        /// The confirmed state is "water", but the sensor reads no water now and is waiting out the confirmation time.
        [[nodiscard]] bool IsWaterLeaving() const override
        {
            return _accepted.has_value() && *_accepted && _candidate.has_value() && !*_candidate;
        }

        [[nodiscard]] bool IsDetectingWater() const override { return _accepted.has_value() ? *_accepted : _raw.IsDetectingWater(); }

    private:
        void LogMessage(const char* text) const;

        IFloatSwitch& _raw;
        ILog& _log;
        uint32_t _confirmMs = 0;

        std::optional<bool> _accepted;     // the confirmed state
        std::optional<bool> _candidate;    // what the sensor read last
        uint32_t _candidateSinceMs = 0;    // since when it has read that
    };
}
