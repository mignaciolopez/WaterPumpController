#pragma once

#include <cstdint>

namespace CE::Core
{
    /// The test that the pump is really moving water. The level just before the pump starts is the baseline; after the start, the next
    /// `readings` level readings are looked at (the ones the radar produces, or the ones the sensor node sends): the test passes as soon as one is
    /// higher than the baseline, and fails when all of them are not. A level is higher when it is above the baseline by at least 0.1 cm (what the
    /// protocol shows). Without a baseline (no level, or it was lost while the pump was off) or with 0 readings, nothing is tested.
    ///
    /// Free of hardware; the Controller feeds it and tells the PumpController what the verdict means.
    class PumpProof
    {
    public:
        enum class Verdict : uint8_t { Waiting, Passed, Failed };

        /// How many readings after the start are looked at (the setting pumpProveReadings). 0 turns the test off.
        void SetReadings(const uint32_t readings) { _readings = readings; }

        /// The pump has just started: begin counting, if there is a baseline.
        void PumpStarted();

        /// The pump has stopped (or failed) before the test ended: nothing is decided.
        void PumpStopped() { _active = false; }

        /// A new reading of the water level, in cm. While the pump is off it is the baseline; while the test runs it is one of the readings.
        Verdict OnLevel(float cm);

        /// The level is not known (no valid reading, the sensor node cannot be reached). While the pump is off the baseline is forgotten.
        void LevelUnknown()
        {
            if (!_active) _haveBaseline = false;
        }

        [[nodiscard]] bool Active() const { return _active; }

    private:
        static int32_t Tenth(const float cm) { return static_cast<int32_t>(cm * 10.0f + (cm < 0 ? -0.5f : 0.5f)); }

        uint32_t _readings = 0;
        bool _haveBaseline = false;
        int32_t _baselineTenths = 0;
        bool _active = false;
        uint32_t _seen = 0;
    };
}
