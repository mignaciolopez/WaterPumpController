#include <gtest/gtest.h>

#include "../support/Fakes.h"
#include "core/Tank.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    // Tank height 140 cm: distance 90 -> level 50 (at min), distance 10 -> level 130 (at max).
    class TankTest : public ::testing::Test
    {
    protected:
        Fakes::FakeClock clock;
        Fakes::FakeSwitch relay;
        Fakes::FakeFloat low;
        Fakes::FakeFloat high;
        Fakes::FakeStore store;
        Fakes::FakeLog log;
        Settings settings;
        PumpController pump{relay, &low, &high, clock, store, log};
        Tank tank{&pump, clock, settings};
        LevelRule levelRule;
        NightRule nightRule;

        void SetUp() override
        {
            settings.medianWindow = 3;
            tank.SetSensorRange({3.0f, 450.0f});   // the A02YYUW: with the margin of 2 cm the highest level is 140 - 5 = 135
            low.wet = true; // float switches say there is enough water; rules decide via the level
            pump.Begin();
            ASSERT_TRUE(tank.AddRule(levelRule));
            ASSERT_TRUE(tank.AddRule(nightRule));
        }

        // Float switches are the primary control: the low sensor going dry starts the pump.
        void StartByFloatSwitch()
        {
            low.wet = false;
            tank.Update();
            low.wet = true;
        }

        void Feed(const float distanceCm)
        {
            for (int i = 0; i < 3; ++i) tank.OnDistanceSample(distanceCm);
        }
    };

    TEST_F(TankTest, NoLevelUntilWindowIsFull)
    {
        tank.OnDistanceSample(90);
        tank.OnDistanceSample(90);
        tank.Update();

        EXPECT_FALSE(tank.HasLevel());
        EXPECT_FALSE(relay.on);

        tank.OnDistanceSample(90);
        EXPECT_TRUE(tank.HasLevel());
        EXPECT_FLOAT_EQ(tank.LevelCm(), 50.0f);
    }

    TEST_F(TankTest, LevelRuleAloneDoesNotStartPump)
    {
        Feed(95); // level 45, below min 50, but the float switch says there is water

        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, LevelRuleCanStartPumpWhenEnabled)
    {
        tank.SetRulesMayStart(true);
        Feed(95);

        tank.Update();

        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTest, FloatSwitchStartsPumpDuringTheDay)
    {
        Feed(95);

        StartByFloatSwitch();

        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTest, DoesNotStartAtNightAboveCriticalLevel)
    {
        clock.localHour = 23;
        Feed(95); // level 45, critical is 20

        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, FloatSwitchStartsAtNightWhenLevelIsCritical)
    {
        clock.localHour = 23;
        Feed(125); // level 15

        StartByFloatSwitch();

        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTest, NightVetoAlsoBlocksFloatSwitchAutoStart)
    {
        clock.localHour = 23;
        Feed(95); // level 45
        low.wet = false; // float switch says "pump", the night rule says no

        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, StopsWhenLevelReachesMaxAfterMinRunTime)
    {
        Feed(95);
        StartByFloatSwitch();
        ASSERT_TRUE(relay.on);

        clock.Advance(30);
        Feed(5); // level 135: the highest the sensor can show
        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, LevelStopWaitsForMinRunTime)
    {
        Feed(95);
        StartByFloatSwitch();
        ASSERT_TRUE(relay.on);

        clock.Advance(3);
        Feed(5);
        tank.Update();
        EXPECT_TRUE(relay.on); // too soon, asked again next update

        clock.Advance(10);
        tank.Update();
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, DistanceFailureMakesLevelUnknownAndStopsLevelDecisions)
    {
        Feed(95);
        ASSERT_TRUE(tank.HasLevel());

        tank.OnDistanceFailure();
        tank.Update();

        EXPECT_FALSE(tank.HasLevel());
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, FloatSwitchSafetyStillWorksWithoutLevel)
    {
        low.wet = false;
        high.wet = false;
        tank.Update(); // no level, float switch asks for water
        ASSERT_TRUE(relay.on);

        low.wet = true;
        high.wet = true;
        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, SettingsChangesApplyOnNextUpdate)
    {
        settings.pumpMaxTimeOnM = 1;
        Feed(95);
        StartByFloatSwitch();
        ASSERT_TRUE(relay.on);

        clock.Advance(60);
        tank.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Cooldown);
    }

    TEST_F(TankTest, RuleListHasALimit)
    {
        Tank full(&pump, clock, settings);
        for (size_t i = 0; i < Tank::kMaxRules; ++i) ASSERT_TRUE(full.AddRule(levelRule));

        EXPECT_FALSE(full.AddRule(levelRule));
    }

    TEST_F(TankTest, WithAutomaticOffTheSensorsNeverStartThePump)
    {
        settings.pumpMode = PumpDrive::Manual;

        StartByFloatSwitch();                         // the low sensor is dry

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, WithAutomaticOffAStartByHandIsStillStoppedByTheHighSensor)
    {
        settings.pumpMode = PumpDrive::Manual;
        ASSERT_EQ(pump.Request(true), PumpResult::Ok);
        ASSERT_TRUE(relay.on);

        high.wet = true;
        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTest, ATankWithoutAPumpStillKeepsTheLevel)
    {
        Tank noPump(nullptr, clock, settings);

        noPump.OnDistanceSample(90.0f);
        noPump.OnDistanceSample(90.0f);
        noPump.OnDistanceSample(90.0f);
        noPump.Update();                              // must not touch a pump that is not there

        EXPECT_TRUE(noPump.HasLevel());
        EXPECT_FLOAT_EQ(noPump.LevelCm(), 50.0f);
    }

    // The pump modes (the setting pumpMode). No rules are registered: the modes are the Tank's own. Height 140, sensor range
    // 3..450 cm, margin 2: the highest level is 135, the pump stops at 95 % = 128.25; level = 140 - distance.
    class TankModeTest : public ::testing::Test
    {
    protected:
        Fakes::FakeClock clock;
        Fakes::FakeSwitch relay;
        Fakes::FakeFloat low;
        Fakes::FakeFloat high;
        Fakes::FakeStore store;
        Fakes::FakeLog log;
        Settings settings;
        PumpController pump{relay, &low, &high, clock, store, log};
        Tank tank{&pump, clock, settings};

        void SetUp() override
        {
            settings.medianWindow = 1;
            settings.levelConfirmS = 0;           // the confirmation has its own tests: here the level acts at once
            tank.SetSensorRange({3.0f, 450.0f});
            low.wet = true;                       // the XKC sensors say there is water: only the level can ask for more
            pump.Begin();
        }

        void Level(const float cm)
        {
            tank.OnDistanceSample(140.0f - cm);
            tank.Update();
        }

        void StartByHand()
        {
            ASSERT_EQ(pump.Request(true), PumpResult::Ok);
            ASSERT_TRUE(relay.on);
        }
    };

    TEST_F(TankModeTest, TheLevelModeStartsBelowTheMinLevelAndIgnoresTheXkcSensors)
    {
        settings.pumpMode = PumpDrive::Level;

        Level(60);
        EXPECT_FALSE(relay.on);

        Level(40);                                // at or below minLevelCm (50), although the XKC sensor sees water
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, TheLevelModeStopsAtThePercentOfTheFullTank)
    {
        settings.pumpMode = PumpDrive::Level;
        Level(40);
        ASSERT_TRUE(relay.on);

        clock.Advance(20);
        Level(128.0f);                            // 95 % of 135 is 128.25
        EXPECT_TRUE(relay.on);
        Level(129.0f);
        EXPECT_FALSE(relay.on);

        settings.levelStopPercent = 50;           // configurable
        clock.Advance(20);
        Level(40);
        ASSERT_TRUE(relay.on);
        clock.Advance(20);
        Level(68.0f);                             // 50 % of 135 is 67.5
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, ALevelStartsThePumpOnlyAfterItHeldForTheConfirmationTime)
    {
        settings.pumpMode = PumpDrive::Level;
        settings.levelConfirmS = 10;

        Level(40);
        EXPECT_FALSE(relay.on);                   // just seen
        clock.Advance(9);
        Level(40);
        EXPECT_FALSE(relay.on);
        clock.Advance(2);                         // 11 s at or below the start level
        Level(40);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, ABreakInTheLevelStartsTheConfirmationAgain)
    {
        settings.pumpMode = PumpDrive::Level;
        settings.levelConfirmS = 10;

        Level(40);
        clock.Advance(8);
        Level(70);                                // above the start level: the wave is over
        clock.Advance(8);
        Level(40);                                // low again: the count starts from here
        clock.Advance(8);
        Level(40);
        EXPECT_FALSE(relay.on);
        clock.Advance(3);
        Level(40);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, ALevelStopsThePumpOnlyAfterItHeldForTheConfirmationTime)
    {
        settings.pumpMode = PumpDrive::Level;
        Level(40);
        ASSERT_TRUE(relay.on);

        settings.levelConfirmS = 10;
        clock.Advance(20);
        Level(130);
        EXPECT_TRUE(relay.on);
        clock.Advance(5);
        Level(130);
        EXPECT_TRUE(relay.on);
        clock.Advance(6);
        Level(130);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, AMissingReadingBreaksTheConfirmation)
    {
        settings.pumpMode = PumpDrive::Level;
        settings.levelConfirmS = 10;

        Level(40);
        clock.Advance(8);
        tank.OnDistanceFailure();
        tank.Update();
        clock.Advance(8);
        Level(40);
        clock.Advance(8);
        Level(40);

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, TheLevelModeIgnoresTheHighSensorCompletely)
    {
        settings.pumpMode = PumpDrive::Level;
        high.wet = true;                          // the XKC sensors would refuse and stop the pump

        Level(40);
        EXPECT_TRUE(relay.on);
        Level(41);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, AtNightTheLevelModeStartsOnlyBelowTheCriticalLevel)
    {
        settings.pumpMode = PumpDrive::Level;
        clock.localHour = 23;

        Level(40);                                // below minLevelCm, but it is night: the critical level (20) is the limit
        EXPECT_FALSE(relay.on);
        Level(15);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, WithPumpAtNightOffNothingStartsByItselfAtNight)
    {
        settings.pumpAtNight = 0;
        clock.localHour = 23;

        settings.pumpMode = PumpDrive::Level;
        Level(15);
        EXPECT_FALSE(relay.on);

        settings.pumpMode = PumpDrive::Xkc;       // the XKC mode too: the low sensor is dry
        low.wet = false;
        tank.Update();
        EXPECT_FALSE(relay.on);

        StartByHand();                            // by hand it always works
    }

    TEST_F(TankModeTest, ByDayPumpAtNightOffChangesNothing)
    {
        settings.pumpAtNight = 0;
        settings.pumpMode = PumpDrive::Level;

        Level(40);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, TheWaterLevelModeIsInAFaultWhenTheLevelHasBeenMissingForTheSetTime)
    {
        settings.pumpMode = PumpDrive::Level;
        tank.SetLevelMissingS(59);
        tank.Update();
        EXPECT_EQ(pump.State().fault, PumpFault::None);
        EXPECT_FALSE(tank.LevelLost());

        tank.SetLevelMissingS(60);                // levelLostStopS
        tank.Update();
        EXPECT_TRUE(tank.LevelLost());
        EXPECT_EQ(pump.State().fault, PumpFault::NoLevel);
        EXPECT_FALSE(relay.on);

        tank.SetLevelMissingS(0);                 // the level is back
        Level(60);
        EXPECT_EQ(pump.State().fault, PumpFault::None);
    }

    TEST_F(TankModeTest, OtherModesAreNotInAFaultForAMissingLevelOnlyTheLightSaysIt)
    {
        for (const int32_t mode : {PumpDrive::Manual, PumpDrive::Xkc})
        {
            settings.pumpMode = mode;
            tank.SetLevelMissingS(600);
            tank.Update();
            EXPECT_EQ(pump.State().fault, PumpFault::None) << mode;
            EXPECT_TRUE(tank.LevelLost());
        }

        settings.pumpMode = PumpDrive::XkcAndLevel;
        settings.xkcLowCm = 40;
        settings.xkcHighCm = 120;
        tank.SetLevelMissingS(600);
        tank.Update();
        EXPECT_EQ(pump.State().fault, PumpFault::None);
        EXPECT_TRUE(tank.LevelLost());
    }

    TEST_F(TankModeTest, ALevelThatStaysMissingStopsARunningPumpAfterTheSetTime)
    {
        settings.pumpMode = PumpDrive::Level;
        Level(40);
        ASSERT_TRUE(relay.on);

        tank.OnDistanceFailure();                 // the level is unknown now
        tank.Update();
        EXPECT_TRUE(relay.on);                    // not at once
        clock.Advance(59);
        tank.Update();
        EXPECT_TRUE(relay.on);
        clock.Advance(2);                         // 61 s without a level (levelLostStopS = 60)
        tank.Update();
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, ALevelThatComesBackInTimeKeepsThePumpRunning)
    {
        settings.pumpMode = PumpDrive::Level;
        Level(40);
        ASSERT_TRUE(relay.on);

        tank.OnDistanceFailure();
        tank.Update();
        clock.Advance(50);
        Level(41);                                // back
        clock.Advance(50);
        tank.OnDistanceFailure();                 // missing again: the time starts again
        tank.Update();
        clock.Advance(50);
        tank.Update();

        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, WithoutALevelTheLevelModeDoesNotStartTheStartedPump)
    {
        settings.pumpMode = PumpDrive::Level;
        tank.Update();                            // no reading yet

        EXPECT_FALSE(relay.on);
    }

    // XKC and Level: the low sensor is 40 cm from the bottom, the high one 120 cm (the tank is 137 cm full, minLevelCm 50, critical 20).
    class TankTogetherTest : public TankModeTest
    {
    protected:
        void SetUp() override
        {
            TankModeTest::SetUp();
            settings.pumpMode = PumpDrive::XkcAndLevel;
            settings.xkcLowCm = 40;
            settings.xkcHighCm = 120;
        }
    };

    TEST_F(TankTogetherTest, TheXkcLowSensorStartsItByDayEvenWhenTheLevelIsAboveTheLowHeight)
    {
        Level(60);                                // above xkcLowCm: the level does not ask
        EXPECT_FALSE(relay.on);

        low.wet = false;                          // the low sensor does
        tank.Update();
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTogetherTest, TheLevelAtTheLowHeightStartsItByDayWhileTheXkcSensorSeesWater)
    {
        Level(41);
        EXPECT_FALSE(relay.on);

        Level(40);                                // at xkcLowCm, the low sensor still wet: either one starts it
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTogetherTest, TheHighSensorStopsItWhateverTheLevelSays)
    {
        low.wet = false;
        Level(60);
        ASSERT_TRUE(relay.on);

        clock.Advance(20);
        high.wet = true;
        low.wet = true;
        Level(60);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTogetherTest, TheLevelAtTheHighHeightStopsItWhileTheHighSensorIsStillDry)
    {
        low.wet = false;
        Level(60);
        ASSERT_TRUE(relay.on);

        clock.Advance(20);
        low.wet = true;
        Level(119);
        EXPECT_TRUE(relay.on);
        Level(120);                               // xkcHighCm, not the stop percent (95 % of 137 cm = 130 cm)
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTogetherTest, AtNightItStartsOnlyWhenTheLevelIsCriticalAndTheLowSensorIsDry)
    {
        clock.localHour = 23;

        low.wet = false;
        Level(30);                                // the low sensor is dry, the level is not critical (20)
        EXPECT_FALSE(relay.on);

        low.wet = true;
        Level(15);                                // the level is critical, the low sensor sees water
        EXPECT_FALSE(relay.on);

        low.wet = false;                          // both agree
        Level(15);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTogetherTest, AtNightWithoutALevelTheXkcSensorsAloneDoNotStartIt)
    {
        clock.localHour = 23;
        low.wet = false;
        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTogetherTest, WithPumpAtNightOffNothingStartsItByItselfAtNight)
    {
        settings.pumpAtNight = 0;
        clock.localHour = 23;
        low.wet = false;

        Level(15);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTogetherTest, WithoutTheHeightsSetItUsesTheMinimumLevelAndThePercent)
    {
        settings.xkcLowCm = 0;                    // a state the setting rules do not allow: the old levels are the safe answer
        settings.xkcHighCm = 0;

        Level(60);
        EXPECT_FALSE(relay.on);
        Level(50);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankTogetherTest, TheLevelWorksAloneWithTheXkcHeightsWhileTheXkcSensorsAreUnavailable)
    {
        low.known = false;                        // the sensor node is lost

        Level(41);
        EXPECT_FALSE(relay.on);
        Level(40);
        EXPECT_TRUE(relay.on);

        clock.Advance(20);
        Level(119);
        EXPECT_TRUE(relay.on);
        Level(120);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankTogetherTest, AtNightTheLevelAloneStartsItBelowTheCriticalLevelWhileTheXkcSensorsAreUnavailable)
    {
        low.known = false;
        clock.localHour = 23;

        Level(30);
        EXPECT_FALSE(relay.on);
        Level(15);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(TankModeTest, XkcAndLevelAlsoStopsWhenTheLevelIsLostForTooLong)
    {
        settings.pumpMode = PumpDrive::XkcAndLevel;
        low.wet = false;
        tank.OnDistanceSample(100);
        tank.Update();
        ASSERT_TRUE(relay.on);

        tank.OnDistanceFailure();
        tank.Update();
        clock.Advance(61);
        tank.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, TheManualModeNeverStartsByItselfButTheHighSensorStillStops)
    {
        settings.pumpMode = PumpDrive::Manual;

        low.wet = false;
        Level(10);
        EXPECT_FALSE(relay.on);

        low.wet = true;
        StartByHand();
        high.wet = true;
        tank.Update();
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, TheNodesLevelsReplaceThisDevicesOwnWhenTheLevelComesFromTheNode)
    {
        settings.pumpMode = PumpDrive::Level;                // this device: min 50, critical 20, stop 95 (a tank it does not look into)

        // The node's tank: 15 cm full, starts at 5 cm, stops at 92 %.
        tank.SetExternalLevel(true, true, 8.0f, 15.0f, 5.0f, 2.0f, 92.0f);
        tank.Update();
        EXPECT_FALSE(relay.on);                              // 8 cm is above the node's min (5): no start, though it is below this device's 50

        tank.SetExternalLevel(true, true, 4.0f, 15.0f, 5.0f, 2.0f, 92.0f);
        tank.Update();
        EXPECT_TRUE(relay.on);

        clock.Advance(20);
        tank.SetExternalLevel(true, true, 13.0f, 15.0f, 5.0f, 2.0f, 92.0f);   // 13 / 15 = 87 %: below the node's 92
        tank.Update();
        EXPECT_TRUE(relay.on);
        tank.SetExternalLevel(true, true, 14.0f, 15.0f, 5.0f, 2.0f, 92.0f);   // 93 %
        tank.Update();
        EXPECT_FALSE(relay.on);
    }

    TEST_F(TankModeTest, ANodeThatDoesNotSayItsLevelsLeavesThisDevicesOwnInUse)
    {
        settings.pumpMode = PumpDrive::Level;

        tank.SetExternalLevel(true, true, 40.0f, 135.0f);   // an older node: no levels in its answer
        EXPECT_FLOAT_EQ(tank.MinLevelCm(), 50.0f);
        EXPECT_FLOAT_EQ(tank.StopPercent(), 95.0f);
    }

    TEST_F(TankModeTest, ALevelFromTheSensorNodeDrivesAPumpBoardWithoutADistanceSensor)
    {
        settings.pumpMode = PumpDrive::Level;

        tank.SetExternalLevel(true, true, 40.0f, 135.0f);
        tank.Update();
        EXPECT_TRUE(relay.on);

        clock.Advance(20);
        tank.SetExternalLevel(true, true, 129.0f, 135.0f);
        tank.Update();
        EXPECT_FALSE(relay.on);

        tank.SetExternalLevel(true, true, 40.0f, 135.0f);   // started again
        clock.Advance(20);
        tank.Update();
        ASSERT_TRUE(relay.on);
        tank.SetExternalLevel(true, false, 0.0f, 135.0f);   // the node does not answer: unknown
        tank.Update();
        clock.Advance(61);
        tank.Update();
        EXPECT_FALSE(relay.on);
    }
}

#include "../support/Main.h"
