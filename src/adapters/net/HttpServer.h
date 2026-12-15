#pragma once

#include <esp_http_server.h>

#include <cstdint>
#include <atomic>
#include <functional>
#include <string>

#include "core/Auth.h"
#include "core/ports/ILog.h"

namespace CE::Adapters
{
    /// The HTTP server (ESP-IDF esp_http_server) that serves both the REST API and the WebSocket.
    ///
    /// All socket work happens in the server's own task: request handlers, the close callback and the
    /// functions queued with httpd_queue_work. Other tasks must only hand work over (see WebSocketServer),
    /// never touch a socket directly.
    ///
    /// Unknown paths answer 404 and wrong methods 405, both as JSON ({"ok":false,"err":"..."}).
    class HttpServer
    {
    public:
        HttpServer(uint16_t port, Core::ILog& log);
        ~HttpServer();

        HttpServer(const HttpServer&) = delete;
        HttpServer& operator=(const HttpServer&) = delete;

        /// Starts listening. Register the routes afterwards.
        [[nodiscard]] bool Begin();

        [[nodiscard]] httpd_handle_t Handle() const { return _handle; }

        /// Called in the server task whenever a connection closes (the file descriptor may be invalid).
        /// HttpServer closes the socket right after the handler returns (esp_http_server does not when a close
        /// callback is set), so the handler must not.
        void SetCloseHandler(std::function<void(int)> handler) { _onClose = std::move(handler); }

        /// Logs "<METHOD> <uri> from <ip>" (tag REST), plus the request body for writes.
        void LogRequest(httpd_req_t* req, const char* body);

        /// Sends a JSON answer and logs "<METHOD> <uri> -> <status>" (the body too for writes and errors).
        /// `allowAnyOrigin` adds Access-Control-Allow-Origin: * (only for public, read-only documents).
        /// `hideBody`: an answer that holds a secret (a session token): it is not written to the log.
        esp_err_t Respond(httpd_req_t* req, int status, const std::string& body, bool allowAnyOrigin = false, bool hideBody = false);

        /// Sends bytes that are already gzip-compressed (the embedded page and API description), with the type of what they hold.
        /// Logs like Respond. `allowAnyOrigin` as there.
        esp_err_t RespondGzip(httpd_req_t* req, const char* contentType, const char* data, size_t size, bool allowAnyOrigin = false);

        /// The login that protects the writes, the log and the updates. Without one nothing is allowed.
        void SetAuth(Core::Auth* auth) { _auth = auth; }
        [[nodiscard]] Core::Auth* Auth() const { return _auth; }

        /// The session token of the request ("Authorization: Bearer <token>"), "" when it has none.
        static std::string BearerToken(httpd_req_t* req);

        /// True when the request carries a live session. Otherwise it is answered 401 at once: return what Deny returns.
        bool Authorized(httpd_req_t* req) const;
        esp_err_t Deny(httpd_req_t* req);

        /// Whether the web page's routine reads (GET info, state, settings, wifi: repeated every few seconds) are written
        /// to the log. Off by default; errors are always logged.
        void SetLogRoutineRequests(const bool on) { _logRoutineRequests = on; }

        /// Text form of a socket's remote address ("192.168.100.3"), "?" when unknown.
        static void PeerAddress(int socketFd, char* out, size_t size);

    private:
        static void OnClose(httpd_handle_t handle, int socketFd);
        static esp_err_t OnNotFound(httpd_req_t* req, httpd_err_code_t error);
        static esp_err_t OnMethodNotAllowed(httpd_req_t* req, httpd_err_code_t error);

        uint16_t _port;
        Core::ILog& _log;
        httpd_handle_t _handle = nullptr;
        std::function<void(int)> _onClose;
        Core::Auth* _auth = nullptr;
        std::atomic<bool> _logRoutineRequests{false};

        bool Quiet(const httpd_req_t* req) const;   // a request that is not logged unless asked for
    };
}
