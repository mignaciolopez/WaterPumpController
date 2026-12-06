#pragma once

#include <esp_http_server.h>

#include <functional>
#include <string>

#include "adapters/net/CommandQueue.h"
#include "adapters/net/HttpServer.h"
#include "adapters/net/SnapshotCache.h"
#include "core/DeviceInfo.h"
#include "core/LogBuffer.h"
#include "core/Messages.h"
#include "core/RemoteConfig.h"
#include "core/RemoteSettings.h"
#include "core/WifiConfig.h"

namespace CE::Adapters
{
    /// REST interface under /api/v1 (see docs/rest-api.md).
    ///
    ///   GET  /api/v1/state      latest state, from the cache (never blocks on the pump logic)
    ///   GET  /api/v1/settings   latest settings, from the cache
    ///   POST /api/v1/pump       {"on":true}   goes through the command queue
    ///   PUT  /api/v1/settings   {"minLevelCm":90,...}   goes through the command queue
    ///   GET/PUT /api/v1/wifi   the WiFi connection; PUT {"ssid":..,"password":..} tries new credentials
    ///   GET  /api/v1/info       the firmware version and the device (uptime, memory, update state)
    ///   GET  /api/v1/openapi.json   the OpenAPI description of all of the above (see OpenApi.h)
    ///
    /// Handlers run in the HTTP server task. A write waits (up to 2 s) for the control task to run it, then
    /// answers with its result. Writes must have Content-Type: application/json, so a web page on another site
    /// cannot trigger them with a "simple" cross-site request. Every call is logged (tag "REST").
    class RestApi
    {
    public:
        RestApi(HttpServer& http, CommandQueue& commands, const SnapshotCache& snapshot);

        /// Where GET /api/v1/info gets its answer from (the composition root knows the adapters).
        void SetInfoProvider(std::function<Core::DeviceInfo()> provider) { _info = std::move(provider); }

        /// WiFi: what GET /api/v1/wifi shows, and what PUT /api/v1/wifi does with the new credentials
        /// (the composition root owns the connection). The applier returns None when it accepted them.
        void SetWifi(std::function<Core::WifiStatus()> status, std::function<Core::ErrorCode(const Core::WifiCredentials&)> apply)
        {
            _wifiStatus = std::move(status);
            _wifiApply = std::move(apply);
        }

        /// The sensor node: what GET /api/v1/remote shows, and what PUT /api/v1/remote does with a new address (the
        /// composition root owns the link). Without them the routes answer NOT_AVAILABLE: the device has no sensor node.
        void SetRemote(std::function<Core::RemoteStatus()> status, std::function<Core::ErrorCode(const std::string&)> apply)
        {
            _remoteStatus = std::move(status);
            _remoteApply = std::move(apply);
        }

        /// The sensor node's settings as this device holds them (GET /api/v1/remote/settings): the provider says them, and with `refresh` asks
        /// for a new read from the node. Without one the route answers NOT_AVAILABLE: the device has no sensor node.
        void SetRemoteSettings(std::function<Core::RemoteSettingsView(bool refresh)> provider) { _remoteSettings = std::move(provider); }

        /// Called with `active` of GET /api/v1/state (seconds the device should read its sensors at the pump-on pace; 0 = the pump is off,
        /// back to the idle pace at once): a pump board says it in every request it makes to this node.
        void SetActivityAsk(std::function<void(uint32_t)> ask) { _activityAsk = std::move(ask); }

        /// What PUT /api/v1/hostname does with a new name (the composition root keeps it for the next restart). Without one the route
        /// answers NOT_AVAILABLE.
        void SetHostnameApply(std::function<Core::ErrorCode(const std::string&)> apply) { _hostnameApply = std::move(apply); }

        /// What POST /api/v1/restart does (the composition root restarts the device, after the answer is sent).
        void SetRestart(std::function<Core::ErrorCode()> restart) { _restart = std::move(restart); }

        /// Where GET /api/v1/log reads from.
        void SetLogSource(const Core::LogBuffer* log) { _logBuffer = log; }

        /// Registers the routes (the server must be started).
        [[nodiscard]] bool Begin();

    private:
        static constexpr uint32_t kWriteTimeoutMs = 2000;
        static constexpr size_t kMaxLogAnswerBytes = 6000;
        static constexpr uint32_t kMaxActiveHoldS = 300;     // the longest a request can ask for the pump-on pace

        static esp_err_t OnState(httpd_req_t* req);
        static esp_err_t OnSettingsGet(httpd_req_t* req);
        static esp_err_t OnPump(httpd_req_t* req);
        static esp_err_t OnPumpClear(httpd_req_t* req);
        static esp_err_t OnSettingsPut(httpd_req_t* req);
        static esp_err_t OnOpenApi(httpd_req_t* req);
        static esp_err_t OnInfo(httpd_req_t* req);
        static esp_err_t OnLog(httpd_req_t* req);
        static esp_err_t OnWifiGet(httpd_req_t* req);
        static esp_err_t OnRemoteGet(httpd_req_t* req);
        static esp_err_t OnRemoteSettings(httpd_req_t* req);
        static esp_err_t OnRestart(httpd_req_t* req);
        static esp_err_t OnRemotePut(httpd_req_t* req);
        static esp_err_t OnWifiPut(httpd_req_t* req);
        static esp_err_t OnHostnamePut(httpd_req_t* req);
        static esp_err_t OnLogin(httpd_req_t* req);
        static esp_err_t OnLogout(httpd_req_t* req);
        static esp_err_t OnSession(httpd_req_t* req);
        static esp_err_t OnPassword(httpd_req_t* req);

        /// Reads the request body (up to RestCodec::kMaxBodyBytes). False when it is missing or too large.
        static bool ReadBody(httpd_req_t* req, std::string& body);

        // Reads the body, decodes it and, if valid, runs the command.
        template <typename Decoder>
        esp_err_t HandleWrite(httpd_req_t* req, Decoder decode, bool needsLogin);

        // Reads a JSON body for the login routes (never logged: it holds a password). Answers by itself when it cannot.
        bool ReadSecretBody(httpd_req_t* req, std::string& body, esp_err_t& answered);

        bool HasJsonContentType(httpd_req_t* req) const;
        esp_err_t Submit(httpd_req_t* req, const Core::Command& command);
        esp_err_t Reply(httpd_req_t* req, Core::ErrorCode result);

        HttpServer& _http;
        CommandQueue& _commands;
        const SnapshotCache& _snapshot;
        std::function<Core::DeviceInfo()> _info;
        const Core::LogBuffer* _logBuffer = nullptr;
        std::function<Core::WifiStatus()> _wifiStatus;
        std::function<Core::RemoteStatus()> _remoteStatus;
        std::function<Core::RemoteSettingsView(bool)> _remoteSettings;
        std::function<void(uint32_t)> _activityAsk;
        std::function<Core::ErrorCode(const std::string&)> _hostnameApply;
        std::function<Core::ErrorCode()> _restart;
        std::function<Core::ErrorCode(const std::string&)> _remoteApply;
        std::function<Core::ErrorCode(const Core::WifiCredentials&)> _wifiApply;
    };
}
