#include "adapters/net/WebUi.h"

// Placed by board_build.embed_txtfiles in platformio.ini (NUL-terminated).
extern const char kIndexStart[] asm("_binary_web_index_html_start");
extern const char kIndexEnd[] asm("_binary_web_index_html_end");

namespace CE::Adapters
{
    bool WebUi::Begin()
    {
        const httpd_uri_t routes[] = {
            {"/",           HTTP_GET, &WebUi::OnIndex, this},
            {"/index.html", HTTP_GET, &WebUi::OnIndex, this},
        };
        for (const httpd_uri_t& route : routes)
            if (httpd_register_uri_handler(_http.Handle(), &route) != ESP_OK) return false;
        return true;
    }

    esp_err_t WebUi::OnIndex(httpd_req_t* req)
    {
        WebUi* self = static_cast<WebUi*>(req->user_ctx);
        self->_http.LogRequest(req, nullptr);
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
        const size_t length = static_cast<size_t>(kIndexEnd - kIndexStart) - 1;   // minus the terminating NUL
        return httpd_resp_send(req, kIndexStart, length);
    }
}
