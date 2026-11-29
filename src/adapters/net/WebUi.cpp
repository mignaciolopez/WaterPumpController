#include "adapters/net/WebUi.h"

#include <cstring>
#include <string>

#include "adapters/platform/EspFirmware.h"

// Placed by board_build.embed_txtfiles in platformio.ini (NUL-terminated).
extern const char kIndexStart[] asm("_binary_web_index_html_start");
extern const char kIndexEnd[] asm("_binary_web_index_html_end");

namespace CE::Adapters
{
    namespace
    {
        constexpr const char* kBuildPlaceholder = "__BUILD__";   // in web/index.html: <meta name="page-build" content="__BUILD__">
    }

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

        // The page is the same until the firmware changes, so the browser may keep it for a day and open it even when the
        // device is off (the page then shows "not connected"). Its build is put into the page, and the page compares it with
        // the firmware's: after an update it offers to reload. A reload asks again with the ETag: 304 if nothing changed.
        const Core::FirmwareInfo firmware = EspFirmware::Read();
        const std::string build = firmware.version + "|" + firmware.buildTime;
        const std::string etag = "\"" + build + "\"";

        httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
        httpd_resp_set_hdr(req, "ETag", etag.c_str());

        char given[128];
        if (httpd_req_get_hdr_value_str(req, "If-None-Match", given, sizeof given) == ESP_OK && etag == given)
        {
            httpd_resp_set_status(req, "304 Not Modified");
            return httpd_resp_send(req, nullptr, 0);
        }

        httpd_resp_set_type(req, "text/html; charset=utf-8");

        const size_t length = static_cast<size_t>(kIndexEnd - kIndexStart) - 1;   // minus the terminating NUL
        const char* marker = strstr(kIndexStart, kBuildPlaceholder);
        if (marker == nullptr) return httpd_resp_send(req, kIndexStart, length);

        const size_t before = static_cast<size_t>(marker - kIndexStart);
        const size_t markerLength = strlen(kBuildPlaceholder);
        if (httpd_resp_send_chunk(req, kIndexStart, before) != ESP_OK) return ESP_FAIL;
        if (httpd_resp_send_chunk(req, build.c_str(), build.size()) != ESP_OK) return ESP_FAIL;
        if (httpd_resp_send_chunk(req, marker + markerLength, length - before - markerLength) != ESP_OK) return ESP_FAIL;
        return httpd_resp_send_chunk(req, nullptr, 0);
    }
}
