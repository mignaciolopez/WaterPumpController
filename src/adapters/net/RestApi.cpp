#include "adapters/net/RestApi.h"

#include <new>

#include <strings.h>

#include <algorithm>
#include <cstdlib>

#include "adapters/codec/OpenApi.h"
#include "adapters/codec/RestCodec.h"

extern const char kOpenApiStart[] asm("_binary_web_openapi_json_gz_start");
extern const char kOpenApiEnd[] asm("_binary_web_openapi_json_gz_end");

namespace CE::Adapters
{
    namespace
    {
        RestApi* Self(httpd_req_t* req)
        {
            return static_cast<RestApi*>(req->user_ctx);
        }
    }

    RestApi::RestApi(HttpServer& http, CommandQueue& commands, const SnapshotCache& snapshot)
        : _http(http), _commands(commands), _snapshot(snapshot)
    {
    }

    bool RestApi::Begin()
    {
        const httpd_uri_t routes[] = {
            {"/api/v1/state",    HTTP_GET,  &RestApi::OnState,       this},
            {"/api/v1/settings", HTTP_GET,  &RestApi::OnSettingsGet, this},
            {"/api/v1/pump",     HTTP_POST, &RestApi::OnPump,        this},
            {"/api/v1/pump/clear", HTTP_POST, &RestApi::OnPumpClear, this},
            {"/api/v1/settings", HTTP_PUT,  &RestApi::OnSettingsPut, this},
            {OpenApi::kPath,     HTTP_GET,  &RestApi::OnOpenApi,     this},
            {"/api/v1/info",     HTTP_GET,  &RestApi::OnInfo,        this},
            {"/api/v1/log",      HTTP_GET,  &RestApi::OnLog,         this},
            {"/api/v1/wifi",     HTTP_GET,  &RestApi::OnWifiGet,     this},
            {"/api/v1/remote",   HTTP_GET,  &RestApi::OnRemoteGet,   this},
            {"/api/v1/remote/settings", HTTP_GET, &RestApi::OnRemoteSettings, this},
            {"/api/v1/restart",  HTTP_POST, &RestApi::OnRestart,     this},
            {"/api/v1/remote",   HTTP_PUT,  &RestApi::OnRemotePut,   this},
            {"/api/v1/wifi",     HTTP_PUT,  &RestApi::OnWifiPut,     this},
            {"/api/v1/hostname", HTTP_PUT,  &RestApi::OnHostnamePut, this},
            {"/api/v1/login",    HTTP_POST, &RestApi::OnLogin,       this},
            {"/api/v1/logout",   HTTP_POST, &RestApi::OnLogout,      this},
            {"/api/v1/session",  HTTP_GET,  &RestApi::OnSession,     this},
            {"/api/v1/password", HTTP_POST, &RestApi::OnPassword,    this},
        };

        for (const httpd_uri_t& route : routes)
            if (httpd_register_uri_handler(_http.Handle(), &route) != ESP_OK) return false;

        return true;
    }

    esp_err_t RestApi::OnState(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);

        char query[32];
        char value[12];
        if (self->_activityAsk && httpd_req_get_url_query_str(req, query, sizeof query) == ESP_OK &&
            httpd_query_key_value(query, "active", value, sizeof value) == ESP_OK)
            self->_activityAsk(std::min<uint32_t>(kMaxActiveHoldS, static_cast<uint32_t>(strtoul(value, nullptr, 10))));

