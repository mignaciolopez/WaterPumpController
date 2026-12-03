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

        /// The name announced on the LAN as <hostname>.local (mDNS), also the DHCP name. Before Begin(). Empty = none.
        void SetHostname(const std::string& hostname);

        /// The radio sleeps between the router's beacons (about 100 ms): far less current, and a request can wait up to a beacon. Before Begin().
        void SetModemSleep(const bool on) { _modemSleep = on; }

        void Begin();

        /// Drops the current connection and connects with these credentials.
        void Connect(const Core::WifiCredentials& credentials);

        Core::WifiCredentials Credentials() const;

        /// The network it is connected to now (empty when not connected).
        std::string ConnectedSsid() const;
        std::string Ip() const;
        std::string Gateway() const;        // the default gateway; empty when not connected

        /// Pings the default gateway once (blocks for up to about a second). The round trip in ms, or -1 when it does not answer.
        int PingGatewayMs();
        int RssiDbm() const;

        bool IsConnected() const override;
        bool PingGateway() override;
        void Reconnect() override;

    private:
        mutable std::mutex _mutex;
        Core::WifiCredentials _credentials;
        std::string _hostname;
        bool _modemSleep = false;
    };
}
