#pragma once

#include "adapters/net/HttpServer.h"

namespace CE::Adapters
{
    /// Serves the web page (web/index.html, embedded in the firmware at build time) at / and /index.html.
    class WebUi
    {
    public:
        explicit WebUi(HttpServer& http) : _http(http) {}

        bool Begin();

    private:
        static esp_err_t OnIndex(httpd_req_t* req);

        HttpServer& _http;
    };
}