        return self->_http.Respond(req, 200, self->_snapshot.State());
    }

    esp_err_t RestApi::OnSettingsGet(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);
        return self->_http.Respond(req, 200, self->_snapshot.Settings());
    }

    esp_err_t RestApi::OnLog(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);
        // Not logged: the page asks every 2 seconds and would fill the log with its own requests.
        if (!self->_logBuffer) return self->Reply(req, Core::ErrorCode::Internal);

        uint32_t after = 0;
        char query[48];
        char value[16];
        if (httpd_req_get_url_query_str(req, query, sizeof query) == ESP_OK &&
            httpd_query_key_value(query, "after", value, sizeof value) == ESP_OK)
            after = static_cast<uint32_t>(strtoul(value, nullptr, 10));

        // A bounded answer (about 6 KB): building a bigger one needs a big piece of memory in one block, which a device that has been
        // running for a while does not always have. The page asks again from where this one ended.
        try
        {
            const auto lines = self->_logBuffer->Since(after, 100, kMaxLogAnswerBytes);
            const uint32_t next = lines.empty() ? std::max(after, self->_logBuffer->LastSeq()) : lines.back().seq;
            return self->_http.Respond(req, 200, RestCodec::EncodeLog(lines, next));
        }
        catch (const std::bad_alloc&)
        {
            return self->_http.Respond(req, 503, RestCodec::EncodeError(Core::ErrorCode::Internal));   // out of memory: the page tries again
        }
    }

    esp_err_t RestApi::OnInfo(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);
        if (!self->_info) return self->Reply(req, Core::ErrorCode::Internal);
        return self->_http.Respond(req, 200, RestCodec::EncodeInfo(self->_info()));
    }

    esp_err_t RestApi::OnOpenApi(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);
        // The description is a file embedded in the firmware, compressed (see scripts/build_info.py): nothing is built in memory.
        // A public description with no device data: any web page may read it (Swagger UI hosted elsewhere, for example).
        return self->_http.RespondGzip(req, "application/json", kOpenApiStart, static_cast<size_t>(kOpenApiEnd - kOpenApiStart), true);
    }

    esp_err_t RestApi::OnPump(httpd_req_t* req)
    {
        return Self(req)->HandleWrite(req, RestCodec::DecodePumpBody, false);   // the pump may be switched without a login
    }

    esp_err_t RestApi::OnPumpClear(httpd_req_t* req)
    {
        return Self(req)->HandleWrite(req, RestCodec::DecodePumpClearBody, true);   // a person has looked at the pump: needs the login
    }

    esp_err_t RestApi::OnSettingsPut(httpd_req_t* req)
    {
        return Self(req)->HandleWrite(req, RestCodec::DecodeSettingsBody, true);
    }

    bool RestApi::HasJsonContentType(httpd_req_t* req) const
    {
        char type[64];
        if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK) return false;
        return strncasecmp(type, "application/json", 16) == 0;
    }

    bool RestApi::ReadBody(httpd_req_t* req, std::string& body)
    {
        const size_t total = req->content_len;
        if (total == 0 || total > RestCodec::kMaxBodyBytes) return false;

        body.resize(total);
        size_t received = 0;
        while (received < total)
        {
            const int n = httpd_req_recv(req, &body[received], total - received);
            if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;  // try again
            if (n <= 0) break;
            received += static_cast<size_t>(n);
        }
        return received == total;
    }

    esp_err_t RestApi::OnWifiGet(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);
        if (!self->_wifiStatus) return self->Reply(req, Core::ErrorCode::Internal);
        return self->_http.Respond(req, 200, RestCodec::EncodeWifi(self->_wifiStatus()));
    }

    esp_err_t RestApi::OnRemoteGet(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);
        if (!self->_remoteStatus) return self->Reply(req, Core::ErrorCode::NotAvailable);
        return self->_http.Respond(req, 200, RestCodec::EncodeRemote(self->_remoteStatus()));
    }

    esp_err_t RestApi::OnRemoteSettings(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        self->_http.LogRequest(req, nullptr);
        if (!self->_remoteSettings) return self->Reply(req, Core::ErrorCode::NotAvailable);

        bool refresh = false;
        char query[32];
        char value[8];
        if (httpd_req_get_url_query_str(req, query, sizeof query) == ESP_OK && httpd_query_key_value(query, "refresh", value, sizeof value) == ESP_OK)
            refresh = value[0] == '1';

        return self->_http.Respond(req, 200, RestCodec::EncodeRemoteSettings(self->_remoteSettings(refresh)));
    }

    esp_err_t RestApi::OnRestart(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);

        // A body is required (an empty JSON object, {}) with the JSON content type, like every other write: a web page on
        // another site cannot send that without the browser asking this device first.
        std::string body;
        const bool bodyRead = ReadBody(req, body);
        self->_http.LogRequest(req, bodyRead ? body.c_str() : nullptr);

        if (!self->HasJsonContentType(req))
            return self->_http.Respond(req, 415, RestCodec::EncodeError(Core::ErrorCode::BadRequest));

        if (!bodyRead)
        {
            httpd_resp_set_hdr(req, "Connection", "close");
            return self->Reply(req, Core::ErrorCode::BadRequest);
        }

        if (!self->_restart) return self->Reply(req, Core::ErrorCode::NotAvailable);
        const Core::ErrorCode error = self->_restart();
        if (error != Core::ErrorCode::None) return self->Reply(req, error);

        return self->_http.Respond(req, 200, RestCodec::EncodeOk());
    }

    esp_err_t RestApi::OnRemotePut(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);

        std::string body;
        const bool bodyRead = ReadBody(req, body);
        self->_http.LogRequest(req, bodyRead ? body.c_str() : nullptr);

        if (!self->HasJsonContentType(req))
            return self->_http.Respond(req, 415, RestCodec::EncodeError(Core::ErrorCode::BadRequest));

        if (!bodyRead)
        {
            httpd_resp_set_hdr(req, "Connection", "close");
            return self->Reply(req, Core::ErrorCode::BadRequest);
        }

        if (!self->_remoteApply) return self->Reply(req, Core::ErrorCode::NotAvailable);

        std::string address;
        const Core::ErrorCode error = RestCodec::DecodeRemoteBody(body.c_str(), body.size(), address);
        if (error != Core::ErrorCode::None) return self->Reply(req, error);

        const Core::ErrorCode applied = self->_remoteApply(address);
        if (applied != Core::ErrorCode::None) return self->Reply(req, applied);

        return self->_http.Respond(req, 200, RestCodec::EncodeOk());
    }

    esp_err_t RestApi::OnHostnamePut(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);

        std::string body;
        const bool bodyRead = ReadBody(req, body);
        self->_http.LogRequest(req, bodyRead ? body.c_str() : nullptr);

        if (!self->HasJsonContentType(req))
            return self->_http.Respond(req, 415, RestCodec::EncodeError(Core::ErrorCode::BadRequest));

        if (!bodyRead)
        {
            httpd_resp_set_hdr(req, "Connection", "close");
            return self->Reply(req, Core::ErrorCode::BadRequest);
        }

        if (!self->_hostnameApply) return self->Reply(req, Core::ErrorCode::NotAvailable);

        std::string hostname;
        const Core::ErrorCode error = RestCodec::DecodeHostnameBody(body.c_str(), body.size(), hostname);
        if (error != Core::ErrorCode::None) return self->Reply(req, error);

        const Core::ErrorCode applied = self->_hostnameApply(hostname);
        if (applied != Core::ErrorCode::None) return self->Reply(req, applied);

        return self->_http.Respond(req, 200, RestCodec::EncodeOk());
    }

    esp_err_t RestApi::OnWifiPut(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);

        std::string body;
        const bool bodyRead = ReadBody(req, body);

        // The body holds the password: it is never written to the log.
        self->_http.LogRequest(req, "(hidden: it contains the password)");

        if (!self->HasJsonContentType(req))
            return self->_http.Respond(req, 415, RestCodec::EncodeError(Core::ErrorCode::BadRequest));

        if (!bodyRead)
        {
            httpd_resp_set_hdr(req, "Connection", "close");
            return self->Reply(req, Core::ErrorCode::BadRequest);
        }

        Core::WifiCredentials credentials;
        const Core::ErrorCode error = RestCodec::DecodeWifiBody(body.c_str(), body.size(), credentials);
        if (error != Core::ErrorCode::None) return self->Reply(req, error);

        if (!self->_wifiApply) return self->Reply(req, Core::ErrorCode::Internal);
        const Core::ErrorCode applied = self->_wifiApply(credentials);
        if (applied != Core::ErrorCode::None) return self->Reply(req, applied);

        return self->_http.Respond(req, 200, RestCodec::EncodeOk());
    }

    template <typename Decoder>
    esp_err_t RestApi::HandleWrite(httpd_req_t* req, Decoder decode, const bool needsLogin)
    {
        if (needsLogin && !_http.Authorized(req)) return _http.Deny(req);
        std::string body;
        const bool bodyRead = ReadBody(req, body);

        _http.LogRequest(req, bodyRead ? body.c_str() : nullptr);

        if (!HasJsonContentType(req))
            return _http.Respond(req, 415, RestCodec::EncodeError(Core::ErrorCode::BadRequest));

        if (!bodyRead)
        {
            // Too large or missing: an unread body would be taken for the next request, so close the connection.
            httpd_resp_set_hdr(req, "Connection", "close");
            return Reply(req, Core::ErrorCode::BadRequest);
        }

        Core::Command command;
        const Core::ErrorCode error = decode(body.c_str(), body.size(), command);
        if (error != Core::ErrorCode::None) return Reply(req, error);

        return Submit(req, command);
    }

    esp_err_t RestApi::Submit(httpd_req_t* req, const Core::Command& command)
    {
        RestTicket* ticket = RestTicket::Create();
        if (ticket == nullptr) return Reply(req, Core::ErrorCode::Internal);

        Incoming incoming;
        incoming.command = command;
        incoming.ticket = ticket;

        if (!_commands.Push(incoming))
        {
            ticket->Release();  // the control task will never see it: drop both references
            ticket->Release();
            return Reply(req, Core::ErrorCode::Internal);
        }

        const Core::ErrorCode result = ticket->Wait(kWriteTimeoutMs);
        ticket->Release();
        return Reply(req, result);
    }

    esp_err_t RestApi::Reply(httpd_req_t* req, const Core::ErrorCode result)
    {
        const std::string body = result == Core::ErrorCode::None ? RestCodec::EncodeOk() : RestCodec::EncodeError(result);
        return _http.Respond(req, RestCodec::HttpStatus(result), body);
    }

    // ---- the login

    bool RestApi::ReadSecretBody(httpd_req_t* req, std::string& body, esp_err_t& answered)
    {
        const bool bodyRead = ReadBody(req, body);   // never logged: it holds a password

        if (!HasJsonContentType(req))
        {
            answered = _http.Respond(req, 415, RestCodec::EncodeError(Core::ErrorCode::BadRequest));
            return false;
        }
        if (!bodyRead)
        {
            httpd_resp_set_hdr(req, "Connection", "close");
            answered = Reply(req, Core::ErrorCode::BadRequest);
            return false;
        }
        return true;
    }

    esp_err_t RestApi::OnLogin(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        Core::Auth* auth = self->_http.Auth();
        if (auth == nullptr) return self->Reply(req, Core::ErrorCode::NotAvailable);

        std::string body;
        esp_err_t answered = ESP_OK;
        if (!self->ReadSecretBody(req, body, answered)) return answered;

        std::string user, password;
        const Core::ErrorCode error = RestCodec::DecodeLoginBody(body.c_str(), body.size(), user, password);
        if (error != Core::ErrorCode::None) return self->Reply(req, error);

        std::string token;
        switch (auth->Login(user, password, token))
        {
            case Core::LoginResult::Ok:
                return self->_http.Respond(req, 200, RestCodec::EncodeLogin(token, auth->User(), auth->IsDefault()), false, true);
            case Core::LoginResult::Locked:
                return self->Reply(req, Core::ErrorCode::TooManyAttempts);
            case Core::LoginResult::WrongCredentials:
                break;
        }
        return self->Reply(req, Core::ErrorCode::Unauthorized);
    }

    esp_err_t RestApi::OnLogout(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (self->_http.Auth() != nullptr) self->_http.Auth()->Logout(HttpServer::BearerToken(req));
        return self->_http.Respond(req, 200, RestCodec::EncodeOk());
    }

    esp_err_t RestApi::OnSession(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        Core::Auth* auth = self->_http.Auth();
        const bool authenticated = auth != nullptr && auth->Check(HttpServer::BearerToken(req));
        return self->_http.Respond(req, 200, RestCodec::EncodeSession(authenticated, authenticated ? auth->User() : std::string(),
                                                                       authenticated && auth->IsDefault()));
    }

    esp_err_t RestApi::OnPassword(httpd_req_t* req)
    {
        RestApi* self = Self(req);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);
        Core::Auth* auth = self->_http.Auth();

        std::string body;
        esp_err_t answered = ESP_OK;
        if (!self->ReadSecretBody(req, body, answered)) return answered;

        std::string current, user, password;
        const Core::ErrorCode error = RestCodec::DecodePasswordBody(body.c_str(), body.size(), current, user, password);
        if (error != Core::ErrorCode::None) return self->Reply(req, error);
        if (user.empty()) user = auth->User();      // only the password changes

        return self->Reply(req, auth->Change(HttpServer::BearerToken(req), current, user, password));
    }
}
