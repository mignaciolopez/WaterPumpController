#include "adapters/actuators/RgbLed.h"

namespace CE::Adapters
{
    RgbLed::RgbLed(const uint8_t redPin, const uint8_t greenPin, const uint8_t bluePin, const bool commonAnode, const uint8_t yellowGreen)
        : _red(redPin), _green(greenPin), _blue(bluePin), _commonAnode(commonAnode), _yellowGreen(yellowGreen)
    {
    }

    void RgbLed::Begin()
    {
        const uint8_t pins[] = {_red, _green, _blue};
        for (uint8_t channel = 0; channel < 3; ++channel)
        {
            if (pins[channel] == kNoPin) continue;
            ledcSetup(channel, kPwmHz, kPwmBits);
            ledcAttachPin(pins[channel], channel);
        }

        Show({Core::LedColor::Blue, Core::LedEffect::Steady});
        Write(_red, kRedChannel, 0);      // shown at once, before the task is running
        Write(_green, kGreenChannel, 0);
        Write(_blue, kBlueChannel, 255);

        if (!_running)
        {
            _running = true;
            xTaskCreate(&RgbLed::Task, "led", 2048, this, 1, nullptr);
        }
    }

    void RgbLed::Show(const Core::LedPattern pattern)
    {
        _pattern = static_cast<uint16_t>(static_cast<uint8_t>(pattern.color) | (static_cast<uint16_t>(pattern.effect) << 8));
    }

    void RgbLed::Task(void* self)
    {
        static_cast<RgbLed*>(self)->Run();
    }

    uint8_t RgbLed::BrightnessAt(const Core::LedEffect effect, const uint32_t nowMs)
    {
        switch (effect)
        {
            case Core::LedEffect::Steady:
                return 255;
            case Core::LedEffect::Blink:
                return (nowMs / kBlinkHalfPeriodMs) % 2 == 0 ? 255 : 0;
            case Core::LedEffect::FastBlink:
                return (nowMs / kFastBlinkHalfPeriodMs) % 2 == 0 ? 255 : 0;
            case Core::LedEffect::Breathe:
            {
                // A triangle wave 0..1..0, squared: the eye sees brightness roughly as the square root of the light,
                // so a squared ramp looks like an even fade.
                const uint32_t phase = nowMs % kBreathePeriodMs;                       // 0..period
                const uint32_t half = kBreathePeriodMs / 2;
                const uint32_t ramp = phase < half ? phase : kBreathePeriodMs - phase;  // 0..half..0
                const uint32_t level = ramp * 255 / half;                               // 0..255
                return static_cast<uint8_t>(level * level / 255);
            }
        }
        return 255;
    }

    RgbLed::Mix RgbLed::MixOf(const Core::LedColor color, const uint8_t brightness) const
    {
        const auto scale = [brightness](const uint32_t value) { return static_cast<uint8_t>(value * brightness / 255); };

        switch (color)
        {
            case Core::LedColor::Red:    return {scale(255), 0, 0};
            case Core::LedColor::Green:  return {0, scale(255), 0};
            case Core::LedColor::Blue:   return {0, 0, scale(255)};
            case Core::LedColor::Yellow: return {scale(255), scale(_yellowGreen), 0};
            case Core::LedColor::Off:    break;
        }
        return {0, 0, 0};
    }

    void RgbLed::Write(const uint8_t pin, const uint8_t channel, const uint8_t level) const
    {
        if (pin == kNoPin) return;
        ledcWrite(channel, _commonAnode ? 255 - level : level);
    }

    void RgbLed::Run()
    {
        Mix shown{0, 0, 0};
        bool first = true;

        for (;;)
        {
            const uint16_t packed = _pattern.load();
            const auto color = static_cast<Core::LedColor>(packed & 0xFF);
            const auto effect = static_cast<Core::LedEffect>(packed >> 8);

            const Mix mix = MixOf(color, BrightnessAt(effect, millis()));
            if (first || mix.red != shown.red) Write(_red, kRedChannel, mix.red);          // only touch the pins that changed
            if (first || mix.green != shown.green) Write(_green, kGreenChannel, mix.green);
            if (first || mix.blue != shown.blue) Write(_blue, kBlueChannel, mix.blue);
            shown = mix;
            first = false;

            vTaskDelay(pdMS_TO_TICKS(kTickMs));
        }
    }
}
