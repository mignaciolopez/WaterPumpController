#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "core/ports/ILog.h"

namespace CE::Core
{
    struct LogLine
    {
        uint32_t seq = 0;        // 1, 2, 3...: grows with every line, never reused
        uint32_t ms = 0;         // milliseconds since start
        int64_t epochS = 0;      // Unix time in seconds (UTC) when it was written; 0 = the clock was not set yet
        LogLevel level = LogLevel::Info;
        std::string tag;
        std::string message;
        bool system = false;     // written by a library or the ESP-IDF, not by this firmware
    };

    /// The most recent log lines, kept in memory so the web page can show them. Safe to use from any task.
    class LogBuffer
    {
    public:
        static constexpr size_t kMaxLines = 150;
        static constexpr size_t kMaxMessage = 200;

        /// Where the wall-clock time of a line comes from: Unix seconds (UTC), or 0 while the clock is not set. Without one, lines carry none.
        void SetTimeSource(std::function<int64_t()> nowS);

        void Add(uint32_t ms, LogLevel level, const char* tag, const char* message, bool system = false);

        /// Lines newer than `after` (0 = everything kept), oldest first, at most `max`.
        std::vector<LogLine> Since(uint32_t after, size_t max) const;

        /// The same, but also stopping before the text of the lines passes `maxBytes` (at least one line is always returned): an answer
        /// of a bounded size, so building it needs a bounded piece of memory.
        std::vector<LogLine> Since(uint32_t after, size_t max, size_t maxBytes) const;

        /// Sequence number of the newest line (0 when empty).
        uint32_t LastSeq() const;

    private:
        mutable std::mutex _mutex;
        std::function<int64_t()> _nowS;
        std::deque<LogLine> _lines;
        uint32_t _seq = 0;
    };
}
