#include <gtest/gtest.h>

#include "../support/Fakes.h"
#include "core/HostnameConfig.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    TEST(HostnameConfigTest, NothingIsChosenAtFirst)
    {
        Fakes::FakeStore store;
        EXPECT_EQ(LoadHostname(store), "");
    }

    TEST(HostnameConfigTest, ASavedNameComesBack)
    {
        Fakes::FakeStore store;
        ASSERT_TRUE(SaveHostname(store, "garden-pump"));
        EXPECT_EQ(LoadHostname(store), "garden-pump");
        EXPECT_GE(store.commitCount, 1);
    }

    TEST(HostnameConfigTest, AnEmptyNameGoesBackToTheDefault)
    {
        Fakes::FakeStore store;
        ASSERT_TRUE(SaveHostname(store, "garden-pump"));
        ASSERT_TRUE(SaveHostname(store, ""));
        EXPECT_EQ(LoadHostname(store), "");
    }

    TEST(HostnameConfigTest, ANameThatIsNotAHostnameIsRefusedAndNothingChanges)
    {
        Fakes::FakeStore store;
        ASSERT_TRUE(SaveHostname(store, "pump"));
        for (const char* bad : {"-pump", "pump-", "pu mp", "pump.local", "pump_1", "bomba!", "ñandú"})
            EXPECT_FALSE(SaveHostname(store, bad)) << bad;
        EXPECT_FALSE(SaveHostname(store, std::string(64, 'a')));            // 63 letters at most
        EXPECT_EQ(LoadHostname(store), "pump");
        EXPECT_TRUE(SaveHostname(store, std::string(63, 'a')));
    }

    TEST(HostnameConfigTest, ADamagedSavedValueCountsAsNone)
    {
        Fakes::FakeStore store;
        store.strings["net.host"] = "not valid!";
        EXPECT_EQ(LoadHostname(store), "");
    }

    TEST(HostnameConfigTest, AFailingStoreIsReported)
    {
        Fakes::FakeStore store;
        store.failCommits = true;
        EXPECT_FALSE(SaveHostname(store, "pump"));
    }
}

#include "../support/Main.h"
