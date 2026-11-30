#include "core/LogLineParser.h"

#include <cctype>
#include <cstring>

namespace CE::Core
{
    namespace
    {
        // The file that writes this firmware's own lines (adapters/platform/EspLog.cpp).
        constexpr const char* kOwnFile = "EspLog.cpp";

        bool LevelOf(const char letter, LogLevel& level)
        {
            switch (letter)
            {
                case 'E': level = LogLevel::Error; return true;
                case 'W': level = LogLevel::Warn;  return true;
                case 'I': level = LogLevel::Info;  return true;
                case 'D':
                case 'V': level = LogLevel::Debug; return true;
                default:  return false;
            }
        }

        // Without the colour codes (ESC [ ... m) and the line end.
        std::string Clean(const char* text)
        {
            std::string out;
            for (const char* p = text; *p != '\0'; ++p)
            {
                if (*p == '\033' && p[1] == '[')
                {
                    p += 2;
                    while (*p != '\0' && *p != 'm') ++p;
                    if (*p == '\0') break;
                    continue;
                }
                out += *p;
            }
            while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
            return out;
        }

        bool ParseArduino(const std::string& line, ParsedLogLine& out)
        {
            size_t i = 0;
            while (i < line.size() && line[i] == ' ') ++i;
            if (i >= line.size() || line[i] != '[') return false;

            size_t close = line.find(']', i);                         // [   60448]
            if (close == std::string::npos || close == i + 1) return false;
            for (size_t k = i + 1; k < close; ++k)
                if (!std::isdigit(static_cast<unsigned char>(line[k])) && line[k] != ' ') return false;

            if (close + 4 >= line.size() || line[close + 1] != '[' || line[close + 3] != ']' || line[close + 4] != '[') return false;
            LogLevel level;
            if (!LevelOf(line[close + 2], level)) return false;

            const size_t where = close + 5;                           // [EspLog.cpp:14]
            const size_t end = line.find(']', where);
            if (end == std::string::npos) return false;
            std::string file = line.substr(where, end - where);
            const size_t colon = file.rfind(':');
            if (colon != std::string::npos) file.resize(colon);

            size_t rest = end + 1;
            while (rest < line.size() && line[rest] == ' ') ++rest;
            std::string message = line.substr(rest);                  // Log(): [REST] GET ...

            out.level = level;
            out.system = file != kOwnFile;
            if (!out.system)
            {
                const size_t call = message.find("(): ");               // this firmware: "Log(): [Tag] text"
                if (call != std::string::npos) message.erase(0, call + 4);
                if (message.size() > 2 && message[0] == '[')
                {
                    const size_t tagEnd = message.find(']');
                    if (tagEnd != std::string::npos)
                    {
                        out.tag = message.substr(1, tagEnd - 1);
                        message.erase(0, tagEnd + 1);
                        if (!message.empty() && message[0] == ' ') message.erase(0, 1);
                    }
                }
                out.message = message;
            }
            else
            {
                out.tag = file;                                        // a library: its file says who it is
                out.message = message;
            }
            return true;
        }

        bool ParseIdf(const std::string& line, ParsedLogLine& out)
        {
            LogLevel level;
            if (line.size() < 6 || !LevelOf(line[0], level) || line[1] != ' ' || line[2] != '(') return false;
            const size_t close = line.find(") ", 3);
            if (close == std::string::npos) return false;
            for (size_t k = 3; k < close; ++k)
                if (!std::isdigit(static_cast<unsigned char>(line[k]))) return false;

            const size_t colon = line.find(": ", close + 2);
            if (colon == std::string::npos) return false;

            out.level = level;
            out.system = true;
            out.tag = line.substr(close + 2, colon - (close + 2));
            out.message = line.substr(colon + 2);
            return true;
        }
    }

    ParsedLogLine ParseLogLine(const char* text)
    {
        ParsedLogLine out;
        if (text == nullptr) return out;

        const std::string line = Clean(text);
        if (ParseArduino(line, out) || ParseIdf(line, out)) return out;

        out.system = true;
        out.message = line;
        return out;
    }
}
