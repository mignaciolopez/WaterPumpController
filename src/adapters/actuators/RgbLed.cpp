#include "adapters/actuators/RgbLed.h"

namespace CE::Adapters
{
    RgbLed::RgbLed(const uint8_t redPin, const uint8_t greenPin, const uint8_t bluePin, const bool commonAnode)
        : _red(redPin), _green(greenPin), _blue(bluePin), _commonAnode(commonAnode)
    {
    }

    void RgbLed::Begin()
    {
        for (const uint8_t pin : {_red, _green, _blue})
            if (pin != kNoPin) pinMode(pin, OUTPUT);

        _shown = Core::LedColor::Off;
        Show({Core::LedColor::Blue, false});
    }

    void RgbLed::Write(const uint8_t pin, const bool on) const
    {
        if (pin == kNoPin) return;
        digitalWrite(pin, on != _commonAnode ? HIGH : LOW);
    }

    void RgbLed::Show(const Core::LedPattern pattern)
    {
        // A blinking pattern is on for half a second, off for half a second, by the clock: it does not depend on how
        // often this is called, and it keeps the same rhythm when the colour changes.
        const bool lit = !pattern.blink || (millis() / kBlinkHalfPeriodMs) % 2 == 0;
        const Core::LedColor color = lit ? pattern.color : Core::LedColor::Off;

        if (color == _shown) return;   // the control loop calls this every cycle: write the pins only on a change
        _shown = color;

        Write(_red, color == Core::LedColor::Red);
        Write(_green, color == Core::LedColor::Green);
        Write(_blue, color == Core::LedColor::Blue);
    }
}
