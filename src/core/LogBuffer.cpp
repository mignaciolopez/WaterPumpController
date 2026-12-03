#include "core/LogBuffer.h"

#include <algorithm>

namespace CE::Core
{
    void LogBuffer::SetTimeSource(std::function<int64_t()> nowS)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _nowS = std::move(nowS);
    }

    void LogBuffer::Add(const uint32_t ms, const LogLevel level, const char* tag, const char* message, const bool system)
    {
        LogLine line;
        line.ms = ms;
        line.level = level;
        line.tag = tag ? tag : "";
        line.message = message ? message : "";
        line.system = system;
        if (line.message.size() > kMaxMessage) line.message.resize(kMaxMessage);

        std::lock_guard<std::mutex> lock(_mutex);
        if (_nowS) line.epochS = std::max<int64_t>(0, _nowS());
        line.seq = ++_seq;
        _lines.push_back(std::move(line));
        if (_lines.size() > kMaxLines) _lines.pop_front();
    }

    std::vector<LogLine> LogBuffer::Since(const uint32_t after, const size_t max) const
    {
        std::vector<LogLine> out;
        std::lock_guard<std::mutex> lock(_mutex);
        for (const LogLine& line : _lines)
        {
            if (line.seq <= after) continue;
            if (out.size() >= max) break;
            out.push_back(line);
        }
        return out;
    }

    std::vector<LogLine> LogBuffer::Since(const uint32_t after, const size_t max, const size_t maxBytes) const
    {
        std::vector<LogLine> out;
        size_t bytes = 0;
        std::lock_guard<std::mutex> lock(_mutex);
        for (const LogLine& line : _lines)
        {
            if (line.seq <= after) continue;
            if (out.size() >= max) break;

            const size_t size = line.message.size() + line.tag.size() + 64;   // the text and what the JSON adds around it
            if (!out.empty() && bytes + size > maxBytes) break;
            bytes += size;
            out.push_back(line);
        }
        return out;
    }

    uint32_t LogBuffer::LastSeq() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _seq;
    }
}
