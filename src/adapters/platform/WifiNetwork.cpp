#include "adapters/platform/WifiNetwork.h"

#include <ESP32Ping.h>
#include <ESPmDNS.h>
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

    void WifiNetwork::SetHostname(const std::string& hostname)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _hostname = hostname;
    }

    void WifiNetwork::Begin()
    {
        std::string hostname;
        {
            std::lock_guard<std::mutex> lock(_mutex);
            hostname = _hostname;
        }
        if (!hostname.empty()) WiFi.setHostname(hostname.c_str());   // before the mode: the station interface takes it as its DHCP name
        WiFi.mode(WIFI_STA);
        if (!hostname.empty() && MDNS.begin(hostname.c_str())) MDNS.addService("http", "tcp", 80);   // <hostname>.local, announced once there is an IP
        WiFi.setSleep(_modemSleep);  // off (the default): the radio listens all the time, which keeps a board reachable under bursts of traffic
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

    std::string WifiNetwork::Gateway() const
    {
        if (!IsConnected()) return std::string();
        const IPAddress gateway = WiFi.gatewayIP();
        if (gateway == IPAddress(0, 0, 0, 0)) return std::string();
        return std::string(gateway.toString().c_str());
    }

    int WifiNetwork::PingGatewayMs()
    {
        if (!IsConnected()) return -1;
        const IPAddress gateway = WiFi.gatewayIP();
        if (gateway == IPAddress(0, 0, 0, 0)) return -1;
        if (!Ping.ping(gateway, 1)) return -1;
        return static_cast<int>(Ping.averageTime() + 0.5f);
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
