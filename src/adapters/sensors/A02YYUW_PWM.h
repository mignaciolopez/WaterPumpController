#pragma once

#include <Arduino.h>

#include "core/DistanceInterpreter.h"
#include "core/ports/IDistanceSensor.h"

namespace CE::Adapters
{
    /// A02YYUW ultrasonic sensor in pulse (PWM) mode: trigger pulse out, echo pulse width in.
    ///
    /// The width of the echo is measured by an interrupt on the echo pin, which time-stamps both edges. The task that
    /// calls Read() sleeps while it waits (at most kEchoTimeoutUs), so nothing busy-waits, and a busy CPU can delay the
    /// measurement by microseconds at most (the interrupt runs from IRAM). Same pins and wiring as before.
    ///
    /// The interrupt is attached by Begin(): it runs on the core that called Begin().
    class A02YYUW_PWM final : public Core::IDistanceSensor
    {
    public:
        /// `rxPin` is the ESP32 pin that receives the echo (sensor TX -> ESP RX).
        /// `txPin` is the ESP32 pin that sends the trigger (ESP TX -> sensor RX).
        A02YYUW_PWM(byte rxPin, byte txPin);

        [[nodiscard]] bool Begin();

        [[nodiscard]] const char* Name() const override { return "A02YYUW_PWM"; }

        /// Sends the trigger and waits for the echo. Returns NoEcho (or what the interpreter infers from the readings
        /// before) when none comes within kEchoTimeoutUs.
        Core::DistanceReading Read() override;
        [[nodiscard]] float MinDistanceCm() const override { return kMinDistanceCm; }
        [[nodiscard]] float MaxDistanceCm() const override { return kMaxDistanceCm; }

        static constexpr float kMinDistanceCm = 3.0f;
        static constexpr float kMaxDistanceCm = 450.0f;

    private:
        // Speed of sound in air at 20 C, in cm per microsecond.
        static constexpr float kSpeedCmPerUs = (331.3f + 0.606f * 20.0f) / 10000.0f;

        // The longest echo (4.5 m there and back) lasts about 26 ms.
        static constexpr uint32_t kEchoTimeoutUs = 30000;

        // Echoes shorter than this cannot be real (the blind zone ends at 3 cm, about 175 us): electrical noise.
        static constexpr uint32_t kMinEchoUs = 100;

        static void OnEdge(void* self);
        void HandleEdge();

        byte _rxPin;
        byte _txPin;
        Core::DistanceInterpreter _interpreter{kMinDistanceCm, kMaxDistanceCm};

        // Shared with the interrupt.
        volatile int64_t _riseUs = 0;
        volatile uint32_t _widthUs = 0;
        volatile bool _rising = false;                 // a rising edge was seen, the falling one is awaited
        volatile TaskHandle_t _waiter = nullptr;       // the task to wake when an echo is complete
    };
}
