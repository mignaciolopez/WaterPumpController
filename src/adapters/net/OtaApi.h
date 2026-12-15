#pragma once

#include <atomic>
#include <functional>

#include "adapters/net/HttpServer.h"

namespace CE::Adapters
{
    /// POST /api/v1/firmware: the body is the firmware file (raw bytes). It is streamed into the other flash
    /// slot, checked, and made the next boot image; the device then restarts (OnInstalled).
    ///
    /// The HTTP server has a single task: while the file arrives, the page and the other endpoints do not answer.
    /// Progress is shown by the browser (it knows how much it has sent).
    class OtaApi
    {
    public:
        explicit OtaApi(HttpServer& http) : _http(http) {}

        /// Called before anything is written: must turn the pump off and lock it out. False = could not.
        void SetPrepare(std::function<bool()> prepare) { _prepare = std::move(prepare); }

        /// Called once the new firmware is installed and the answer has been sent: restart the device.
        void SetOnInstalled(std::function<void()> onInstalled) { _onInstalled = std::move(onInstalled); }

        /// True from the start of an upload until it ends (the network watchdog must not restart the device).
        [[nodiscard]] bool Busy() const { return _busy.load(); }

        bool Begin();

    private:
        static esp_err_t OnUpload(httpd_req_t* req);

        esp_err_t Fail(httpd_req_t* req, int status, const char* why);

        HttpServer& _http;
        std::function<bool()> _prepare;
        std::function<void()> _onInstalled;
        std::atomic<bool> _busy{false};
    };
}
