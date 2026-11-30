#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include "core/ConfirmedFloatSwitch.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    class ConfirmedFloatSwitchTest : public ::testing::Test
    {
    protected:
        Fakes::FakeFloat raw;
        Fakes::FakeLog log;
        ConfirmedFloatSwitch sensor{raw, log};

        void SetUp() override
        {
            raw.name = "XKC_Y23 Low";
            sensor.SetConfirmMs(5000);
        }

        // Runs Update once a second for `seconds`, from `startMs`; returns the time reached.
        uint32_t Run(uint32_t startMs, uint32_t seconds)
        {
            uint32_t now = startMs;
            for (uint32_t i = 0; i < seconds; ++i)
            {
                sensor.Update(now);
                now += 1000;
            }
            return now;
        }
    };

    TEST_F(ConfirmedFloatSwitchTest, IsUnknownUntilTheFirstReadingHasLastedLongEnough)
    {
        raw.wet = true;
        sensor.Update(0);
        EXPECT_FALSE(sensor.IsKnown());

        sensor.Update(4999);
        EXPECT_FALSE(sensor.IsKnown());

        sensor.Update(5000);
        EXPECT_TRUE(sensor.IsKnown());
        EXPECT_TRUE(sensor.IsDetectingWater());
    }

    TEST_F(ConfirmedFloatSwitchTest, WhileUnknownItPassesTheRawReadingThroughAndNeverInventsOne)
    {
        raw.wet = false;
        sensor.Update(0);
        EXPECT_FALSE(sensor.IsDetectingWater());
        raw.wet = true;
        EXPECT_TRUE(sensor.IsDetectingWater());   // still the sensor's own answer
        EXPECT_FALSE(sensor.IsKnown());
    }

    TEST_F(ConfirmedFloatSwitchTest, AChangeCountsOnlyAfterItHasLastedTheConfirmTime)
    {
        raw.wet = true;
        Run(0, 6);                       // confirmed: water
        ASSERT_TRUE(sensor.IsKnown());

        raw.wet = false;
        sensor.Update(10000);
        EXPECT_TRUE(sensor.IsDetectingWater());    // not yet
        sensor.Update(14999);
        EXPECT_TRUE(sensor.IsDetectingWater());
        sensor.Update(15000);
        EXPECT_FALSE(sensor.IsDetectingWater());   // 5 s of "no water": now it counts
    }

    TEST_F(ConfirmedFloatSwitchTest, AGlitchShorterThanTheConfirmTimeChangesNothing)
    {
        raw.wet = true;
        Run(0, 6);

        raw.wet = false;
        sensor.Update(10000);
        sensor.Update(11000);
        raw.wet = true;                  // back after 2 s
        sensor.Update(12000);
        sensor.Update(30000);

        EXPECT_TRUE(sensor.IsDetectingWater());
    }

    TEST_F(ConfirmedFloatSwitchTest, TheGlitchIsLoggedAsIgnored)
    {
        raw.wet = true;
        Run(0, 6);
        log.entries.clear();

        raw.wet = false;
        sensor.Update(10000);
        raw.wet = true;
        sensor.Update(12000);

        ASSERT_EQ(log.entries.size(), 2u);
        EXPECT_EQ(log.entries[0].tag, "XKC_Y23 Low");
        EXPECT_EQ(log.entries[0].message, "reads no water; waiting 5 s before acting on it");
        EXPECT_EQ(log.entries[1].message, "reading went back to water detected after 2000 ms: ignored");
    }

    TEST_F(ConfirmedFloatSwitchTest, ZeroSecondsMeansEveryReadingCountsAtOnce)
    {
        sensor.SetConfirmMs(0);
        raw.wet = true;
        sensor.Update(0);
        EXPECT_TRUE(sensor.IsKnown());
        EXPECT_TRUE(sensor.IsDetectingWater());

        raw.wet = false;
        sensor.Update(1);
        EXPECT_FALSE(sensor.IsDetectingWater());
        EXPECT_TRUE(log.entries.empty());
    }

    TEST_F(ConfirmedFloatSwitchTest, TheNewTimeAppliesToAReadingAlreadyWaiting)
    {
        raw.wet = true;
        Run(0, 6);
        raw.wet = false;
        sensor.Update(10000);
        sensor.SetConfirmMs(2000);       // shortened while waiting
        sensor.Update(12000);
        EXPECT_FALSE(sensor.IsDetectingWater());
    }

    TEST_F(ConfirmedFloatSwitchTest, WaterIsApproachingWhileTheConfirmationTimeRuns)
    {
        raw.wet = false;
        Run(0, 6);                                    // confirmed: no water
        ASSERT_FALSE(sensor.IsWaterApproaching());

        raw.wet = true;
        sensor.Update(10000);
        EXPECT_TRUE(sensor.IsWaterApproaching());     // it sees water, not confirmed yet
        EXPECT_FALSE(sensor.IsDetectingWater());      // the state has not changed

        sensor.Update(14999);
        EXPECT_TRUE(sensor.IsWaterApproaching());

        sensor.Update(15000);                         // confirmed
        EXPECT_TRUE(sensor.IsDetectingWater());
        EXPECT_FALSE(sensor.IsWaterApproaching());
    }

    TEST_F(ConfirmedFloatSwitchTest, AGlitchOfWaterIsApproachingOnlyWhileItLasts)
    {
        raw.wet = false;
        Run(0, 6);

        raw.wet = true;
        sensor.Update(10000);
        ASSERT_TRUE(sensor.IsWaterApproaching());
        raw.wet = false;                              // gone again
        sensor.Update(11000);

        EXPECT_FALSE(sensor.IsWaterApproaching());
    }

    TEST_F(ConfirmedFloatSwitchTest, WaterLeavingIsNotApproaching)
    {
        raw.wet = true;
        Run(0, 6);                                    // confirmed: water

        raw.wet = false;
        sensor.Update(10000);                         // no water seen, not confirmed yet

        EXPECT_FALSE(sensor.IsWaterApproaching());
        EXPECT_TRUE(sensor.IsDetectingWater());
    }

    TEST_F(ConfirmedFloatSwitchTest, WaterIsLeavingWhileTheNoWaterReadingIsBeingConfirmed)
    {
        raw.wet = true;
        Run(0, 6);                                    // confirmed: water
        ASSERT_FALSE(sensor.IsWaterLeaving());

        raw.wet = false;
        sensor.Update(10000);
        EXPECT_TRUE(sensor.IsWaterLeaving());         // no water seen, not confirmed yet
        EXPECT_TRUE(sensor.IsDetectingWater());       // the state has not changed

        sensor.Update(14999);
        EXPECT_TRUE(sensor.IsWaterLeaving());

        sensor.Update(15000);                         // confirmed
        EXPECT_FALSE(sensor.IsDetectingWater());
        EXPECT_FALSE(sensor.IsWaterLeaving());
    }

    TEST_F(ConfirmedFloatSwitchTest, AGlitchOfNoWaterIsLeavingOnlyWhileItLasts)
    {
        raw.wet = true;
        Run(0, 6);

        raw.wet = false;
        sensor.Update(10000);
        ASSERT_TRUE(sensor.IsWaterLeaving());
        raw.wet = true;                               // back
        sensor.Update(11000);

        EXPECT_FALSE(sensor.IsWaterLeaving());
    }

    TEST_F(ConfirmedFloatSwitchTest, WaterApproachingIsNotLeaving)
    {
        raw.wet = false;
        Run(0, 6);
        raw.wet = true;
        sensor.Update(10000);

        EXPECT_TRUE(sensor.IsWaterApproaching());
        EXPECT_FALSE(sensor.IsWaterLeaving());
    }

    TEST_F(ConfirmedFloatSwitchTest, NothingIsLeavingBeforeTheFirstConfirmationOrWithoutAConfirmationTime)
    {
        raw.wet = false;
        sensor.Update(0);
        EXPECT_FALSE(sensor.IsWaterLeaving());        // unknown yet

        sensor.SetConfirmMs(0);
        raw.wet = true;
        sensor.Update(1);
        raw.wet = false;
        sensor.Update(2);
        EXPECT_FALSE(sensor.IsWaterLeaving());        // every reading counts at once
    }

    TEST_F(ConfirmedFloatSwitchTest, NothingIsApproachingBeforeTheFirstConfirmation)
    {
        raw.wet = true;
        sensor.Update(0);

        EXPECT_FALSE(sensor.IsKnown());
        EXPECT_FALSE(sensor.IsWaterApproaching());
    }

    TEST_F(ConfirmedFloatSwitchTest, NothingIsApproachingWithoutAConfirmationTime)
    {
        sensor.SetConfirmMs(0);
        raw.wet = false;
        sensor.Update(0);
        raw.wet = true;
        sensor.Update(1);

        EXPECT_FALSE(sensor.IsWaterApproaching());
        EXPECT_TRUE(sensor.IsDetectingWater());
    }

    // A cold start with water on the sensor: nothing is remembered from before the restart, the first reading is the raw one.
    TEST_F(ConfirmedFloatSwitchTest, AfterARestartWithWaterThePumpSeesWaterOnceTheTimePasses)
    {
        raw.wet = true;                               // water was there before the restart and still is
        sensor.Update(600);                           // the first reading, at boot
        EXPECT_FALSE(sensor.IsKnown());               // not confirmed yet: unknown, never "no water"

        uint32_t now = 850;
        for (; now <= 5600; now += 250) sensor.Update(now);   // 5 s after the first reading

        EXPECT_TRUE(sensor.IsKnown());
        EXPECT_TRUE(sensor.IsDetectingWater());
        EXPECT_FALSE(sensor.IsWaterLeaving());
    }

    TEST_F(ConfirmedFloatSwitchTest, ASensorThatWakesUpLateStillEndsUpSeeingTheWater)
    {
        raw.wet = false;                              // the sensor has not started yet: its output idles at "no water"
        sensor.Update(600);
        for (uint32_t now = 850; now < 2000; now += 250) sensor.Update(now);

        raw.wet = true;                               // it started and sees the water
        uint32_t now = 2000;
        sensor.Update(now);
        EXPECT_FALSE(sensor.IsKnown());               // the 5 s count starts again from the change

        for (now += 250; now < 7100; now += 250) sensor.Update(now);

        EXPECT_TRUE(sensor.IsKnown());
        EXPECT_TRUE(sensor.IsDetectingWater());
    }

    TEST_F(ConfirmedFloatSwitchTest, KeepsTheNameOfTheSensor)
    {
        EXPECT_STREQ(sensor.Name(), "XKC_Y23 Low");
    }

    TEST_F(ConfirmedFloatSwitchTest, WorksAcrossTheCounterWrappingAround)
    {
        raw.wet = true;
        sensor.Update(0xFFFFFC00u);                // 1024 ms before the wrap
        sensor.Update(0xFFFFFC00u + 6000u);        // wrapped
        EXPECT_TRUE(sensor.IsKnown());
    }
}

#include "../support/Main.h"
