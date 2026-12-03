#include "adapters/net/WebUi.h"

#include <cstring>
#include <string>

#include "adapters/platform/EspFirmware.h"

// The page, gzip-compressed by scripts/build_info.py and placed by board_build.embed_files in platformio.ini.
extern const char kIndexStart[] asm("_binary_web_index_html_gz_start");
extern const char kIndexEnd[] asm("_binary_web_index_html_gz_end");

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

        // The build marker the page compares with the firmware's (<meta name="page-build">) was put into it when it was built.
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, kIndexStart, static_cast<ssize_t>(kIndexEnd - kIndexStart));
    }
}
