#include "adapters/sensors/A02YYUW_PWM.h"

namespace CE::Adapters
{
    namespace
    {
        // The longest echo (4.5 m, there and back) lasts about 26 ms. Without a limit pulseIn waits a full second when
        // nothing answers, and keeps the CPU busy all that time.
        constexpr unsigned long kEchoTimeoutUs = 30000;
    }

    A02YYUW_PWM::A02YYUW_PWM(const byte rxPin, const byte txPin) : _rxPin(rxPin), _txPin(txPin)
    {
    }

    bool A02YYUW_PWM::Begin()
    {
        pinMode(_rxPin, INPUT);
        pinMode(_txPin, OUTPUT);
        digitalWrite(_txPin, LOW);
        return true;
    }

    Core::DistanceReading A02YYUW_PWM::Read()
    {
        // Do not add code between the trigger pulse and pulseIn: it would shorten the measured echo.
        digitalWrite(_txPin, LOW);
        delayMicroseconds(2);
        digitalWrite(_txPin, HIGH);
        delayMicroseconds(10);
        digitalWrite(_txPin, LOW);
        const unsigned long durationUs = pulseIn(_rxPin, HIGH, kEchoTimeoutUs);

        // No echo happens when the water is closer than kMinDistanceCm (or farther than kMaxDistanceCm), but also
        // when the sensor is not answering. The interpreter tells them apart from the readings before.
        if (durationUs == 0) return _interpreter.Interpret(false, 0.0f);

        const float cm = static_cast<float>(durationUs) * kSpeedCmPerUs / 2.0f;
        return _interpreter.Interpret(true, cm);
    }
}
