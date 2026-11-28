#include "adapters/actuators/RgbLed.h"

namespace CE::Adapters
{
    RgbLed::RgbLed(const uint8_t redPin, const uint8_t greenPin, const uint8_t bluePin, const bool commonAnode, const uint8_t yellowGreen)
        : _red(redPin), _green(greenPin), _blue(bluePin), _commonAnode(commonAnode), _yellowGreen(yellowGreen)
    {
    }

    void RgbLed::Begin()
    {
        const uint8_t pins[] = {_red, _green, _blue};
        for (uint8_t channel = 0; channel < 3; ++channel)
        {
            if (pins[channel] == kNoPin) continue;
            ledcSetup(channel, kPwmHz, kPwmBits);
            ledcAttachPin(pins[channel], channel);
        }

        _hasShown = false;
        Show({Core::LedColor::Blue, false});
    }

    RgbLed::Mix RgbLed::MixOf(const Core::LedColor color) const
    {
        switch (color)
        {
            case Core::LedColor::Red:    return {255, 0, 0};
            case Core::LedColor::Green:  return {0, 255, 0};
            case Core::LedColor::Blue:   return {0, 0, 255};
            case Core::LedColor::Yellow: return {255, _yellowGreen, 0};
            case Core::LedColor::Off:    break;
        }
        return {0, 0, 0};
    }

    void RgbLed::Write(const uint8_t pin, const uint8_t channel, const uint8_t level) const
    {
        if (pin == kNoPin) return;
        ledcWrite(channel, _commonAnode ? 255 - level : level);
    }

    void RgbLed::Show(const Core::LedPattern pattern)
    {
        // A blinking pattern is on for half a second, off for half a second, by the clock: it does not depend on how
        // often this is called, and it keeps the same rhythm when the colour changes.
        const bool lit = !pattern.blink || (millis() / kBlinkHalfPeriodMs) % 2 == 0;
        const Core::LedColor color = lit ? pattern.color : Core::LedColor::Off;

        if (_hasShown && color == _shown) return;   // called every cycle: write the pins only on a change
        _shown = color;
        _hasShown = true;

        const Mix mix = MixOf(color);
        Write(_red, kRedChannel, mix.red);
        Write(_green, kGreenChannel, mix.green);
        Write(_blue, kBlueChannel, mix.blue);
    }
}
