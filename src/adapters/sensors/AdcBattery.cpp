#include "adapters/sensors/AdcBattery.h"

#include <Arduino.h>

namespace CE::Adapters
{
    namespace
    {
        constexpr int kSamples = 16;
    }

    AdcBattery::AdcBattery(const uint8_t pin, const float dividerRatio) : _pin(pin), _ratio(dividerRatio)
    {
    }

    void AdcBattery::Begin()
    {
        pinMode(_pin, INPUT);
        analogSetPinAttenuation(_pin, ADC_11db);   // up to about 3.1 V on the pin
    }

    bool AdcBattery::ReadMv(int32_t& mv)
    {
        uint32_t sum = 0;
        for (int i = 0; i < kSamples; ++i)
        {
            sum += analogReadMilliVolts(_pin);
            delayMicroseconds(200);
        }
        mv = static_cast<int32_t>(static_cast<float>(sum) / kSamples * _ratio + 0.5f);
        return true;
    }
}
