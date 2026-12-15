#pragma once

#include <Arduino.h>

#include "core/ports/ISwitch.h"

namespace CE::Adapters
{
    /// Relay on a GPIO pin, active HIGH.
    class RelaySwitch final : public Core::ISwitch
    {
    public:
        explicit RelaySwitch(byte pin);

        /// Configures the pin and makes sure the relay is off.
        void Begin();

        [[nodiscard]] const char* Name() const override { return "Relay"; }
        void Set(bool on) override;
        [[nodiscard]] bool IsOn() const override;   // reads the pin: no remembered state

    private:
        byte _pin;
    };
}
