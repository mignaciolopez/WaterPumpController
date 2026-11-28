#include "core/WifiConfig.h"

namespace CE::Core
{
    namespace
    {
        constexpr const char* kKeySsid = "wifi.ssid";
        constexpr const char* kKeyPassword = "wifi.pass";
    }

    WifiCheck CheckWifi(const WifiCredentials& credentials)
    {
        if (credentials.ssid.empty() || credentials.ssid.size() > 32) return WifiCheck::SsidInvalid;

        const size_t length = credentials.password.size();
        if (length != 0 && (length < 8 || length > 63)) return WifiCheck::PasswordInvalid;

        return WifiCheck::Ok;
    }

    bool LoadWifi(const IStore& store, WifiCredentials& credentials)
    {
        std::string ssid;
        if (!store.GetString(kKeySsid, ssid) || ssid.empty()) return false;

        std::string password;
        store.GetString(kKeyPassword, password);   // missing = open network

        credentials.ssid = ssid;
        credentials.password = password;
        return true;
    }

    bool SaveWifi(IStore& store, const WifiCredentials& credentials)
    {
        return store.SetString(kKeySsid, credentials.ssid) && store.SetString(kKeyPassword, credentials.password) && store.Commit();
    }
}
