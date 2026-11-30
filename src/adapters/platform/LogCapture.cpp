#include "adapters/platform/LogCapture.h"

#include <Arduino.h>
#include <esp_log.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>

#include "core/LogLineParser.h"

// The Arduino libraries (and this firmware, through EspLog) print with log_printf, which writes straight to the serial
// port. The build passes -Wl,--wrap=log_printf so every such call comes here first.
extern "C" int __wrap_log_printf(const char* format, ...);
extern "C" int log_printfv(const char* format, va_list args);

namespace CE::Adapters::LogCapture
{
    namespace
    {
        Core::LogBuffer* g_buffer = nullptr;
        vprintf_like_t g_previous = nullptr;           // where the ESP-IDF's lines went before: still where they go
        volatile TaskHandle_t g_capturing = nullptr;   // the task that is inside Capture(): a line it writes meanwhile is not copied
        volatile TaskHandle_t g_forwarding = nullptr;  // the task that is passing a line on: it must not be copied twice
        std::atomic<bool> g_showLibrary{true};
        std::mutex g_lock;
        char g_text[256];                              // one line at a time (the lock): not on the caller's small stack

        // Copies the line into the web log. False = the line must not be printed either (a library line while those are hidden).
        bool Capture(const char* format, va_list args)
        {
            if (g_buffer == nullptr || xPortInIsrContext()) return true;

            const TaskHandle_t me = xTaskGetCurrentTaskHandle();
            if (g_capturing == me || g_forwarding == me) return true;

            std::lock_guard<std::mutex> lock(g_lock);
            g_capturing = me;
            vsnprintf(g_text, sizeof g_text, format, args);
            const Core::ParsedLogLine line = Core::ParseLogLine(g_text);
            const bool show = !line.system || g_showLibrary.load();
            if (show) g_buffer->Add(millis(), line.level, line.tag.c_str(), line.message.c_str(), line.system);
            g_capturing = nullptr;
            return show;
        }

        int IdfLine(const char* format, va_list args)
        {
            va_list copy;
            va_copy(copy, args);
            const bool show = Capture(format, copy);
            va_end(copy);
            if (!show) return 0;

            const TaskHandle_t me = xTaskGetCurrentTaskHandle();
            g_forwarding = me;
            const int written = g_previous != nullptr ? g_previous(format, args) : vprintf(format, args);
            g_forwarding = nullptr;
            return written;
        }
    }

    void Install(Core::LogBuffer* buffer)
    {
        g_buffer = buffer;
        g_previous = esp_log_set_vprintf(&IdfLine);
    }

    void SetShowLibraryLines(const bool show)
    {
        g_showLibrary = show;
    }

    int WrappedLogPrintf(const char* format, va_list args)
    {
        va_list copy;
        va_copy(copy, args);
        const bool show = Capture(format, copy);
        va_end(copy);
        if (!show) return 0;

        return log_printfv(format, args);
    }
}

extern "C" int __wrap_log_printf(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int written = CE::Adapters::LogCapture::WrappedLogPrintf(format, args);
    va_end(args);
    return written;
}
