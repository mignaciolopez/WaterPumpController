#pragma once

#include "core/ports/ILog.h"

namespace CE::Adapters
{
    /// ILog on top of the ESP-IDF / Arduino logging macros.
    class EspLog final : public Core::ILog
    {
    public:
        /// The line goes to the serial port; LogCapture copies it from there into the web page's log, like every other line.
        void Log(Core::LogLevel level, const char* tag, const char* message) override;
    };
}
