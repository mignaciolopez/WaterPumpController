#pragma once

#include <Arduino.h>

#include "core/ports/IStatusLed.h"

namespace CE::Adapters
{
    /// One RGB LED on three GPIO pins, each through its own resistor, dimmed with PWM so colours can be mixed
    /// (yellow = red + some green). A pin of kNoPin leaves that colour out. With a common-anode LED the levels are inverted.
    class RgbLed final : public Core::IStatusLed
    {
    public:
        static constexpr uint8_t kNoPin = 255;

        /// `yellowGreen` (0..255): how much green is mixed into red to make yellow. Green LEDs are much brighter
        /// than red ones, so a full-strength green would look green: lower it until the yellow looks yellow.
        RgbLed(uint8_t redPin, uint8_t greenPin, uint8_t bluePin, bool commonAnode, uint8_t yellowGreen);

        /// Configures the pins and shows blue (the device is starting).
        void Begin();

        void Show(Core::LedPattern pattern) override;

    private:
        struct Mix { uint8_t red, green, blue; };

        static constexpr uint8_t kRedChannel = 0;     // LEDC channels (0..15) used by the three colours
        static constexpr uint8_t kGreenChannel = 1;
        static constexpr uint8_t kBlueChannel = 2;
        static constexpr uint32_t kPwmHz = 5000;      // fast enough to look steady, and to not show up on a camera
        static constexpr uint8_t kPwmBits = 8;
        static constexpr uint32_t kBlinkHalfPeriodMs = 500;   // one blink per second

        Mix MixOf(Core::LedColor color) const;
        void Write(uint8_t pin, uint8_t channel, uint8_t level) const;

        uint8_t _red;
        uint8_t _green;
        uint8_t _blue;
        bool _commonAnode;
        uint8_t _yellowGreen;

        Core::LedColor _shown = Core::LedColor::Off;   // what the pins show now
        bool _hasShown = false;
    };
}
