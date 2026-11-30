#include "core/RemoteConfig.h"

namespace CE::Core
{
    namespace
    {
        constexpr const char* kKeyAddress = "remote.addr";
    }

    bool IsValidRemoteAddress(const std::string& address)
    {
        if (address.empty()) return true;   // no sensor node

        int groups = 0;
        size_t i = 0;
        bool anyNonZero = false;
        while (i <= address.size())
        {
            size_t digits = 0;
            int value = 0;
            while (i < address.size() && address[i] >= '0' && address[i] <= '9')
            {
                value = value * 10 + (address[i] - '0');
                ++digits;
                ++i;
                if (digits > 3) return false;
            }
            if (digits == 0 || value > 255) return false;
            if (value != 0) anyNonZero = true;
            ++groups;

            if (i == address.size()) break;
            if (address[i] != '.') return false;
            ++i;
            if (i == address.size()) return false;   // a trailing dot
        }
        return groups == 4 && anyNonZero;
    }

    bool LoadRemoteAddress(const IStore& store, std::string& address)
    {
        std::string stored;
        if (!store.GetString(kKeyAddress, stored)) return false;

        address = stored;
        return true;
    }

    bool SaveRemoteAddress(IStore& store, const std::string& address)
    {
        return store.SetString(kKeyAddress, address) && store.Commit();
    }
}
