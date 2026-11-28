#pragma once

#include <Arduino.h>

#include "core/ports/IStatusLed.h"

namespace CE::Adapters
{
    /// One RGB LED on three GPIO pins (each through its own resistor). Pure colours only: each channel is on or off.
    /// A pin of kNoPin leaves that colour out. With a common-anode LED the levels are inverted.
    class RgbLed final : public Core::IStatusLed
    {
    public:
        static constexpr uint8_t kNoPin = 255;

        RgbLed(uint8_t redPin, uint8_t greenPin, uint8_t bluePin, bool commonAnode);

        /// Configures the pins and shows blue (the device is starting).
        void Begin();

        void Show(Core::LedPattern pattern) override;

    private:
        void Write(uint8_t pin, bool on) const;

        uint8_t _red;
        uint8_t _green;
        uint8_t _blue;
        bool _commonAnode;
        static constexpr uint32_t kBlinkHalfPeriodMs = 500;   // one blink per second

        Core::LedColor _shown = Core::LedColor::Off;   // what the pins show now
    };
}
