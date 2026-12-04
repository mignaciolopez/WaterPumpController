#include "core/HostnameConfig.h"

#include "core/RemoteConfig.h"

namespace CE::Core
{
    namespace
    {
        constexpr const char* kKey = "net.host";
    }

    std::string LoadHostname(const IStore& store)
    {
        std::string name;
        if (!store.GetString(kKey, name)) return std::string();
        return IsValidHostname(name) ? name : std::string();   // a damaged value is the same as none
    }

    bool SaveHostname(IStore& store, const std::string& name)
    {
        if (!name.empty() && !IsValidHostname(name)) return false;
        return store.SetString(kKey, name) && store.Commit();
    }
}
