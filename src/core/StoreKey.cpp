#include "core/StoreKey.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace CE::Core
{
    std::string NvsKey(const char* key)
    {
        if (std::strlen(key) <= kMaxNvsKeyLength) return key;

        uint32_t hash = 2166136261u;
        for (const char* c = key; *c != '\0'; ++c)
        {
            hash ^= static_cast<uint8_t>(*c);
            hash *= 16777619u;
        }

        char text[10];
        std::snprintf(text, sizeof text, "#%08x", static_cast<unsigned>(hash));
        return text;
    }
}
