#include "adapters/platform/WifiNetwork.h"

#include <ESP32Ping.h>
#include <WiFi.h>

namespace CE::Adapters
{
    WifiNetwork::WifiNetwork(const char* ssid, const char* password) : _credentials{ssid, password}
    {
    }

    void WifiNetwork::SetCredentials(const Core::WifiCredentials& credentials)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _credentials = credentials;
    }

    Core::WifiCredentials WifiNetwork::Credentials() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _credentials;
    }

    void WifiNetwork::Begin()
    {
        WiFi.mode(WIFI_STA);
        WiFi.setSleep(false);  // no radio power saving: it can make the board unreachable under bursts of traffic
        WiFi.setAutoReconnect(true);

        const Core::WifiCredentials credentials = Credentials();
        WiFi.begin(credentials.ssid.c_str(), credentials.password.empty() ? nullptr : credentials.password.c_str());
    }

    void WifiNetwork::Connect(const Core::WifiCredentials& credentials)
    {
        SetCredentials(credentials);
        WiFi.disconnect();
        WiFi.begin(credentials.ssid.c_str(), credentials.password.empty() ? nullptr : credentials.password.c_str());
    }

    std::string WifiNetwork::ConnectedSsid() const
    {
        return IsConnected() ? std::string(WiFi.SSID().c_str()) : std::string();
    }

    std::string WifiNetwork::Ip() const
    {
        return IsConnected() ? std::string(WiFi.localIP().toString().c_str()) : std::string();
    }

    int WifiNetwork::RssiDbm() const
    {
        return IsConnected() ? WiFi.RSSI() : 0;
    }

    bool WifiNetwork::IsConnected() const
    {
        return WiFi.status() == WL_CONNECTED;
    }

    bool WifiNetwork::PingGateway()
    {
        const IPAddress gateway = WiFi.gatewayIP();
        if (gateway == IPAddress(0, 0, 0, 0)) return false;

        return Ping.ping(gateway, 1);
    }

    void WifiNetwork::Reconnect()
    {
        const Core::WifiCredentials credentials = Credentials();
        WiFi.disconnect();
        WiFi.begin(credentials.ssid.c_str(), credentials.password.empty() ? nullptr : credentials.password.c_str());
    }
}
