#pragma once

#include "core/StatusLight.h"

namespace CE::Core
{
    /// One LED that can show a few colours, steady or blinking.
    class IStatusLed
    {
    public:
        virtual ~IStatusLed() = default;

        /// Call often (the control loop does, every 250 ms): a blinking pattern needs it to keep time.
        virtual void Show(LedPattern pattern) = 0;

        /// How bright everything is, in percent (0..100), and how bright the red of a fault is (LedColor::Red). Safe to call from any task.
        virtual void SetBrightness(uint8_t percent, uint8_t alertPercent) = 0;
    };
}
