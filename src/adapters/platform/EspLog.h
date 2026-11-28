#pragma once

#include "core/LogBuffer.h"
#include "core/ports/ILog.h"

namespace CE::Adapters
{
    /// ILog on top of the ESP-IDF / Arduino logging macros.
    class EspLog final : public Core::ILog
    {
    public:
        /// Every line is also kept in `buffer` (for the web page).
        void SetBuffer(Core::LogBuffer* buffer) { _buffer = buffer; }

        void Log(Core::LogLevel level, const char* tag, const char* message) override;
    private:
        Core::LogBuffer* _buffer = nullptr;
    };
}
