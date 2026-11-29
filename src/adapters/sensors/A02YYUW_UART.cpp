#include "adapters/sensors/A02YYUW_UART.h"

#include <cstdio>

#include "core/Schedule.h"

namespace CE::Adapters
{
    A02YYUW_UART::A02YYUW_UART(const byte rxPin, const byte txPin, HardwareSerial& serial, Core::ILog& log)
        : _rxPin(rxPin), _txPin(txPin), _serial(serial), _log(log)
    {
    }

    bool A02YYUW_UART::Begin()
    {
        _serial.begin(kBaudRate, SERIAL_8N1, _rxPin, _txPin);
        if (!_serial) return false;

        _parser.Reset();
        _startedMs = _lastReportMs = millis();
        _serial.onReceive([this] { Drain(); });   // parse the bytes as they arrive, however seldom Read() is called
        return true;
    }

    void A02YYUW_UART::Drain()
    {
        while (_serial.available())
        {
            uint16_t mm = 0;
            ++_bytes;
            if (_parser.Feed(static_cast<uint8_t>(_serial.read()), mm))
            {
                _latestMm = mm;            // first the value, then the count that announces it
                if (mm < kBlindZoneMm) ++_smallFrames;
                ++_frames;
            }
        }
        _badFrames = _parser.BadFrames();
    }

    Core::DistanceReading A02YYUW_UART::Read()
    {
        const uint32_t now = millis();

        // Nothing at all after a few seconds: the sensor may wait to be asked (controlled mode). Asking is harmless
        // to a sensor that talks by itself, and once started it keeps asking.
        if (!_triggering && _bytes.load() == 0 && Core::PeriodElapsed(now, _startedMs, kSilentBeforeTriggerMs))
        {
            _triggering = true;
            _log.Log(Core::LogLevel::Warn, kTag, "UART: no data from the sensor yet; sending the request byte 0x01 (controlled mode)");
        }
        if (_triggering) _serial.write(static_cast<uint8_t>(0x01));

        if (Core::PeriodElapsed(now, _lastReportMs, kReportEveryMs)) Report();

        const uint32_t frames = _frames.load();
        const bool fresh = frames != _framesSeen;
        _framesSeen = frames;
        if (!fresh) return _interpreter.Interpret(false, 0.0f);

        const float cm = static_cast<float>(_latestMm.load()) / 10.0f;  // the sensor reports millimetres
        return _interpreter.Interpret(true, cm);
    }

    void A02YYUW_UART::Report()
    {
        const uint32_t bytes = _bytes.load(), frames = _frames.load(), bad = _badFrames.load(), small = _smallFrames.load();

        char line[160];
        snprintf(line, sizeof line, "UART %us: %u bytes, %u frames, %u bad checksums, %u frames under %u mm; last %u mm",
                 static_cast<unsigned>(kReportEveryMs / 1000), static_cast<unsigned>(bytes - _reportBytes),
                 static_cast<unsigned>(frames - _reportFrames), static_cast<unsigned>(bad - _reportBad),
                 static_cast<unsigned>(small - _reportSmall), static_cast<unsigned>(kBlindZoneMm), static_cast<unsigned>(_latestMm.load()));
        _log.Log(Core::LogLevel::Info, kTag, line);

        if (frames == 0 && bytes > 0)
            _log.Log(Core::LogLevel::Warn, kTag, "UART: bytes arrive but none forms a valid frame: the sensor is probably in PWM mode. Set the profile back to A02YYUW_PWM");

        _lastReportMs = millis();
        _reportBytes = bytes;
        _reportFrames = frames;
        _reportBad = bad;
        _reportSmall = small;
    }
}
