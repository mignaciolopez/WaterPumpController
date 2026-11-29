#include "core/ConfirmedFloatSwitch.h"

#include <cstdio>

namespace CE::Core
{
    namespace
    {
        const char* StateText(const bool detectingWater)
        {
            return detectingWater ? "water detected" : "no water";
        }
    }

    void ConfirmedFloatSwitch::LogMessage(const char* text) const
    {
        _log.Log(LogLevel::Info, _raw.Name(), text);
    }

    void ConfirmedFloatSwitch::Update(const uint32_t nowMs)
    {
        const bool reading = _raw.IsDetectingWater();

        if (!_candidate.has_value() || *_candidate != reading)
        {
            // The reading changed. If the previous one had not been confirmed yet, it was a glitch.
            if (_candidate.has_value() && _accepted.has_value() && *_candidate != *_accepted && reading == *_accepted)
            {
                char message[96];
                std::snprintf(message, sizeof message, "reading went back to %s after %u ms: ignored", StateText(reading),
                              static_cast<unsigned>(nowMs - _candidateSinceMs));
                LogMessage(message);
            }

            _candidate = reading;
            _candidateSinceMs = nowMs;

            if (_confirmMs > 0 && (!_accepted.has_value() || *_accepted != reading))
            {
                char message[96];
                std::snprintf(message, sizeof message, "reads %s; waiting %u s before acting on it", StateText(reading),
                              static_cast<unsigned>((_confirmMs + 999) / 1000));
                LogMessage(message);
            }
        }

        if ((!_accepted.has_value() || *_accepted != *_candidate) &&
            static_cast<uint32_t>(nowMs - _candidateSinceMs) >= _confirmMs)
            _accepted = _candidate;
    }
}
