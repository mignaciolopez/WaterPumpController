#include "core/Auth.h"

#include <cstring>

namespace CE::Core
{
    namespace
    {
        constexpr const char* kKeyUser = "auth.user";
        constexpr const char* kKeySalt = "auth.salt";
        constexpr const char* kKeyHash = "auth.hash";

        std::string ToHex(const uint8_t* data, const size_t size)
        {
            static const char digits[] = "0123456789abcdef";
            std::string out;
            out.reserve(size * 2);
            for (size_t i = 0; i < size; ++i)
            {
                out.push_back(digits[data[i] >> 4]);
                out.push_back(digits[data[i] & 0x0F]);
            }
            return out;
        }

        bool FromHex(const std::string& text, uint8_t* out, const size_t size)
        {
            if (text.size() != size * 2) return false;
            const auto nibble = [](const char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                return -1;
            };
            for (size_t i = 0; i < size; ++i)
            {
                const int high = nibble(text[i * 2]);
                const int low = nibble(text[i * 2 + 1]);
                if (high < 0 || low < 0) return false;
                out[i] = static_cast<uint8_t>(high << 4 | low);
            }
            return true;
        }

        // Takes the same time wherever the first difference is.
        bool SameBytes(const uint8_t* a, const uint8_t* b, const size_t size)
        {
            uint8_t difference = 0;
            for (size_t i = 0; i < size; ++i) difference |= static_cast<uint8_t>(a[i] ^ b[i]);
            return difference == 0;
        }

        bool SameText(const std::string& a, const std::string& b)
        {
            uint8_t difference = a.size() == b.size() ? 0 : 1;
            const size_t common = a.size() < b.size() ? a.size() : b.size();
            for (size_t i = 0; i < common; ++i) difference |= static_cast<uint8_t>(a[i] ^ b[i]);
            return difference == 0;
        }
    }

    Auth::Auth(IPasswordHasher& hasher, IStore& store, std::function<uint32_t()> nowS)
        : _hasher(hasher), _store(store), _nowS(std::move(nowS))
    {
    }

    bool Auth::IsValidUser(const std::string& user)
    {
        if (user.empty() || user.size() > kMaxUserLength) return false;
        for (const char c : user)
        {
            const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
            if (!ok) return false;
        }
        return true;
    }

    bool Auth::IsValidPassword(const std::string& password)
    {
        if (password.size() < kMinPasswordLength || password.size() > kMaxPasswordLength) return false;
        for (const char c : password)
            if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return false;   // no control characters
        return true;
    }

    void Auth::Load()
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _default = true;
        _user = kDefaultUser;

        std::string user, salt, hash;
        uint8_t saltBytes[kSaltBytes];
        uint8_t hashBytes[IPasswordHasher::kHashBytes];
        if (!_store.GetString(kKeyUser, user) || !_store.GetString(kKeySalt, salt) || !_store.GetString(kKeyHash, hash)) return;
        if (!IsValidUser(user) || !FromHex(salt, saltBytes, sizeof saltBytes) || !FromHex(hash, hashBytes, sizeof hashBytes)) return;

        _user = user;
        std::memcpy(_salt, saltBytes, sizeof _salt);
        std::memcpy(_hash, hashBytes, sizeof _hash);
        _default = false;
    }

    void Auth::Hash(const std::string& password, const uint8_t* salt, uint8_t out[IPasswordHasher::kHashBytes]) const
    {
        _hasher.Derive(password, salt, kSaltBytes, kIterations, out);
    }

    bool Auth::PasswordMatches(const std::string& password) const
    {
        if (_default) return SameText(password, kDefaultPassword);
        uint8_t derived[IPasswordHasher::kHashBytes];
        Hash(password, _salt, derived);
        return SameBytes(derived, _hash, sizeof derived);
    }

    void Auth::DropExpired(const uint32_t now)
    {
        for (size_t i = 0; i < _sessions.size();)
        {
            if (static_cast<uint32_t>(now - _sessions[i].lastUsedS) > kSessionIdleS) _sessions.erase(_sessions.begin() + static_cast<long>(i));
            else ++i;
        }
    }

    LoginResult Auth::Login(const std::string& user, const std::string& password, std::string& token)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        const uint32_t now = _nowS();

        if (_locked)
        {
            if (static_cast<uint32_t>(now - _lockedAtS) < kLockS) return LoginResult::Locked;
            _locked = false;
            _failures = 0;
        }

        // Both are always checked, so a wrong user and a wrong password cost the same.
        const bool userRight = SameText(user, _user);
        const bool passwordRight = PasswordMatches(password);
        if (!userRight || !passwordRight)
        {
            if (++_failures >= kMaxFailures)
            {
                _locked = true;
                _lockedAtS = now;
            }
            return LoginResult::WrongCredentials;
        }

        _failures = 0;
        DropExpired(now);
        if (_sessions.size() >= kMaxSessions) _sessions.erase(_sessions.begin());   // the oldest makes room

        uint8_t random[16];
        _hasher.Random(random, sizeof random);
        token = ToHex(random, sizeof random);
        _sessions.push_back({token, now});
        return LoginResult::Ok;
    }

    bool Auth::Check(const std::string& token)
    {
        if (token.empty()) return false;
        std::lock_guard<std::mutex> lock(_mutex);
        const uint32_t now = _nowS();
        DropExpired(now);
        for (Session& session : _sessions)
        {
            if (SameText(session.token, token))
            {
                session.lastUsedS = now;
                return true;
            }
        }
        return false;
    }

    void Auth::Logout(const std::string& token)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        for (size_t i = 0; i < _sessions.size(); ++i)
        {
            if (SameText(_sessions[i].token, token))
            {
                _sessions.erase(_sessions.begin() + static_cast<long>(i));
                return;
            }
        }
    }

    ErrorCode Auth::Change(const std::string& token, const std::string& currentPassword, const std::string& newUser,
                           const std::string& newPassword)
    {
        if (!Check(token)) return ErrorCode::Unauthorized;

        std::lock_guard<std::mutex> lock(_mutex);
        if (!PasswordMatches(currentPassword)) return ErrorCode::Unauthorized;
        if (!IsValidUser(newUser) || !IsValidPassword(newPassword)) return ErrorCode::InvalidValue;

        uint8_t salt[kSaltBytes];
        uint8_t hash[IPasswordHasher::kHashBytes];
        _hasher.Random(salt, sizeof salt);
        Hash(newPassword, salt, hash);

        if (!_store.SetString(kKeyUser, newUser) || !_store.SetString(kKeySalt, ToHex(salt, sizeof salt)) ||
            !_store.SetString(kKeyHash, ToHex(hash, sizeof hash)) || !_store.Commit())
            return ErrorCode::Internal;

        _user = newUser;
        std::memcpy(_salt, salt, sizeof _salt);
        std::memcpy(_hash, hash, sizeof _hash);
        _default = false;

        // Whoever was logged in with the old password is out; the one who changed it stays.
        for (size_t i = 0; i < _sessions.size();)
        {
            if (SameText(_sessions[i].token, token)) ++i;
            else _sessions.erase(_sessions.begin() + static_cast<long>(i));
        }
        return ErrorCode::None;
    }

    bool Auth::IsDefault() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _default;
    }

    std::string Auth::User() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _user;
    }
}
