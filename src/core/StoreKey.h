#pragma once

#include <string>

namespace CE::Core
{
    /// The longest key the ESP32's NVS accepts.
    inline constexpr size_t kMaxNvsKeyLength = 15;

    /// A store key turned into one NVS can hold: a key of up to 15 characters is kept as it is; a longer one (a setting's
    /// "set.filteredDistanceOffsetCm") becomes '#' and the 8 hex digits of its FNV-1a hash. No kept key starts with '#', so the two
    /// kinds never meet. The same key always gives the same answer.
    std::string NvsKey(const char* key);
}
