#include "adapters/sensors/XKC_Y23.h"

#include <cstdio>

namespace CE::Adapters
{
    XKC_Y23::XKC_Y23(const byte pin, const char* role, Core::ILog& log)
        : _pin(pin), _name(std::string("XKC_Y23 ") + role), _log(log)
    {
    }

    void XKC_Y23::Begin()
    {
        pinMode(_pin, INPUT_PULLUP);
        delayMicroseconds(200);   // lets the pull-up settle

        // What the pin says at the very start: if the sensor needs time to wake up, this and the first change show it.
        const bool low = digitalRead(_pin) == LOW;
        char message[96];
        snprintf(message, sizeof message, "Setup on GPIO %u: digitalRead(pin) == LOW is %s (%s)", static_cast<unsigned>(_pin),
                 low ? "true" : "false", low ? "water detected" : "no water");
        _log.Log(Core::LogLevel::Info, _name.c_str(), message);
    }

    bool XKC_Y23::IsDetectingWater() const
    {
        return digitalRead(_pin) == LOW;
    }
}
