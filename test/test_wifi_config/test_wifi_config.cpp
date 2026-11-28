#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include "core/WifiConfig.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    TEST(WifiCheckTest, AcceptsANormalNetwork)
    {
        EXPECT_EQ(CheckWifi({"Home", "12345678"}), WifiCheck::Ok);
        EXPECT_EQ(CheckWifi({std::string(32, 'a'), std::string(63, 'b')}), WifiCheck::Ok);
    }

    TEST(WifiCheckTest, AcceptsAnOpenNetwork)
    {
        EXPECT_EQ(CheckWifi({"Cafe", ""}), WifiCheck::Ok);
    }

    TEST(WifiCheckTest, RejectsABadNetworkName)
    {
        EXPECT_EQ(CheckWifi({"", "12345678"}), WifiCheck::SsidInvalid);
        EXPECT_EQ(CheckWifi({std::string(33, 'a'), "12345678"}), WifiCheck::SsidInvalid);
    }

    TEST(WifiCheckTest, RejectsAShortOrLongPassword)
    {
        EXPECT_EQ(CheckWifi({"Home", "1234567"}), WifiCheck::PasswordInvalid);
        EXPECT_EQ(CheckWifi({"Home", std::string(64, 'x')}), WifiCheck::PasswordInvalid);
    }

    TEST(WifiStoreTest, SavedCredentialsComeBack)
    {
        Fakes::FakeStore store;
        ASSERT_TRUE(SaveWifi(store, {"Home", "secret123"}));

        WifiCredentials loaded;
        ASSERT_TRUE(LoadWifi(store, loaded));
        EXPECT_EQ(loaded.ssid, "Home");
        EXPECT_EQ(loaded.password, "secret123");
    }

    TEST(WifiStoreTest, NothingSavedMeansTheBuildDefaultsApply)
    {
        Fakes::FakeStore store;
        WifiCredentials loaded{"Default", "pw"};

        EXPECT_FALSE(LoadWifi(store, loaded));
        EXPECT_EQ(loaded.ssid, "Default");
    }

    TEST(WifiStoreTest, ReportsAWriteFailure)
    {
        Fakes::FakeStore store;
        store.failCommits = true;
        EXPECT_FALSE(SaveWifi(store, {"Home", "secret123"}));
    }

    TEST(WifiTrialTest, SucceedsOnceConnectedToTheNewNetwork)
    {
        WifiTrial trial;
        trial.Start(1000);

        EXPECT_EQ(trial.Tick(5000, true), WifiTrial::Result::Succeeded);
        EXPECT_FALSE(trial.Active());
    }

    TEST(WifiTrialTest, IgnoresAConnectionRightAfterStartingBecauseItIsTheOldOne)
    {
        WifiTrial trial;
        trial.Start(1000);

        EXPECT_EQ(trial.Tick(1500, true), WifiTrial::Result::Pending);
        EXPECT_TRUE(trial.Active());
        EXPECT_EQ(trial.Tick(4100, true), WifiTrial::Result::Succeeded);
    }

    TEST(WifiTrialTest, FailsWhenItNeverConnects)
    {
        WifiTrial trial;
        trial.Start(1000);

        EXPECT_EQ(trial.Tick(20000, false), WifiTrial::Result::Pending);
        EXPECT_EQ(trial.Tick(31000, false), WifiTrial::Result::Failed);
        EXPECT_FALSE(trial.Active());
    }

    TEST(WifiTrialTest, SurvivesTheTimerWrappingAround)
    {
        WifiTrial trial;
        trial.Start(0xFFFFFF00u);

        EXPECT_EQ(trial.Tick(5000, true), WifiTrial::Result::Succeeded);
    }

    TEST(WifiTrialTest, DoesNothingWhenNotStarted)
    {
        WifiTrial trial;
        EXPECT_EQ(trial.Tick(99999, true), WifiTrial::Result::Pending);
    }
}

#include "../support/Main.h"
