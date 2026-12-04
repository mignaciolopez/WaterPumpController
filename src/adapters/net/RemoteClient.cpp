#include "adapters/net/RemoteClient.h"

#ifndef WPC_NO_REMOTE_CLIENT

#include <Arduino.h>

#include <algorithm>
#include <HTTPClient.h>
#include <WiFi.h>

#include "adapters/codec/RemoteCodec.h"

namespace CE::Adapters
{
    namespace
    {
        constexpr uint32_t kIdleMs = 500;
        constexpr uint32_t kSliceMs = 250;         // the wait between two polls is cut in slices: a request to read the settings does not wait for the next one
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

    bool RemoteClient::Poll(const std::string& address, const bool pumpOn, std::string& error)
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

        // The request tells the node whether the pump is on, and for how long to read at the pump-on pace: three polls of it. The node goes back to
        // its idle pace by itself when the requests stop.
        const uint32_t holdS = std::max<uint32_t>(3, (3 * _pollActiveMs.load() + 999) / 1000);
        const String url = String("http://") + address.c_str() + "/api/v1/state?active=" + String(pumpOn ? holdS : 0);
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

        // The node's settings are read at start (until a copy has been read), when the Settings page asks, and when the node's settings
        // revision (one number in its state) is not the one of the copy held: the settings are not sent with every reading.
        const Core::RemoteSettingsView held = _settings.Get();
        const bool changed = snapshot.settingsRev != 0 && snapshot.settingsRev != held.nodeRevision;
        if (!held.fresh || changed || _settings.SyncWanted())
        {
            std::string why;
            if (!ReadSettings(address, snapshot.settingsRev, why))
            {
                if (!_settingsFailureLogged) _log.Log(Core::LogLevel::Warn, kTag, (address + ": the settings could not be read: " + why).c_str());
                _settingsFailureLogged = true;      // tried again at the next poll, and said once
            }
            else _settingsFailureLogged = false;
        }
        return true;
    }

    bool RemoteClient::ReadSettings(const std::string& address, const uint32_t revision, std::string& error)
    {
        WiFiClient client;
        HTTPClient http;
        http.setConnectTimeout(kTimeoutMs);
        http.setTimeout(kTimeoutMs);
        http.setReuse(false);

        const String url = String("http://") + address.c_str() + "/api/v1/settings";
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

        Core::Settings values;
        if (!RemoteCodec::DecodeNodeSettings(body.c_str(), body.length(), values))
        {
            error = "the answer is not the settings";
            return false;
        }

        _settings.Store(values, revision);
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
                _settings.MarkStale();      // what is held belongs to the old node (or to none)
            }
            if (address.empty())
            {
                vTaskDelay(pdMS_TO_TICKS(kIdleMs));
                continue;
            }

            std::string error;
            const bool pumpOn = _pumpOn.load();
            const bool ok = Poll(address, pumpOn, error);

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

            // Wait for the next poll, but start again at once (after a short pause) when the Settings page asked for a read, or when the pump
            // went on or off (the node is told, and the pace changes).
            uint32_t waited = 0;
            while (waited < (pumpOn ? _pollActiveMs.load() : _pollIdleMs.load()) &&
                   (waited < kIdleMs || !(_settings.SyncWanted() || _pumpOn.load() != pumpOn)))
            {
                vTaskDelay(pdMS_TO_TICKS(kSliceMs));
                waited += kSliceMs;
            }
        }
    }
}
#endif
