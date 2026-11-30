#include "adapters/sensors/A02YYUW_PWM.h"

#include <esp_timer.h>
#include <hal/gpio_ll.h>
#include <soc/gpio_struct.h>

namespace CE::Adapters
{
    namespace
    {
        portMUX_TYPE gTriggerLock = portMUX_INITIALIZER_UNLOCKED;

        // Reads the pin straight from the GPIO registers: safe inside an interrupt, with no call into flash. The hardware
        // abstraction layer knows where the register is on each chip (ESP32, ESP32-C3, ...).
        inline bool IRAM_ATTR PinIsHigh(const uint8_t pin)
        {
            return gpio_ll_get_level(&GPIO, static_cast<gpio_num_t>(pin)) != 0;
        }
    }

    A02YYUW_PWM::A02YYUW_PWM(const byte rxPin, const byte txPin) : _rxPin(rxPin), _txPin(txPin)
    {
    }

    bool A02YYUW_PWM::Begin()
    {
        pinMode(_rxPin, INPUT_PULLDOWN);   // idles low even when the sensor is unplugged or unpowered: no noise storm
        pinMode(_txPin, OUTPUT);
        digitalWrite(_txPin, LOW);

        attachInterruptArg(_rxPin, &A02YYUW_PWM::OnEdge, this, CHANGE);
        return true;
    }

    void IRAM_ATTR A02YYUW_PWM::OnEdge(void* self)
    {
        static_cast<A02YYUW_PWM*>(self)->HandleEdge();
    }

    void IRAM_ATTR A02YYUW_PWM::HandleEdge()
    {
        const int64_t now = esp_timer_get_time();

        if (PinIsHigh(_rxPin))
        {
            _riseUs = now;
            _rising = true;
            return;
        }

        if (!_rising) return;   // a falling edge with no rising one before it: nothing to measure
        _rising = false;

        const int64_t width = now - _riseUs;
        if (width < static_cast<int64_t>(kMinEchoUs)) return;   // a glitch, not an echo

        _widthUs = static_cast<uint32_t>(width);

        const TaskHandle_t waiter = _waiter;
        if (waiter != nullptr)
        {
            _waiter = nullptr;
            BaseType_t woken = pdFALSE;
            vTaskNotifyGiveFromISR(waiter, &woken);
            if (woken == pdTRUE) portYIELD_FROM_ISR();
        }
    }

    Core::DistanceReading A02YYUW_PWM::Read()
    {
        // Forget any edge that came before the trigger (noise, or a late echo of the previous reading).
        _rising = false;
        _waiter = nullptr;
        ulTaskNotifyTake(pdTRUE, 0);

        _waiter = xTaskGetCurrentTaskHandle();

        // The trigger must last 10 us: with interrupts off for that moment nothing can stretch it.
        portENTER_CRITICAL(&gTriggerLock);
        digitalWrite(_txPin, LOW);
        delayMicroseconds(2);
        digitalWrite(_txPin, HIGH);
        delayMicroseconds(10);
        digitalWrite(_txPin, LOW);
        portEXIT_CRITICAL(&gTriggerLock);

        // Sleeps until the interrupt reports a complete echo, or the longest possible echo time has passed.
        const bool echo = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(kEchoTimeoutUs / 1000)) > 0;
        _waiter = nullptr;

        // No echo happens when the water is closer than kMinDistanceCm (or farther than kMaxDistanceCm), but also
        // when the sensor is not answering. The interpreter tells them apart from the readings before.
        if (!echo) return _interpreter.Interpret(false, 0.0f);

        const float cm = static_cast<float>(_widthUs) * kSpeedCmPerUs / 2.0f;
        return _interpreter.Interpret(true, cm);
    }
}
