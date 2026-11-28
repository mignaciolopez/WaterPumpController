#pragma once

#include <mutex>
#include <string>

#include "core/WifiConfig.h"
#include "core/ports/INetwork.h"

namespace CE::Adapters
{
    /// INetwork on top of the ESP32 WiFi station. Begin() does not block.
    /// The credentials can be replaced while running (Connect). Safe to call from several tasks.
    class WifiNetwork final : public Core::INetwork
    {
    public:
        WifiNetwork(const char* ssid, const char* password);

        /// Replaces the credentials used by Begin() and Reconnect() (before Begin()).
        void SetCredentials(const Core::WifiCredentials& credentials);

        void Begin();

        /// Drops the current connection and connects with these credentials.
        void Connect(const Core::WifiCredentials& credentials);

        Core::WifiCredentials Credentials() const;

        /// The network it is connected to now (empty when not connected).
        std::string ConnectedSsid() const;
        std::string Ip() const;
        int RssiDbm() const;

        bool IsConnected() const override;
        bool PingGateway() override;
        void Reconnect() override;

    private:
        mutable std::mutex _mutex;
        Core::WifiCredentials _credentials;
    };
}
