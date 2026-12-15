#pragma once

#include <atomic>
#include <cstdint>

#include "core/ports/IBatteryMeter.h"

namespace CE::Adapters
{
    /// The battery on an ADC pin through a voltage divider (battery + - R1 - pin - R2 - GND): the pin sees the battery voltage
    /// divided by `dividerRatio` ((R1 + R2) / R2: 2.0 for two equal resistors). Use an ADC1 pin: ADC2 does not work with WiFi on.
    /// Each reading is the average of several samples, in millivolts as the chip's own calibration gives them.
    class AdcBattery final : public Core::IBatteryMeter
    {
    public:
        AdcBattery(uint8_t pin, float dividerRatio);

        void Begin();

        /// How many ADC samples each reading averages (the setting batterySamples). Safe to call from any task.
        void SetSamples(const int samples) { _samples = samples < 1 ? 1 : samples; }
        bool ReadMv(int32_t& mv) override;

    private:
        uint8_t _pin;
        float _ratio;
        std::atomic<int> _samples{16};
    };
}
