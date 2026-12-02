#include "core/RemoteConfig.h"

namespace CE::Core
{
    namespace
    {
        constexpr const char* kKeyAddress = "remote.addr";
    }

    namespace
    {
        bool IsLabel(const std::string& label)
        {
            if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-') return false;
            for (const char c : label)
            {
                const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
                if (!ok) return false;
            }
            return true;
        }

        // A name such as Tanque.local: labels separated by dots, not all digits (that would be a malformed IPv4 address).
        bool IsName(const std::string& address)
        {
            if (address.size() > 63) return false;
            bool anyLetter = false;
            size_t start = 0;
            while (true)
            {
                const size_t dot = address.find('.', start);
                const std::string label = address.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
                if (!IsLabel(label)) return false;
                for (const char c : label)
                    if (!(c >= '0' && c <= '9')) anyLetter = true;
                if (dot == std::string::npos) break;
                start = dot + 1;
            }
            return anyLetter;
        }
    }

    bool IsValidHostname(const std::string& name)
    {
        return IsLabel(name);
    }

    bool IsValidRemoteAddress(const std::string& address)
    {
        if (address.empty()) return true;   // no sensor node
        if (IsName(address)) return true;   // Tanque.local (mDNS) or a name the router knows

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
