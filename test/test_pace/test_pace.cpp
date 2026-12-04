#include <gtest/gtest.h>

#include "core/Pace.h"
#include "core/RemoteSensors.h"

using namespace CE::Core;

namespace
{
    TEST(PaceTest, TheIdlePaceWhileThePumpIsOffAndTheActiveOneWhileItIsOn)
    {
        EXPECT_EQ(PaceMs(false, 30, 5), 30000u);
        EXPECT_EQ(PaceMs(true, 30, 5), 5000u);
    }

    TEST(PaceTest, TheShortTimeoutAppliesOnlyAfterAnAnswerCameInSinceThePumpWentOn)
    {
        EXPECT_EQ(RemoteTimeoutMs(false, false, 40, 10), 40000u);
        EXPECT_EQ(RemoteTimeoutMs(false, true, 40, 10), 40000u);
        EXPECT_EQ(RemoteTimeoutMs(true, false, 40, 10), 40000u);     // the last answer is up to an idle poll old: not lost for that
        EXPECT_EQ(RemoteTimeoutMs(true, true, 40, 10), 10000u);
    }

    TEST(ActivityHoldTest, IsIdleUntilAskedAndForAsLongAsTheAskSays)
    {
        ActivityHold hold;
        EXPECT_FALSE(hold.Active(1000));

        hold.Ask(1000, 15000);
        EXPECT_TRUE(hold.Active(1000));
        EXPECT_TRUE(hold.Active(15999));
        EXPECT_FALSE(hold.Active(16000));                            // nothing asked for 15 s: the pump board is gone
    }

    TEST(ActivityHoldTest, EachAskStartsTheHoldAgain)
    {
        ActivityHold hold;
        hold.Ask(0, 15000);
        hold.Ask(10000, 15000);

        EXPECT_TRUE(hold.Active(24999));
        EXPECT_FALSE(hold.Active(25000));
    }

    TEST(ActivityHoldTest, AnAskOfZeroGoesBackToIdleAtOnce)
    {
        ActivityHold hold;
        hold.Ask(0, 15000);
        hold.Ask(2000, 0);

        EXPECT_FALSE(hold.Active(2000));
        EXPECT_FALSE(hold.Active(3000));
    }

    TEST(ActivityHoldTest, SurvivesTheTimerWrappingAround)
    {
        ActivityHold hold;
        const uint32_t nearEnd = 0xFFFFFFFFu - 5000u;
        hold.Ask(nearEnd, 15000);

        EXPECT_TRUE(hold.Active(nearEnd + 14000u));                  // past the wrap
        EXPECT_FALSE(hold.Active(nearEnd + 15000u));
    }

    TEST(RemoteSensorsAnswerCountTest, CountsEveryAnswerAndIsNeverReset)
    {
        uint32_t now = 0;
        RemoteSensors remote([&] { return now; });
        EXPECT_EQ(remote.AnswerCount(), 0u);

        remote.Store(RemoteSnapshot{});
        remote.Store(RemoteSnapshot{});
        EXPECT_EQ(remote.AnswerCount(), 2u);

        remote.Reset();
        EXPECT_EQ(remote.AnswerCount(), 2u);
    }
}

#include "../support/Main.h"
