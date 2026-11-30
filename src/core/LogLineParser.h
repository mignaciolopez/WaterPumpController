#pragma once

#include <string>

#include "core/ports/ILog.h"

namespace CE::Core
{
    struct ParsedLogLine
    {
        LogLevel level = LogLevel::Info;
        std::string tag;       // who wrote it: this firmware's tag, a library's file, an ESP-IDF component
        std::string message;
        bool system = false;   // written by a library or the ESP-IDF, not by this firmware
    };

    /// Reads one line as the serial monitor shows it, in the two formats the device prints:
    ///  - Arduino:  `[ 60448][I][EspLog.cpp:14] Log(): [REST] GET /api/v1/log -> 200`  (this firmware's lines go through
    ///    EspLog and carry their tag inside, `[REST]`; any other file is a library)
    ///  - ESP-IDF:  `I (12345) wifi: connected`
    /// Colour codes and the line end are ignored. A line in neither format is an Info line without a tag.
    ParsedLogLine ParseLogLine(const char* text);
}
