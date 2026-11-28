#pragma once

#include "core/StatusLight.h"

namespace CE::Core
{
    /// One LED that can show a few colours.
    class IStatusLed
    {
    public:
        virtual ~IStatusLed() = default;

        virtual void Show(LedColor color) = 0;
    };
}
