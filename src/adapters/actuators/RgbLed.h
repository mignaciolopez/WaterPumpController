#pragma once

#include <Arduino.h>

#include <atomic>

#include "core/ports/IStatusLed.h"

namespace CE::Adapters
{
    /// One RGB LED on three GPIO pins, each through its own resistor, dimmed with PWM so colours can be mixed
    /// (yellow = red + some green) and faded (breathing). A pin of kNoPin leaves that colour out. With a
    /// common-anode LED the levels are inverted.
    ///
    /// Show() only says what to show; a small task of its own keeps the blinking and the fading going, so they stay
    /// smooth however busy the control loop is.
    class RgbLed final : public Core::IStatusLed
    {
    public:
        static constexpr uint8_t kNoPin = 255;

        /// `yellowGreen` (0..255): how much green is mixed into red to make yellow. Green LEDs are much brighter
        /// than red ones, so a full-strength green would look green: lower it until the yellow looks yellow.
        RgbLed(uint8_t redPin, uint8_t greenPin, uint8_t bluePin, bool commonAnode, uint8_t yellowGreen);

        /// Configures the pins, shows yellow (the device is starting) and starts the LED task.
        void Begin();

        void Show(Core::LedPattern pattern) override;
        void SetBrightness(const uint8_t percent, const uint8_t alertPercent) override
        {
            _percent = percent > 100 ? 100 : percent;
            _alertPercent = alertPercent > 100 ? 100 : alertPercent;
        }

    private:
        struct Mix { uint8_t red, green, blue; };

        static constexpr uint8_t kRedChannel = 0;     // LEDC channels (0..15) used by the three colours
        static constexpr uint8_t kGreenChannel = 1;
        static constexpr uint8_t kBlueChannel = 2;
        static constexpr uint32_t kPwmHz = 5000;      // fast enough to look steady, and to not show up on a camera
        static constexpr uint8_t kPwmBits = 8;
        static constexpr uint32_t kBlinkHalfPeriodMs = 500;       // 1 blink per second
        static constexpr uint32_t kFastBlinkHalfPeriodMs = 125;   // 4 blinks per second
        static constexpr uint32_t kBreathePeriodMs = 3000;        // one slow fade in and out
        static constexpr uint32_t kBreatheFastPeriodMs = 1500;    // one fast fade in and out
        static constexpr uint32_t kTickMs = 20;                   // how often the LED task updates the pins

        static void Task(void* self);
        void Run();

        /// How bright (0..255) the pattern is at time `nowMs`.
        static uint8_t BrightnessAt(Core::LedEffect effect, uint32_t nowMs);

        /// 0..255..0 over `periodMs`: where a fade is at time `nowMs`.
        static uint8_t Triangle(uint32_t nowMs, uint32_t periodMs);
        [[nodiscard]] Mix MixOf(Core::LedColor color, uint8_t brightness) const;
        void Write(uint8_t pin, uint8_t channel, uint8_t level) const;

        uint8_t _red;
        uint8_t _green;
        uint8_t _blue;
        bool _commonAnode;
        uint8_t _yellowGreen;

        std::atomic<uint16_t> _pattern{0};   // colour in the low byte, effect in the high byte
        std::atomic<uint8_t> _percent{100};       // brightness of everything (the settings ledDayPercent / ledNightPercent)
        std::atomic<uint8_t> _alertPercent{100};  // brightness of the red of a fault
        bool _running = false;
    };
}
