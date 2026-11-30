#pragma once

#include "core/LogBuffer.h"

namespace CE::Adapters::LogCapture
{
    /// Copies every log line of the device into `buffer`, so the web page's log shows what the serial monitor shows: this
    /// firmware's own lines, the Arduino libraries' (log_i, log_e...) and the ESP-IDF's (WiFi, TCP/IP...). The lines still
    /// go to the serial port as before. Call once, as early as possible.
    void Install(Core::LogBuffer* buffer);

    /// false = the lines written by libraries and the ESP-IDF (WiFi, HTTP client...) are dropped: neither the serial port nor the
    /// web log gets them. This firmware's own lines are never dropped. The setting logLibraryLines.
    void SetShowLibraryLines(bool show);
}
