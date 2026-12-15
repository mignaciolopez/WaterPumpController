#pragma once

#include <Arduino.h>

#include <string>

#include "core/ports/IFloatSwitch.h"
#include "core/ports/ILog.h"

namespace CE::Adapters
{
    /// XKC_Y23 contactless level sensor on a GPIO pin (input with pull-up; LOW = water detected).
    ///
    /// The sensor has its own name ("XKC_Y23 Low" or "XKC_Y23 High"), which is what the log lines about it carry, and it
    /// logs what the pin reads at setup. It never remembers or assumes a state: every call reads the pin.
    class XKC_Y23 final : public Core::IFloatSwitch
    {
    public:
        /// `role` tells the two sensors apart in the log: "Low" or "High".
        XKC_Y23(byte pin, const char* role, Core::ILog& log);

        /// Sets up the pin and logs what it reads right away (digitalRead(pin) == LOW).
        void Begin();

        [[nodiscard]] const char* Name() const override { return _name.c_str(); }
        /// Always true: every call reads the pin, so what it reports is a real reading, never a remembered one.
        [[nodiscard]] bool IsKnown() const override { return true; }
        /// Always false: a raw reading is not confirmed by anything, so nothing is pending (the confirmation time is
        /// applied by ConfirmedFloatSwitch around it).
        [[nodiscard]] bool IsWaterApproaching() const override { return false; }
        [[nodiscard]] bool IsWaterLeaving() const override { return false; }
        [[nodiscard]] bool IsDetectingWater() const override;

    private:
        byte _pin;
        std::string _name;
        Core::ILog& _log;
    };
}
