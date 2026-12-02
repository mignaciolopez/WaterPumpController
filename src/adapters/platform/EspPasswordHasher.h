#pragma once

#include <esp_random.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>

#include "core/ports/IPasswordHasher.h"

namespace CE::Adapters
{
    /// PBKDF2-HMAC-SHA256 from mbedTLS (hardware accelerated on the ESP32) and the hardware random number generator.
    /// (The random numbers are only truly random with WiFi on, which is always the case when a login exists.)
    class EspPasswordHasher final : public Core::IPasswordHasher
    {
    public:
        void Derive(const std::string& password, const uint8_t* salt, const size_t saltBytes, const uint32_t iterations,
                    uint8_t out[kHashBytes]) override
        {
            mbedtls_md_context_t context;
            mbedtls_md_init(&context);
            const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
            const bool ready = info != nullptr && mbedtls_md_setup(&context, info, 1) == 0;
            const int result = ready ? mbedtls_pkcs5_pbkdf2_hmac(&context, reinterpret_cast<const unsigned char*>(password.data()),
                                                                 password.size(), salt, saltBytes, iterations, kHashBytes, out)
                                     : -1;
            mbedtls_md_free(&context);
            if (result != 0) esp_fill_random(out, kHashBytes);   // a failure must never give the same "hash" twice (it would match)
        }

        void Random(uint8_t* out, const size_t bytes) override
        {
            esp_fill_random(out, bytes);
        }
    };
}
