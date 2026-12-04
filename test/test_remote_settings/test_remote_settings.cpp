#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include "core/RemoteSettings.h"
#include "core/Settings.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    Settings NodeValues()
    {
        Settings s;
        s.heightCm = 20;
        s.minLevelCm = 5;
        s.criticalLevelCm = 2;
        s.levelStopPercent = 92;
        s.distanceMarginCm = 1;
        s.filteredDistanceOffsetCm = 3;
        s.radarDelayIdleS = 4;
        s.radarDelayActiveS = 2;
        s.medianWindow = 7;
        s.weatherDelayS = 45;
        s.xkcConfirmS = 8;
        s.xkcReadIdleS = 3;
        s.xkcReadActiveS = 1;
        return s;
    }

    TEST(SensorSettingTest, TheSensorsSettingsAreTheOnesTheNodeOwns)
    {
        for (const char* name : {"heightCm", "minLevelCm", "criticalLevelCm", "levelStopPercent", "distanceMarginCm",
                                 "filteredDistanceOffsetCm", "radarDelayIdleS", "radarDelayActiveS", "medianWindow", "weatherDelayS", "xkcConfirmS",
                                 "xkcReadIdleS", "xkcReadActiveS"})
            EXPECT_TRUE(IsSensorSetting(name)) << name;

        for (const char* name : {"pumpMode", "pumpMaxTimeOnM", "remoteTimeoutIdleS", "remotePollActiveS", "batteryLowPercent", "utcOffsetHours", "levelConfirmS", "nope"})
            EXPECT_FALSE(IsSensorSetting(name)) << name;
    }

    TEST(AssignSettingTest, ChecksTheRangeButNotTheRulesBetweenSettings)
    {
        Settings s;
        EXPECT_TRUE(AssignSetting(s, "minLevelCm", 5));
        EXPECT_EQ(s.minLevelCm, 5);
        EXPECT_TRUE(AssignSetting(s, "heightCm", 20));       // below the default critical level of 20 would break the rule: not checked here

        EXPECT_FALSE(AssignSetting(s, "heightCm", 19));      // out of range (20..450)
        EXPECT_FALSE(AssignSetting(s, "nope", 1));
        EXPECT_EQ(s.heightCm, 20);
    }

    TEST(SettingsRevisionTest, ChangesWithAnySettingAndNeverIsZero)
    {
        Settings a;
        const uint32_t base = SettingsRevision(a);
        EXPECT_NE(base, 0u);
        EXPECT_EQ(SettingsRevision(Settings{}), base);        // the same settings, the same number

        Settings b = a;
        b.pumpMaxTimeOnM = 21;
        EXPECT_NE(SettingsRevision(b), base);

        Settings c = a;
        c.logLibraryLines = 0;                               // even the last one counts
        EXPECT_NE(SettingsRevision(c), base);

        Settings d = a;
        d.heightCm = 141;
        EXPECT_NE(SettingsRevision(d), SettingsRevision(b));
    }

    class RemoteSettingsTest : public ::testing::Test
    {
    protected:
        uint32_t nowMs = 1000;
        RemoteSettings remote{[this] { return nowMs; }};
    };

    TEST_F(RemoteSettingsTest, NothingIsKnownAtFirst)
    {
        const auto view = remote.Get();
        EXPECT_FALSE(view.known);
        EXPECT_FALSE(view.fresh);
        EXPECT_FALSE(remote.SyncWanted());
    }

    TEST_F(RemoteSettingsTest, AReadCopyIsFreshAndAgesWithTime)
    {
        remote.Store(NodeValues(), 1234);
        nowMs += 7500;

        const auto view = remote.Get();
        EXPECT_TRUE(view.known);
        EXPECT_TRUE(view.fresh);
        EXPECT_EQ(view.ageS, 7u);
        EXPECT_EQ(view.nodeRevision, 1234u);
        EXPECT_EQ(view.values.minLevelCm, 5);
    }

    TEST_F(RemoteSettingsTest, EveryCopyTakenInIsANewGeneration)
    {
        remote.Store(NodeValues(), 1);
        const uint32_t first = remote.Get().generation;
        remote.Store(NodeValues(), 1);                       // the same values: still news (the copy is fresh again)
        EXPECT_GT(remote.Get().generation, first);
    }

    TEST_F(RemoteSettingsTest, ACopyFromAnEarlierRunIsUsedButNotFresh)
    {
        remote.Restore(NodeValues(), 99);
        const auto view = remote.Get();
        EXPECT_TRUE(view.known);
        EXPECT_FALSE(view.fresh);
        EXPECT_EQ(view.values.levelStopPercent, 92);
    }

    TEST_F(RemoteSettingsTest, AnotherNodeMakesTheCopyOldAndAsksForANewOne)
    {
        remote.Store(NodeValues(), 1);
        remote.MarkStale();

        EXPECT_TRUE(remote.Get().known);                     // still shown, as the last copy
        EXPECT_FALSE(remote.Get().fresh);
        EXPECT_TRUE(remote.SyncWanted());

        remote.Store(NodeValues(), 2);
        EXPECT_TRUE(remote.Get().fresh);
        EXPECT_FALSE(remote.SyncWanted());                   // a read answers the request
    }

    TEST_F(RemoteSettingsTest, TheSettingsPageCanAskForARead)
    {
        remote.RequestSync();
        EXPECT_TRUE(remote.SyncWanted());
        remote.Store(NodeValues(), 1);
        EXPECT_FALSE(remote.SyncWanted());
    }

    TEST(RemoteSettingsStoreTest, TheCopyIsKeptInFlash)
    {
        Fakes::FakeStore store;
        ASSERT_TRUE(SaveRemoteSettings(store, NodeValues(), 4321));

        Settings loaded;
        uint32_t revision = 0;
        ASSERT_TRUE(LoadRemoteSettings(store, loaded, revision));
        EXPECT_EQ(revision, 4321u);
        EXPECT_EQ(loaded.heightCm, 20);
        EXPECT_EQ(loaded.minLevelCm, 5);
        EXPECT_EQ(loaded.criticalLevelCm, 2);
        EXPECT_EQ(loaded.levelStopPercent, 92);
        EXPECT_EQ(loaded.medianWindow, 7);
        EXPECT_EQ(loaded.pumpMaxTimeOnM, Settings{}.pumpMaxTimeOnM);   // only the sensors' settings are kept
    }

    TEST(RemoteSettingsStoreTest, NothingKeptMeansNoCopy)
    {
        Fakes::FakeStore store;
        Settings loaded;
        uint32_t revision = 0;
        EXPECT_FALSE(LoadRemoteSettings(store, loaded, revision));
    }

    TEST(RemoteSettingsStoreTest, ADamagedCopyIsNotUsedHalf)
    {
        Fakes::FakeStore store;
        ASSERT_TRUE(SaveRemoteSettings(store, NodeValues(), 1));
        store.values["node.heightCm"] = 5;                   // out of range

        Settings loaded;
        uint32_t revision = 0;
        EXPECT_FALSE(LoadRemoteSettings(store, loaded, revision));
        EXPECT_EQ(loaded.minLevelCm, Settings{}.minLevelCm); // nothing of it was taken
    }

    TEST(RemoteSettingsStoreTest, ASaveThatFailsSaysSo)
    {
        Fakes::FakeStore store;
        store.failCommits = true;
        EXPECT_FALSE(SaveRemoteSettings(store, NodeValues(), 1));
    }
}

#include "../support/Main.h"
