#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace CE::Core
{
    /// Looks for a fixed text in data that arrives in chunks (the text may be split between two chunks).
    /// An uploaded file that does not contain the firmware's own marker is not a firmware for this device.
    class MagicScanner
    {
    public:
        explicit MagicScanner(std::string magic) : _magic(std::move(magic)) {}

        void Feed(const uint8_t* data, size_t length)
        {
            if (_found || _magic.empty()) return;

            std::string window = _tail;
            window.append(reinterpret_cast<const char*>(data), length);
            if (window.find(_magic) != std::string::npos)
            {
                _found = true;
                return;
            }
            const size_t keep = _magic.size() - 1;
            _tail = window.size() > keep ? window.substr(window.size() - keep) : window;
        }

        [[nodiscard]] bool Found() const { return _found; }

    private:
        std::string _magic;
        std::string _tail;
        bool _found = false;
    };
}
