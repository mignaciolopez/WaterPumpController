#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include "core/ports/IStore.h"

namespace CE::Core
{
    struct WifiCredentials
    {
        std::string ssid;
        std::string password;   // empty = an open network
    };

    enum class WifiCheck : uint8_t { Ok, SsidInvalid, PasswordInvalid };

    /// SSID: 1 to 32 bytes. Password: empty (open network) or 8 to 63 characters (WPA).
    WifiCheck CheckWifi(const WifiCredentials& credentials);

    /// Reads the credentials saved from the web page. False when none were saved (the build's defaults apply).
    bool LoadWifi(const IStore& store, WifiCredentials& credentials);

    /// Saves and commits. False when it could not be written.
    bool SaveWifi(IStore& store, const WifiCredentials& credentials);

    /// What the page shows about the connection. The password is never part of it.
    struct WifiStatus
    {
        std::string ssid;               // the network it is set to connect to
        bool connected = false;
        std::string ip;                 // empty when not connected
        int rssiDbm = 0;                // signal strength; 0 when not connected
        std::string gateway;            // the default gateway (the router); empty when not connected
        int latencyMs = -1;             // round trip to the gateway; -1 = no answer or not measured yet
        bool saved = false;             // false: still using the credentials built into the firmware
        bool trying = false;            // a change is being tested
        std::string lastChange = "none";   // none | applied | reverted
    };

    /// Trying new WiFi credentials: they are kept only if the device really connects with them in time,
    /// otherwise the previous ones are restored (a typo must not cut the device off the network).
    class WifiTrial
    {
    public:
        enum class Result : uint8_t { Pending, Succeeded, Failed };

        static constexpr uint32_t kSettleMs = 3000;     // ignore the old connection while it is being dropped
        static constexpr uint32_t kTimeoutMs = 30000;

        void Start(uint32_t nowMs)
        {
            _active = true;
            _startedMs = nowMs;
        }

        [[nodiscard]] bool Active() const { return _active; }

        /// `connectedToNew`: connected, and to the network that is being tried.
        Result Tick(uint32_t nowMs, bool connectedToNew)
        {
            if (!_active) return Result::Pending;

            const uint32_t elapsed = nowMs - _startedMs;
            if (connectedToNew && elapsed >= kSettleMs)
            {
                _active = false;
                return Result::Succeeded;
            }
            if (elapsed >= kTimeoutMs)
            {
                _active = false;
                return Result::Failed;
            }
            return Result::Pending;
        }

    private:
        std::atomic<bool> _active{false};
        uint32_t _startedMs = 0;
    };
}
