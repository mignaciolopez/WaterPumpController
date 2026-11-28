#pragma once

#include "core/PumpController.h"

namespace CE::Core
{
    enum class LedColor : uint8_t { Off, Blue, Green, Red };

    /// What decides the colour of the status LED.
    struct StatusInputs
    {
        bool wifiUp = false;
        bool clockSynced = false;
        bool updating = false;          // a firmware file is arriving, or the device is about to restart into it
        bool testingFirmware = false;   // a freshly installed firmware is in its test period
        PumpFault pumpFault = PumpFault::None;
        bool systemFault = false;       // storage unavailable, sensor failed to start, memory corruption...
    };

    /// Red: any fault. Blue: not ready yet (starting, no WiFi, clock not set, updating). Green: all fine.
    /// A fault wins over everything. Waiting for the clock is not a fault of the device: it is "not ready" (blue).
    inline LedColor DecideLed(const StatusInputs& in)
    {
        if (in.systemFault || in.pumpFault == PumpFault::SensorInconsistent) return LedColor::Red;
        if (in.updating || in.testingFirmware || !in.wifiUp || !in.clockSynced) return LedColor::Blue;
        return LedColor::Green;
    }
}
