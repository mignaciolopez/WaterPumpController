#include "adapters/net/OtaApi.h"

#include <Update.h>
#include <esp_ota_ops.h>

#include <algorithm>
#include <cstdarg>
#include <memory>

#include "adapters/codec/RestCodec.h"
#include "adapters/platform/EspFirmware.h"
#include "core/MagicScanner.h"

namespace CE::Adapters
{
    namespace
    {
        constexpr const char* kTag = "OTA";
        constexpr size_t kChunkBytes = 4096;
        constexpr int kMaxTimeouts = 6;          // 6 x the server's receive timeout of silence: give up
        constexpr size_t kMinImageBytes = 100 * 1024;

        void Say(const char* format, ...) __attribute__((format(printf, 1, 2)));
        void Say(const char* format, ...)
        {
            char line[160];
            va_list args;
            va_start(args, format);
            vsnprintf(line, sizeof line, format, args);
            va_end(args);
            ESP_LOGI(kTag, "%s", line);
        }
    }

    bool OtaApi::Begin()
    {
        const httpd_uri_t route = {"/api/v1/firmware", HTTP_POST, &OtaApi::OnUpload, this};
        return httpd_register_uri_handler(_http.Handle(), &route) == ESP_OK;
    }

    esp_err_t OtaApi::Fail(httpd_req_t* req, const int status, const char* why)
    {
        ESP_LOGE(kTag, "Update refused: %s", why);
        _busy = false;
        return _http.Respond(req, status, RestCodec::EncodeError(status == 500 ? Core::ErrorCode::Internal : Core::ErrorCode::BadRequest));
    }

    esp_err_t OtaApi::OnUpload(httpd_req_t* req)
    {
        OtaApi* self = static_cast<OtaApi*>(req->user_ctx);
        self->_http.LogRequest(req, nullptr);
        if (!self->_http.Authorized(req)) return self->_http.Deny(req);

        const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
        if (target == nullptr) return self->Fail(req, 500, "no slot to write the update to");

        const size_t total = req->content_len;
        if (total < kMinImageBytes) return self->Fail(req, 400, "the file is empty or too small to be a firmware");
        if (total > target->size) return self->Fail(req, 413, "the file does not fit in the firmware slot");

        if (self->_busy.exchange(true)) return self->Fail(req, 409, "another update is already running");

        Say("Update: receiving %u bytes for slot %s", static_cast<unsigned>(total), target->label);

        if (!self->_prepare || !self->_prepare()) return self->Fail(req, 500, "could not switch the pump off");
        Say("Update: pump is off and locked out for 5 minutes");

        if (!Update.begin(total, U_FLASH))
        {
            Update.abort();
            return self->Fail(req, 500, Update.errorString());
        }

        std::unique_ptr<uint8_t[]> chunk(new (std::nothrow) uint8_t[kChunkBytes]);
        if (!chunk)
        {
            Update.abort();
            return self->Fail(req, 500, "out of memory");
        }

        Core::MagicScanner scanner(EspFirmware::Magic());
        size_t received = 0;
        int timeouts = 0;
        int lastPercent = -1;

        while (received < total)
        {
            const size_t want = std::min(kChunkBytes, total - received);
            const int n = httpd_req_recv(req, reinterpret_cast<char*>(chunk.get()), want);
            if (n == HTTPD_SOCK_ERR_TIMEOUT)
            {
                if (++timeouts >= kMaxTimeouts)
                {
                    Update.abort();
                    return self->Fail(req, 400, "the upload stalled");
                }
                continue;
            }
            if (n <= 0)
            {
                Update.abort();
                self->_busy = false;
                ESP_LOGE(kTag, "Update aborted: the connection closed after %u of %u bytes", static_cast<unsigned>(received), static_cast<unsigned>(total));
                return ESP_FAIL;
            }
            timeouts = 0;

            scanner.Feed(chunk.get(), static_cast<size_t>(n));
            if (Update.write(chunk.get(), static_cast<size_t>(n)) != static_cast<size_t>(n))
            {
                Update.abort();
                return self->Fail(req, 500, Update.errorString());
            }
            received += static_cast<size_t>(n);

            const int percent = static_cast<int>(received * 100 / total);
            if (percent / 10 != lastPercent / 10)
            {
                lastPercent = percent;
                Say("Update: %d%%", percent);
            }
        }

        if (!scanner.Found())
        {
            Update.abort();
            return self->Fail(req, 400, "the file is not a firmware of this project");
        }

        if (!Update.end(true))
        {
            Update.abort();
            return self->Fail(req, 400, Update.errorString());
        }

        Say("Update: installed. Restarting to run it; it rolls back if it fails its tests");
        const esp_err_t result = self->_http.Respond(req, 200, RestCodec::EncodeOk());
        self->_busy = false;
        if (self->_onInstalled) self->_onInstalled();
        return result;
    }
}
