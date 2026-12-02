#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "core/Messages.h"
#include "core/ports/IPasswordHasher.h"
#include "core/ports/IStore.h"

namespace CE::Core
{
    enum class LoginResult : uint8_t
    {
        Ok,
        WrongCredentials,
        Locked            // too many wrong attempts: wait
    };

    /// The login of the web page: one user, a password kept only as a salted hash, and sessions kept in memory.
    ///
    /// Until the password is changed the user is "admin" with the password "admin" (nothing is stored). A change stores the
    /// user, a random salt and the PBKDF2 hash (never the password) and ends every other session.
    /// A session is a random token the client sends with each request; it ends after 30 minutes without use, at a logout,
    /// at a restart, or when the credentials change. After 5 wrong attempts in a row logging in is refused for a minute.
    ///
    /// Safe to call from several tasks.
    class Auth
    {
    public:
        static constexpr size_t kMaxSessions = 4;
        static constexpr uint32_t kSessionIdleS = 30 * 60;
        static constexpr int kMaxFailures = 5;
        static constexpr uint32_t kLockS = 60;
        static constexpr uint32_t kIterations = 5000;
        static constexpr size_t kSaltBytes = 16;
        static constexpr size_t kMinPasswordLength = 6;
        static constexpr size_t kMaxPasswordLength = 64;
        static constexpr size_t kMaxUserLength = 32;
        static constexpr const char* kDefaultUser = "admin";
        static constexpr const char* kDefaultPassword = "admin";

        /// `nowS`: a seconds counter that only goes forward (uptime).
        Auth(IPasswordHasher& hasher, IStore& store, std::function<uint32_t()> nowS);

        /// Reads the saved user and hash. Without (or with damaged) ones the defaults apply.
        void Load();

        /// On Ok, `token` is the new session.
        LoginResult Login(const std::string& user, const std::string& password, std::string& token);

        /// Whether the token is a live session (a use keeps it alive).
        bool Check(const std::string& token);

        void Logout(const std::string& token);

        /// Sets a new user and password. The session must be live and `currentPassword` right (it is asked again so that a
        /// forgotten open page cannot lock the owner out). Unauthorized: not logged in or wrong password. InvalidValue:
        /// the new user or password is not acceptable. Internal: it could not be saved.
        ErrorCode Change(const std::string& token, const std::string& currentPassword, const std::string& newUser,
                         const std::string& newPassword);

        /// True while the user is still admin / admin.
        bool IsDefault() const;

        std::string User() const;

        static bool IsValidUser(const std::string& user);
        static bool IsValidPassword(const std::string& password);

    private:
        struct Session
        {
            std::string token;
            uint32_t lastUsedS;
        };

        bool PasswordMatches(const std::string& password) const;
        void DropExpired(uint32_t now);
        void Hash(const std::string& password, const uint8_t* salt, uint8_t out[IPasswordHasher::kHashBytes]) const;

        IPasswordHasher& _hasher;
        IStore& _store;
        std::function<uint32_t()> _nowS;

        mutable std::mutex _mutex;
        bool _default = true;
        std::string _user = kDefaultUser;
        uint8_t _salt[kSaltBytes] = {};
        uint8_t _hash[IPasswordHasher::kHashBytes] = {};
        std::vector<Session> _sessions;
        int _failures = 0;
        bool _locked = false;
        uint32_t _lockedAtS = 0;
    };
}
