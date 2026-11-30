#include "adapters/net/RemoteClient.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>

#include "adapters/codec/RemoteCodec.h"

namespace CE::Adapters
{
    namespace
    {
        constexpr uint32_t kPollEveryMs = 1000;
        constexpr uint32_t kIdleMs = 500;
        constexpr int32_t kTimeoutMs = 1500;     // connecting, and then reading the answer
        constexpr uint32_t kStack = 7168;
        constexpr UBaseType_t kPriority = 1;
    }

    void RemoteClient::SetAddress(const std::string& address)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _address = address;
        _error.clear();
    }

    std::string RemoteClient::Address() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _address;
    }

    std::string RemoteClient::LastError() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _error;
    }

    bool RemoteClient::Begin()
    {
        return xTaskCreate(&RemoteClient::Task, "sensornode", kStack, this, kPriority, nullptr) == pdPASS;
    }

    void RemoteClient::Task(void* self)
    {
        static_cast<RemoteClient*>(self)->Loop();
    }

    bool RemoteClient::Poll(const std::string& address, std::string& error)
    {
        if (WiFi.status() != WL_CONNECTED)
        {
            error = "this device has no WiFi";
            return false;
        }

        WiFiClient client;
        HTTPClient http;
        http.setConnectTimeout(kTimeoutMs);
        http.setTimeout(kTimeoutMs);
        http.setReuse(false);

        const String url = String("http://") + address.c_str() + "/api/v1/state";
        if (!http.begin(client, url))
        {
            error = "bad address";
            return false;
        }

        const int code = http.GET();
        if (code != HTTP_CODE_OK)
        {
            error = code < 0 ? std::string(HTTPClient::errorToString(code).c_str()) : "HTTP " + std::to_string(code);
            http.end();
            return false;
        }

        const String body = http.getString();
        http.end();

        Core::RemoteSnapshot snapshot;
        if (!RemoteCodec::DecodeNodeState(body.c_str(), body.length(), snapshot))
        {
            error = "the answer is not a state";
            return false;
        }

        _sensors.Store(snapshot);
        return true;
    }

    void RemoteClient::Loop()
    {
        std::string current;       // the address the state below belongs to
        bool linked = false;
        bool failureLogged = false;

        for (;;)
        {
            // An update is arriving: the device has no spare time or memory for it, and a request in the middle of the upload
            // only slows it down. The data stays as it was, and this stretch is not counted against the node.
            const bool updating = _busy && _busy();
            _sensors.SetPaused(updating);
            if (updating)
            {
                vTaskDelay(pdMS_TO_TICKS(kIdleMs));
                continue;
            }

            const std::string address = Address();
            if (address != current)
            {
                current = address;
                linked = false;
                failureLogged = false;
            }
            if (address.empty())
            {
                vTaskDelay(pdMS_TO_TICKS(kIdleMs));
                continue;
            }

            std::string error;
            const bool ok = Poll(address, error);

            if (ok)
            {
                if (!linked) _log.Log(Core::LogLevel::Info, kTag, ("connected to " + address).c_str());
                linked = true;
                failureLogged = false;
            }
            else
            {
                // Said once per outage, not once per second.
                if (linked || !failureLogged)
                    _log.Log(Core::LogLevel::Warn, kTag, (address + ": " + error + (linked ? " (link lost)" : "")).c_str());
                linked = false;
                failureLogged = true;
            }

            {
                std::lock_guard<std::mutex> lock(_mutex);
                if (_address == address) _error = ok ? std::string() : error;   // not if the address changed meanwhile
            }

            vTaskDelay(pdMS_TO_TICKS(kPollEveryMs));
        }
    }
}
