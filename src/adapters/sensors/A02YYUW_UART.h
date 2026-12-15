#pragma once

#include <Arduino.h>

#include <atomic>

#include "adapters/sensors/A02YYUW_Frame.h"
#include "core/DistanceInterpreter.h"
#include "core/ports/IDistanceSensor.h"
#include "core/ports/ILog.h"

namespace CE::Adapters
{
    /// A02YYUW ultrasonic sensor in UART mode (9600 baud, 8N1). In its automatic mode the sensor streams a 4-byte
    /// frame (0xFF, high, low, checksum; the distance in millimetres) about ten times a second.
    ///
    /// The bytes are read and parsed as they arrive (a callback of the serial driver), so it does not matter how rarely
    /// Read() is called: it returns the newest frame received since its previous call. Read() never blocks.
    ///
    /// If the sensor sends nothing at all for the first seconds, it may be in its "controlled" mode, where it answers
    /// only when sent the byte 0x01: from then on Read() sends it. Every ten seconds a line in the log says how many
    /// bytes and frames arrived, which tells whether the sensor really talks UART.
    class A02YYUW_UART final : public Core::IDistanceSensor
    {
    public:
        /// `rxPin` is the ESP32 pin that receives data (sensor TX -> ESP RX).
        /// `txPin` is the ESP32 pin that sends data (ESP TX -> sensor RX).
        A02YYUW_UART(byte rxPin, byte txPin, HardwareSerial& serial, Core::ILog& log);

        /// Opens the serial port. Returns false if it cannot be opened.
        [[nodiscard]] bool Begin();

        /// NoEcho when no complete valid frame arrived since the last call.
        [[nodiscard]] const char* Name() const override { return "A02YYUW_UART"; }
        Core::DistanceReading Read() override;
        [[nodiscard]] float MinDistanceCm() const override { return kMinDistanceCm; }
        [[nodiscard]] float MaxDistanceCm() const override { return kMaxDistanceCm; }

        static constexpr float kMinDistanceCm = 3.0f;
        static constexpr float kMaxDistanceCm = 450.0f;

    private:
        static constexpr uint32_t kBaudRate = 9600;
        static constexpr uint32_t kSilentBeforeTriggerMs = 3000;
        static constexpr uint32_t kReportEveryMs = 10000;
        static constexpr uint16_t kBlindZoneMm = 30;   // the sensor's minimum range

        void Drain();            // serial callback: parse what has arrived
        void Report();

        byte _rxPin;
        byte _txPin;
        HardwareSerial& _serial;
        Core::ILog& _log;
        A02YYUW_FrameParser _parser;     // only touched by Drain()
        Core::DistanceInterpreter _interpreter{kMinDistanceCm, kMaxDistanceCm};

        // Written by Drain(), read by Read().
        std::atomic<uint32_t> _bytes{0};
        std::atomic<uint32_t> _frames{0};
        std::atomic<uint32_t> _badFrames{0};
        std::atomic<uint32_t> _smallFrames{0};   // frames reporting less than the sensor's minimum range (0 or close to it)
        std::atomic<uint32_t> _latestMm{0};

        // Only touched by Read().
        uint32_t _framesSeen = 0;
        uint32_t _startedMs = 0;
        uint32_t _lastReportMs = 0;
        uint32_t _reportBytes = 0, _reportFrames = 0, _reportBad = 0, _reportSmall = 0;
        bool _triggering = false;
    };
}
