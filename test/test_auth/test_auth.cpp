#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include <cstring>

#include "core/Auth.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    // Not a real hash: just something that depends on the password and the salt, and a counter for the "random" bytes.
    class FakeHasher final : public IPasswordHasher
    {
    public:
        void Derive(const std::string& password, const uint8_t* salt, const size_t saltBytes, const uint32_t iterations,
                    uint8_t out[kHashBytes]) override
        {
            lastIterations = iterations;
            uint64_t state = 1469598103934665603ull;       // FNV-1a over password then salt
            const auto mix = [&state](const uint8_t byte) { state = (state ^ byte) * 1099511628211ull; };
            for (const char c : password) mix(static_cast<uint8_t>(c));
            for (size_t s = 0; s < saltBytes; ++s) mix(salt[s]);
            for (size_t i = 0; i < kHashBytes; ++i)
            {
                mix(static_cast<uint8_t>(i));
                out[i] = static_cast<uint8_t>(state >> 24);
            }
        }

        void Random(uint8_t* out, const size_t bytes) override
        {
            for (size_t i = 0; i < bytes; ++i) out[i] = static_cast<uint8_t>(++counter * 37);
        }

        uint32_t lastIterations = 0;
        unsigned counter = 0;
    };

    class AuthTest : public ::testing::Test
    {
    protected:
        FakeHasher hasher;
        Fakes::FakeStore store;
        uint32_t now = 1000;
        Auth auth{hasher, store, [this] { return now; }};

        void SetUp() override { auth.Load(); }

        std::string LoginAdmin()
        {
            std::string token;
            EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Ok);
            return token;
        }
    };

    TEST_F(AuthTest, TheDefaultIsAdminAdmin)
    {
        EXPECT_TRUE(auth.IsDefault());
        EXPECT_EQ(auth.User(), "admin");

        std::string token;
        EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Ok);
        EXPECT_EQ(token.size(), 32u);
        EXPECT_TRUE(auth.Check(token));
    }

    TEST_F(AuthTest, AWrongUserOrPasswordIsRefused)
    {
        std::string token;
        EXPECT_EQ(auth.Login("admin", "wrong", token), LoginResult::WrongCredentials);
        EXPECT_EQ(auth.Login("root", "admin", token), LoginResult::WrongCredentials);
        EXPECT_TRUE(token.empty());
    }

    TEST_F(AuthTest, TokensAreUnknownUntilALogin)
    {
        EXPECT_FALSE(auth.Check(""));
        EXPECT_FALSE(auth.Check("abc"));
    }

    TEST_F(AuthTest, EachLoginGetsItsOwnToken)
    {
        const std::string a = LoginAdmin();
        const std::string b = LoginAdmin();
        EXPECT_NE(a, b);
        EXPECT_TRUE(auth.Check(a));
        EXPECT_TRUE(auth.Check(b));
    }

    TEST_F(AuthTest, ALogoutEndsTheSession)
    {
        const std::string token = LoginAdmin();
        auth.Logout(token);
        EXPECT_FALSE(auth.Check(token));
    }

    TEST_F(AuthTest, ASessionEndsAfterHalfAnHourWithoutUse)
    {
        const std::string token = LoginAdmin();
        now += Auth::kSessionIdleS;
        EXPECT_TRUE(auth.Check(token));            // exactly at the limit, and this use renews it
        now += Auth::kSessionIdleS + 1;
        EXPECT_FALSE(auth.Check(token));
    }

    TEST_F(AuthTest, UsingASessionKeepsItAlive)
    {
        const std::string token = LoginAdmin();
        for (int i = 0; i < 5; ++i)
        {
            now += Auth::kSessionIdleS - 10;
            EXPECT_TRUE(auth.Check(token));
        }
    }

    TEST_F(AuthTest, OnlyAFewSessionsAtOnceAndTheOldestMakesRoom)
    {
        const std::string first = LoginAdmin();
        for (size_t i = 1; i < Auth::kMaxSessions; ++i) LoginAdmin();
        EXPECT_TRUE(auth.Check(first));

        const std::string extra = LoginAdmin();
        EXPECT_TRUE(auth.Check(extra));
        EXPECT_FALSE(auth.Check(first));       // the first one stored is the one that goes
    }

    TEST_F(AuthTest, FiveWrongAttemptsLockTheLoginForAMinute)
    {
        std::string token;
        for (int i = 0; i < Auth::kMaxFailures; ++i) EXPECT_EQ(auth.Login("admin", "no", token), LoginResult::WrongCredentials);

        EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Locked);   // even the right one
        now += Auth::kLockS - 1;
        EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Locked);
        now += 1;
        EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Ok);
    }

    TEST_F(AuthTest, ARightLoginForgetsTheWrongOnes)
    {
        std::string token;
        for (int i = 0; i < Auth::kMaxFailures - 1; ++i) EXPECT_EQ(auth.Login("admin", "no", token), LoginResult::WrongCredentials);
        EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Ok);
        for (int i = 0; i < Auth::kMaxFailures - 1; ++i) EXPECT_EQ(auth.Login("admin", "no", token), LoginResult::WrongCredentials);
        EXPECT_EQ(auth.Login("admin", "admin", token), LoginResult::Ok);       // not locked: the count started again
    }

    TEST_F(AuthTest, ChangingTheCredentialsNeedsALoginAndTheCurrentPassword)
    {
        EXPECT_EQ(auth.Change("nope", "admin", "tank", "secret1"), ErrorCode::Unauthorized);
        const std::string token = LoginAdmin();
        EXPECT_EQ(auth.Change(token, "wrong", "tank", "secret1"), ErrorCode::Unauthorized);
        EXPECT_TRUE(auth.IsDefault());
    }

    TEST_F(AuthTest, TheNewCredentialsWorkAndTheOldOnesDoNot)
    {
        const std::string token = LoginAdmin();
        EXPECT_EQ(auth.Change(token, "admin", "tank", "secret1"), ErrorCode::None);
        EXPECT_FALSE(auth.IsDefault());
        EXPECT_EQ(auth.User(), "tank");

        std::string t;
        EXPECT_EQ(auth.Login("admin", "admin", t), LoginResult::WrongCredentials);
        EXPECT_EQ(auth.Login("tank", "admin", t), LoginResult::WrongCredentials);
        EXPECT_EQ(auth.Login("tank", "secret1", t), LoginResult::Ok);
    }

    TEST_F(AuthTest, TheOtherSessionsEndWhenTheCredentialsChange)
    {
        const std::string mine = LoginAdmin();
        const std::string other = LoginAdmin();
        EXPECT_EQ(auth.Change(mine, "admin", "admin", "secret1"), ErrorCode::None);
        EXPECT_TRUE(auth.Check(mine));
        EXPECT_FALSE(auth.Check(other));
    }

    TEST_F(AuthTest, NeitherAWeakPasswordNorABadUserIsAccepted)
    {
        const std::string token = LoginAdmin();
        EXPECT_EQ(auth.Change(token, "admin", "tank", "12345"), ErrorCode::InvalidValue);                 // too short
        EXPECT_EQ(auth.Change(token, "admin", "tank", std::string(65, 'a')), ErrorCode::InvalidValue);    // too long
        EXPECT_EQ(auth.Change(token, "admin", "tank", "bad\npass"), ErrorCode::InvalidValue);
        EXPECT_EQ(auth.Change(token, "admin", "", "secret1"), ErrorCode::InvalidValue);
        EXPECT_EQ(auth.Change(token, "admin", "a b", "secret1"), ErrorCode::InvalidValue);
        EXPECT_TRUE(auth.IsDefault());                                                                    // nothing changed
    }

    TEST_F(AuthTest, ThePasswordIsNeverStoredAsText)
    {
        const std::string token = LoginAdmin();
        ASSERT_EQ(auth.Change(token, "admin", "tank", "secret1"), ErrorCode::None);

        std::string user, salt, hash;
        ASSERT_TRUE(store.GetString("auth.user", user));
        ASSERT_TRUE(store.GetString("auth.salt", salt));
        ASSERT_TRUE(store.GetString("auth.hash", hash));
        EXPECT_EQ(user, "tank");
        EXPECT_EQ(salt.size(), Auth::kSaltBytes * 2);
        EXPECT_EQ(hash.size(), IPasswordHasher::kHashBytes * 2);
        EXPECT_EQ(hash.find("secret1"), std::string::npos);
        EXPECT_EQ(salt.find("secret1"), std::string::npos);
        EXPECT_EQ(hasher.lastIterations, Auth::kIterations);
    }

    TEST_F(AuthTest, TheSavedCredentialsSurviveARestart)
    {
        const std::string token = LoginAdmin();
        ASSERT_EQ(auth.Change(token, "admin", "tank", "secret1"), ErrorCode::None);

        Auth restarted(hasher, store, [this] { return now; });
        restarted.Load();
        EXPECT_FALSE(restarted.IsDefault());

        std::string t;
        EXPECT_EQ(restarted.Login("tank", "secret1", t), LoginResult::Ok);
        EXPECT_EQ(restarted.Login("admin", "admin", t), LoginResult::WrongCredentials);
        EXPECT_FALSE(restarted.Check(token));    // sessions are not kept over a restart
    }

    TEST_F(AuthTest, DamagedSavedCredentialsFallBackToTheDefault)
    {
        store.SetString("auth.user", "tank");
        store.SetString("auth.salt", "zz");
        store.SetString("auth.hash", "zz");
        store.Commit();

        Auth restarted(hasher, store, [this] { return now; });
        restarted.Load();
        EXPECT_TRUE(restarted.IsDefault());
        std::string t;
        EXPECT_EQ(restarted.Login("admin", "admin", t), LoginResult::Ok);
    }

    TEST_F(AuthTest, TheSameNewPasswordGetsADifferentSaltEachTime)
    {
        const std::string token = LoginAdmin();
        ASSERT_EQ(auth.Change(token, "admin", "tank", "secret1"), ErrorCode::None);
        std::string salt1, hash1, salt2, hash2;
        store.GetString("auth.salt", salt1);
        store.GetString("auth.hash", hash1);
        ASSERT_EQ(auth.Change(token, "secret1", "tank", "secret1"), ErrorCode::None);
        store.GetString("auth.salt", salt2);
        store.GetString("auth.hash", hash2);
        EXPECT_NE(salt1, salt2);
        EXPECT_NE(hash1, hash2);
    }

    TEST_F(AuthTest, ChangingFailsWhenItCannotBeSaved)
    {
        const std::string token = LoginAdmin();
        store.failCommits = true;
        EXPECT_EQ(auth.Change(token, "admin", "tank", "secret1"), ErrorCode::Internal);
        EXPECT_TRUE(auth.IsDefault());
    }
}

#include "../support/Main.h"
