#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace CE::Core
{
    /// What the login needs from the platform: a slow salted password hash and random bytes.
    /// (On the device: PBKDF2-HMAC-SHA256 of mbedTLS and the hardware random number generator.)
    class IPasswordHasher
    {
    public:
        static constexpr size_t kHashBytes = 32;

        virtual ~IPasswordHasher() = default;

        /// PBKDF2-HMAC-SHA256 of the password with the salt, `iterations` rounds, 32 bytes out.
        virtual void Derive(const std::string& password, const uint8_t* salt, size_t saltBytes, uint32_t iterations,
                            uint8_t out[kHashBytes]) = 0;

        /// Fills `out` with unpredictable bytes.
        virtual void Random(uint8_t* out, size_t bytes) = 0;
    };
}
