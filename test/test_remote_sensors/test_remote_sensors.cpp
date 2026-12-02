#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include "core/RemoteConfig.h"
#include "core/RemoteFloatSwitch.h"
#include "core/RemoteSensors.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    class RemoteSensorsTest : public ::testing::Test
    {
    protected:
        uint32_t now = 1000;
        RemoteSensors remote{[this] { return now; }};

        static RemoteSnapshot WithXkc(const bool lowKnown, const bool lowDetecting, const bool highKnown, const bool highDetecting)
        {
            RemoteSnapshot s;
            s.low = {true, lowKnown, lowDetecting};
            s.high = {true, highKnown, highDetecting};
            return s;
        }
    };

    TEST_F(RemoteSensorsTest, NothingIsFreshBeforeTheFirstAnswer)
    {
        EXPECT_FALSE(remote.EverReceived());
        EXPECT_FALSE(remote.Fresh());
        EXPECT_EQ(remote.AgeMs(), 0u);
    }

    TEST_F(RemoteSensorsTest, AnAnswerIsFreshUntilTheTimeoutPasses)
    {
        remote.SetTimeoutMs(10000);
        remote.Store(RemoteSnapshot{});

        now += 9999;
        EXPECT_TRUE(remote.Fresh());
        now += 1;
        EXPECT_FALSE(remote.Fresh());                  // 10 s old: lost
        EXPECT_TRUE(remote.EverReceived());
        EXPECT_EQ(remote.AgeMs(), 10000u);
    }

    TEST_F(RemoteSensorsTest, WhilePausedTheDataStaysFreshAndThePauseIsNotCountedAgainstTheNode)
    {
        remote.SetTimeoutMs(10000);
        remote.Store(RemoteSnapshot{});
        now += 4000;

        remote.SetPaused(true);                        // a firmware is being installed
        now += 60000;                                  // far longer than the timeout
        EXPECT_TRUE(remote.Fresh());
        EXPECT_FALSE(remote.LinkLost());
        EXPECT_EQ(remote.AgeMs(), 4000u);              // frozen

        remote.SetPaused(false);
        EXPECT_TRUE(remote.Fresh());                   // the 60 s were not the node's fault
        now += 5999;
        EXPECT_TRUE(remote.Fresh());
        now += 1;
        EXPECT_FALSE(remote.Fresh());                  // 10 s of real silence: lost, as always
    }

    TEST_F(RemoteSensorsTest, PausingTwiceOrResumingWithoutAPauseChangesNothing)
    {
        remote.SetTimeoutMs(10000);
        remote.Store(RemoteSnapshot{});

        remote.SetPaused(false);
        remote.SetPaused(true);
        now += 5000;
        remote.SetPaused(true);                        // already paused: the pause does not start again
        now += 5000;
        remote.SetPaused(false);

        EXPECT_EQ(remote.AgeMs(), 0u);
    }

    TEST_F(RemoteSensorsTest, ANodeThatNeverAnsweredIsNotLostWhileAnUpdateRuns)
    {
        remote.SetTimeoutMs(10000);
        remote.SetPaused(true);
        now += 30000;
        EXPECT_FALSE(remote.LinkLost());

        remote.SetPaused(false);
        now += 9999;
        EXPECT_FALSE(remote.LinkLost());
        now += 1;
        EXPECT_TRUE(remote.LinkLost());
    }

    TEST_F(RemoteSensorsTest, ANewAnswerMakesItFreshAgain)
    {
        remote.SetTimeoutMs(5000);
        remote.Store(RemoteSnapshot{});
        now += 6000;
        ASSERT_FALSE(remote.Fresh());

        remote.Store(RemoteSnapshot{});
        EXPECT_TRUE(remote.Fresh());
    }

    TEST_F(RemoteSensorsTest, ANewTimeoutAppliesAtOnce)
    {
        remote.SetTimeoutMs(10000);
        remote.Store(RemoteSnapshot{});
        now += 4000;
        EXPECT_TRUE(remote.Fresh());

        remote.SetTimeoutMs(3000);
        EXPECT_FALSE(remote.Fresh());
    }

    TEST_F(RemoteSensorsTest, TheCounterWrappingAroundDoesNotMakeOldDataFresh)
    {
        now = 0xFFFFFF00u;
        remote.SetTimeoutMs(1000);
        remote.Store(RemoteSnapshot{});
        now = 0xFFFFFF00u + 500;
        EXPECT_TRUE(remote.Fresh());
        now = 0xFFFFFF00u + 1500;                      // wrapped
        EXPECT_FALSE(remote.Fresh());
    }

    TEST_F(RemoteSensorsTest, TheLinkIsLostWhenTheNodeNeverAnswersWithinTheTimeout)
    {
        remote.SetTimeoutMs(10000);
        EXPECT_FALSE(remote.LinkLost());               // just started waiting

        now += 9999;
        EXPECT_FALSE(remote.LinkLost());
        now += 1;
        EXPECT_TRUE(remote.LinkLost());                // 10 s without a first answer
    }

    TEST_F(RemoteSensorsTest, TheLinkIsLostWhenALinkedNodeGoesQuiet)
    {
        remote.SetTimeoutMs(10000);
        remote.Store(RemoteSnapshot{});
        now += 9999;
        EXPECT_FALSE(remote.LinkLost());

        now += 1;
        EXPECT_TRUE(remote.LinkLost());

        remote.Store(RemoteSnapshot{});                // it is back
        EXPECT_FALSE(remote.LinkLost());
    }

    TEST_F(RemoteSensorsTest, TheWaitForTheFirstAnswerCountsFromWhenTheNetworkCameUp)
    {
        remote.SetTimeoutMs(10000);
        now += 8000;                                   // the WiFi took 8 s to connect: nothing could be fetched before
        remote.NoteNetworkUp();

        now += 9999;
        EXPECT_FALSE(remote.LinkLost());
        now += 1;
        EXPECT_TRUE(remote.LinkLost());
    }

    TEST_F(RemoteSensorsTest, TheNetworkComingBackDoesNotRestartTheCountOfALinkedNode)
    {
        remote.SetTimeoutMs(10000);
        remote.Store(RemoteSnapshot{});
        now += 9000;

        remote.NoteNetworkUp();                        // it did answer before: its last answer still counts
        now += 1000;

        EXPECT_TRUE(remote.LinkLost());
    }

    TEST_F(RemoteSensorsTest, ANewAddressStartsTheWaitAgain)
    {
        remote.SetTimeoutMs(10000);
        now += 20000;
        ASSERT_TRUE(remote.LinkLost());

        remote.Reset();

        EXPECT_FALSE(remote.LinkLost());
    }

    TEST_F(RemoteSensorsTest, ResetForgetsTheOldData)
    {
        remote.Store(WithXkc(true, true, true, false));
        ASSERT_TRUE(remote.Fresh());

        remote.Reset();

        EXPECT_FALSE(remote.EverReceived());
        EXPECT_FALSE(remote.Fresh());
        EXPECT_FALSE(remote.Get().low.present);
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchIsUnknownWithoutData)
    {
        RemoteFloatSwitch low(remote, RemoteFloatSwitch::Which::Low, "XKC_Y23 Low (sensor node)");
        EXPECT_FALSE(low.IsKnown());
        EXPECT_STREQ(low.Name(), "XKC_Y23 Low (sensor node)");
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchReportsWhatTheNodeSaid)
    {
        RemoteFloatSwitch low(remote, RemoteFloatSwitch::Which::Low, "low");
        RemoteFloatSwitch high(remote, RemoteFloatSwitch::Which::High, "high");
        remote.Store(WithXkc(true, true, true, false));

        EXPECT_TRUE(low.IsKnown());
        EXPECT_TRUE(low.IsDetectingWater());
        EXPECT_TRUE(high.IsKnown());
        EXPECT_FALSE(high.IsDetectingWater());
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchReportsWaterApproachingWhenTheNodeSaysSo)
    {
        RemoteFloatSwitch low(remote, RemoteFloatSwitch::Which::Low, "low");
        RemoteSnapshot s = WithXkc(true, false, true, false);
        s.low.approaching = true;
        remote.Store(s);

        EXPECT_TRUE(low.IsWaterApproaching());
        EXPECT_FALSE(low.IsDetectingWater());

        now += 20000;                                 // the data is lost: nothing is approaching any more
        EXPECT_FALSE(low.IsWaterApproaching());
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchReportsWaterLeavingWhenTheNodeSaysSo)
    {
        RemoteFloatSwitch high(remote, RemoteFloatSwitch::Which::High, "high");
        RemoteSnapshot s = WithXkc(true, true, true, true);
        s.high.leaving = true;
        remote.Store(s);

        EXPECT_TRUE(high.IsWaterLeaving());
        EXPECT_FALSE(high.IsWaterApproaching());

        now += 20000;
        EXPECT_FALSE(high.IsWaterLeaving());
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchTheNodeHasNotConfirmedIsUnknown)
    {
        RemoteFloatSwitch low(remote, RemoteFloatSwitch::Which::Low, "low");
        remote.Store(WithXkc(false, false, true, true));

        EXPECT_FALSE(low.IsKnown());
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchTheNodeDoesNotHaveIsUnknown)
    {
        RemoteFloatSwitch high(remote, RemoteFloatSwitch::Which::High, "high");
        RemoteSnapshot s;
        s.low = {true, true, true};                    // the node reports a low sensor only
        remote.Store(s);

        EXPECT_FALSE(high.IsKnown());
    }

    TEST_F(RemoteSensorsTest, ARemoteSwitchBecomesUnknownWhenTheDataIsLost)
    {
        RemoteFloatSwitch low(remote, RemoteFloatSwitch::Which::Low, "low");
        remote.SetTimeoutMs(10000);
        remote.Store(WithXkc(true, true, true, false));
        ASSERT_TRUE(low.IsKnown());

        now += 10001;

        EXPECT_FALSE(low.IsKnown());
    }

    TEST(RemoteConfigTest, AnEmptyAddressMeansNoSensorNode)
    {
        EXPECT_TRUE(IsValidRemoteAddress(""));
    }

    TEST(RemoteConfigTest, AcceptsAnIpv4Address)
    {
        EXPECT_TRUE(IsValidRemoteAddress("192.168.100.50"));
        EXPECT_TRUE(IsValidRemoteAddress("10.0.0.1"));
        EXPECT_TRUE(IsValidRemoteAddress("255.255.255.254"));
    }

    TEST(RemoteConfigTest, AcceptsAName)
    {
        EXPECT_TRUE(IsValidRemoteAddress("Tanque.local"));
        EXPECT_TRUE(IsValidRemoteAddress("tanque"));
        EXPECT_TRUE(IsValidRemoteAddress("water-node.lan"));
    }

    TEST(RemoteConfigTest, AHostnameIsOneDnsLabel)
    {
        EXPECT_TRUE(IsValidHostname("Bomba"));
        EXPECT_TRUE(IsValidHostname("water-pump2"));
        for (const char* bad : {"", "-a", "a-", "a.b", "a b", "ñ", "a_b"})
            EXPECT_FALSE(IsValidHostname(bad)) << bad;
        EXPECT_FALSE(IsValidHostname(std::string(64, 'a')));
    }

    TEST(RemoteConfigTest, RejectsAnythingElse)
    {
        for (const char* bad : {"192.168.100", "192.168.100.256", "192.168.100.50.1", "192.168..1", ".1.2.3",
                                "1.2.3.", "1.2.3.4 ", " 1.2.3.4", "1234.1.1.1", "0.0.0.0", "192.168.100.5:80", "http://1.2.3.4", "node..local", "-node.local", "node-.local", "no de.local", "1.2.3"})
            EXPECT_FALSE(IsValidRemoteAddress(bad)) << bad;
    }

    TEST(RemoteConfigTest, TheSavedAddressComesBack)
    {
        Fakes::FakeStore store;
        std::string address = "keep";
        EXPECT_FALSE(LoadRemoteAddress(store, address));
        EXPECT_EQ(address, "keep");                    // nothing saved: left alone

        ASSERT_TRUE(SaveRemoteAddress(store, "192.168.100.50"));
        EXPECT_TRUE(LoadRemoteAddress(store, address));
        EXPECT_EQ(address, "192.168.100.50");

        ASSERT_TRUE(SaveRemoteAddress(store, ""));     // clearing it is saving an empty address
        EXPECT_TRUE(LoadRemoteAddress(store, address));
        EXPECT_EQ(address, "");
    }

    TEST(RemoteConfigTest, ReportsAWriteFailure)
    {
        Fakes::FakeStore store;
        store.failCommits = true;
        EXPECT_FALSE(SaveRemoteAddress(store, "192.168.100.50"));
    }
}

#include "../support/Main.h"
