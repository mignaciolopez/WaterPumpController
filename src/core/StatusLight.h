#pragma once

#include "core/PumpController.h"

namespace CE::Core
{
    /// GreenBlue and GreenRed are not single colours: with a Breathe effect the LED fades from green to the other colour and back.
    enum class LedColor : uint8_t { Off, Green, Yellow, Red, GreenBlue, GreenRed };

    enum class LedEffect : uint8_t
    {
        Steady,
        Blink,        // 1 per second
        FastBlink,    // 4 per second
        Breathe,      // fades in and out slowly (3 s)
        BreatheFast   // fades in and out quickly (1.5 s)
    };

    /// A colour and how it is shown.
    struct LedPattern
    {
        LedColor color = LedColor::Off;
        LedEffect effect = LedEffect::Steady;

        bool operator==(const LedPattern& other) const { return color == other.color && effect == other.effect; }
    };

    /// What decides the status LED.
    struct StatusInputs
    {
        bool hasNetwork = true;         // false for a device without WiFi: then WiFi and the clock are not waited for
        bool wifiUp = false;
        bool clockSynced = false;
        bool uploading = false;         // a firmware file is arriving
        bool restarting = false;        // the firmware is installed and the device is about to restart into it
        bool testingFirmware = false;   // a freshly installed firmware is in its test period
        PumpFault pumpFault = PumpFault::None;
        bool systemFault = false;       // storage unavailable, memory corruption...
        bool linkLost = false;          // the sensor node has not answered for longer than the timeout
        bool distanceMissing = false;   // the level has been unknown for levelLostStopS seconds (the sensor's or the sensor node's)
        bool weatherMissing = false;    // the device has a weather sensor and it has no valid reading
        bool xkcMissing = false;        // an XKC sensor of this device has not been confirmed
        bool nodeDataMissing = false;   // the sensor node link is up (or not yet timed out) but a value it should give is missing
        bool startupGrace = false;      // just started: sensors have not had time to give their first readings
        bool pumpOn = false;
    };

    /// In priority order:
    ///   Red, steady               a fault: the level sensors disagree, the water level mode has had no level for too long, storage /
    ///                             memory failed, or the sensor node is lost
    ///   Yellow, fast blinking     a firmware file is arriving
    ///   Yellow, blinking          the firmware is installed and the device is restarting into it
    ///   Yellow, breathing         the new firmware is being tested
    ///   Yellow, steady            not ready: starting, no WiFi, the clock is not set yet
    ///   Green <-> red, breathing fast  a sensor has no data (distance, weather or XKC; for the sensor node's, at once)
    ///   Green <-> blue, breathing all fine and the pump is running
    ///   Green, steady             all fine
    /// Waiting for the clock is "not ready" (yellow), not a fault.
    inline LedPattern DecideLed(const StatusInputs& in)
    {
        if (in.systemFault || in.linkLost || in.pumpFault == PumpFault::SensorInconsistent || in.pumpFault == PumpFault::NoLevel ||
            in.pumpFault == PumpFault::PumpDry)
            return {LedColor::Red, LedEffect::Steady};
        if (in.uploading) return {LedColor::Yellow, LedEffect::FastBlink};
        if (in.restarting) return {LedColor::Yellow, LedEffect::Blink};
        if (in.testingFirmware) return {LedColor::Yellow, LedEffect::Breathe};
        if (in.hasNetwork && (!in.wifiUp || !in.clockSynced)) return {LedColor::Yellow, LedEffect::Steady};
        // What the sensor node should give is missing: said at once. A sensor of this device only after the startup grace period.
        if (in.nodeDataMissing || (!in.startupGrace && (in.distanceMissing || in.weatherMissing || in.xkcMissing)))
            return {LedColor::GreenRed, LedEffect::BreatheFast};
        if (in.pumpOn) return {LedColor::GreenBlue, LedEffect::Breathe};
        return {LedColor::Green, LedEffect::Steady};
    }
}
