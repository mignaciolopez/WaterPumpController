#pragma once

#include "core/PumpController.h"

namespace CE::Core
{
    enum class LedColor : uint8_t { Off, Blue, Green, Yellow, Red };

    /// A colour, steady or blinking.
    struct LedPattern
    {
        LedColor color = LedColor::Off;
        bool blink = false;

        bool operator==(const LedPattern& other) const { return color == other.color && blink == other.blink; }
    };

    /// What decides the status LED.
    struct StatusInputs
    {
        bool wifiUp = false;
        bool clockSynced = false;
        bool updating = false;          // a firmware file is arriving, or the device is about to restart into it
        bool testingFirmware = false;   // a freshly installed firmware is in its test period
        PumpFault pumpFault = PumpFault::None;
        bool systemFault = false;       // storage unavailable, memory corruption...
        bool distanceMissing = false;   // no valid distance reading (the level is unknown)
        bool weatherMissing = false;    // the device has a weather sensor and it has no valid reading
        bool startupGrace = false;      // just started: sensors have not had time to give their first readings
        bool pumpOn = false;
    };

    /// In priority order:
    ///   Red, steady     a fault: the level sensors disagree, or storage / memory failed
    ///   Blue, blinking  firmware work: an update is arriving, or the new firmware is being tested
    ///   Blue, steady    not ready: starting, no WiFi, the clock is not set yet
    ///   Red, blinking   a sensor has no data (distance or weather), after the startup grace period
    ///   Yellow, steady  all fine and the pump is running
    ///   Green, steady   all fine
    /// Waiting for the clock is "not ready" (blue), not a fault.
    inline LedPattern DecideLed(const StatusInputs& in)
    {
        if (in.systemFault || in.pumpFault == PumpFault::SensorInconsistent) return {LedColor::Red, false};
        if (in.updating || in.testingFirmware) return {LedColor::Blue, true};
        if (!in.wifiUp || !in.clockSynced) return {LedColor::Blue, false};
        if (!in.startupGrace && (in.distanceMissing || in.weatherMissing)) return {LedColor::Red, true};
        if (in.pumpOn) return {LedColor::Yellow, false};
        return {LedColor::Green, false};
    }
}
