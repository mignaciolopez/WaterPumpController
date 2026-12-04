#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include "core/PumpController.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    // Level sensors: "wet" means the water has reached that sensor.
    // Normal operation: low wet = enough water, low dry = needs pumping, high wet = tank full.
    class PumpControllerTest : public ::testing::Test
    {
    protected:
        Fakes::FakeClock clock;
        Fakes::FakeSwitch relay;
        Fakes::FakeFloat low;
        Fakes::FakeFloat high;
        Fakes::FakeStore store;
        Fakes::FakeLog log;
        PumpConfig config{10, 10, 20 * 60, 60 * 60};
        PumpController pump{relay, &low, &high, clock, store, log, config};

        void SetUp() override
        {
            low.wet = true; // tank is at a comfortable level
            pump.Begin();
        }

        void NeedWater() { low.wet = false; high.wet = false; }
    };

    TEST_F(PumpControllerTest, ALevelLostFaultSwitchesThePumpOffRefusesAStartAndClearsByItself)
    {
        low.wet = false;
        pump.Update();
        ASSERT_TRUE(relay.on);

        pump.SetLevelLost(true);
        pump.Update();
        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.State().fault, PumpFault::NoLevel);
        EXPECT_EQ(pump.Request(true), PumpResult::Fault);

        pump.SetLevelLost(false);
        pump.Update();
        EXPECT_EQ(pump.State().fault, PumpFault::None);
    }

    TEST_F(PumpControllerTest, BeginForcesRelayOffAndStartsIdle)
    {
        EXPECT_FALSE(relay.on);
        EXPECT_GE(relay.setCount, 1);
        EXPECT_EQ(pump.Mode(), PumpMode::Idle);
    }

    TEST_F(PumpControllerTest, StaysIdleWhenLevelIsFine)
    {
        pump.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Idle);
    }

    TEST_F(PumpControllerTest, StartsWhenLowSensorIsDry)
    {
        NeedWater();

        pump.Update();

        EXPECT_TRUE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Running);
        EXPECT_EQ(pump.State().timeStampOn, clock.now);
    }

    TEST_F(PumpControllerTest, StopsImmediatelyWhenHighSensorIsWet)
    {
        NeedWater();
        pump.Update();
        clock.Advance(1); // well inside the min restart interval
        low.wet = true;
        high.wet = true;

        pump.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Idle);
    }

    TEST_F(PumpControllerTest, ManualStopRefusedWithinMinRunTime)
    {
        NeedWater();
        pump.Update();
        clock.Advance(9);

        EXPECT_EQ(pump.Request(false), PumpResult::TooSoon);
        EXPECT_TRUE(relay.on);

        clock.Advance(1);
        EXPECT_EQ(pump.Request(false), PumpResult::Ok);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, StopWhenAlreadyOffIsOk)
    {
        EXPECT_EQ(pump.Request(false), PumpResult::Ok);
    }

    TEST_F(PumpControllerTest, InhibitedAutoStartDoesNotStartPump)
    {
        NeedWater();

        pump.Update(PumpController::AutoStart::Inhibit);

        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, InhibitDoesNotPreventSafetyStop)
    {
        NeedWater();
        pump.Update();
        low.wet = true;
        high.wet = true;

        pump.Update(PumpController::AutoStart::Inhibit);

        EXPECT_FALSE(relay.on);
    }

    TEST(PumpRestCurveTest, GrowsSmoothlyFromNothingToTheWholeRest)
    {
        const uint32_t max = 20 * 60, rest = 60 * 60;
        EXPECT_EQ(RestAfterRunS(0, max, rest), 0u);
        EXPECT_EQ(RestAfterRunS(max, max, rest), rest);
        EXPECT_EQ(RestAfterRunS(max * 2, max, rest), rest);
        EXPECT_EQ(RestAfterRunS(max / 2, max, rest), rest / 2);        // the middle of the curve is the middle of the rest
        uint32_t before = 0;
        for (uint32_t run = 60; run <= max; run += 60)
        {
            const uint32_t now = RestAfterRunS(run, max, rest);
            EXPECT_GE(now, before) << run;                              // never shorter for a longer run
            before = now;
        }
        EXPECT_LT(RestAfterRunS(max / 4, max, rest), rest / 4);         // a short run costs less than a straight line would
        EXPECT_EQ(RestAfterRunS(100, 0, rest), 0u);
        EXPECT_EQ(RestAfterRunS(100, max, 0), 0u);
    }

    TEST_F(PumpControllerTest, EveryStopGetsARestThatGrowsWithTheRun)
    {
        NeedWater();
        pump.Update();
        clock.Advance(15 * 60);                       // 15 of the 20 minutes
        pump.Request(false);

        const uint32_t expected = RestAfterRunS(15 * 60, 20 * 60, 60 * 60);
        EXPECT_TRUE(pump.State().isOnCooldown);
        EXPECT_EQ(pump.State().cooldownS, expected);
        EXPECT_EQ(pump.State().lastRunS, 15u * 60u);
        EXPECT_EQ(pump.Request(true), PumpResult::Cooldown);

        clock.Advance(expected - 1);
        EXPECT_EQ(pump.Request(true), PumpResult::Cooldown);
        clock.Advance(1);
        pump.Update();
        EXPECT_FALSE(pump.State().isOnCooldown);
        EXPECT_EQ(pump.Request(true), PumpResult::Ok);
        EXPECT_EQ(pump.State().lastRestS, expected);                    // measured from the stop to the next start
    }

    TEST_F(PumpControllerTest, ARunOfTheMaximumTimeGetsTheWholeRest)
    {
        NeedWater();
        pump.Update();
        clock.Advance(20 * 60);
        pump.Update();
        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.State().cooldownS, 60u * 60u);
    }

    TEST_F(PumpControllerTest, RefusesRestartWithinMinInterval)
    {
        NeedWater();
        pump.Update();
        clock.Advance(10);
        pump.Request(false);
        clock.Advance(5);

        EXPECT_EQ(pump.Request(true), PumpResult::TooSoon);
        pump.Update();
        EXPECT_FALSE(relay.on);

        clock.Advance(5);
        pump.Update();
        EXPECT_TRUE(relay.on);
    }

    TEST_F(PumpControllerTest, ManualStartRefusedWhenHighSensorWet)
    {
        low.wet = true;
        high.wet = true;

        EXPECT_EQ(pump.Request(true), PumpResult::HighLevel);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, RequestOnWhileRunningIsOk)
    {
        NeedWater();
        pump.Update();

        EXPECT_EQ(pump.Request(true), PumpResult::Ok);
        EXPECT_TRUE(relay.on);
    }

    TEST_F(PumpControllerTest, MaxOnTimeStopsPumpAndStartsCooldown)
    {
        NeedWater();
        pump.Update();
        clock.Advance(20 * 60);

        pump.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Cooldown);
        EXPECT_EQ(pump.Request(true), PumpResult::Cooldown);
        pump.Update();
        EXPECT_FALSE(relay.on); // still low on water, but locked out
    }

    TEST_F(PumpControllerTest, CooldownExpiresAndPumpRestarts)
    {
        NeedWater();
        pump.Update();
        clock.Advance(20 * 60);
        pump.Update();

        clock.Advance(60 * 60 - 1);
        pump.Update();
        EXPECT_EQ(pump.Mode(), PumpMode::Cooldown);

        clock.Advance(1);
        pump.Update();
        EXPECT_TRUE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Running);
    }

    TEST_F(PumpControllerTest, InconsistentSensorsFaultAndStopPump)
    {
        NeedWater();
        pump.Update();
        ASSERT_TRUE(relay.on);

        low.wet = false;
        high.wet = true; // physically impossible
        pump.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Fault);
        EXPECT_EQ(pump.State().fault, PumpFault::SensorInconsistent);
        EXPECT_EQ(pump.Request(true), PumpResult::Fault);
    }

    TEST_F(PumpControllerTest, FaultClearsWhenSensorsAreConsistentAgain)
    {
        low.wet = false;
        high.wet = true;
        pump.Update();
        ASSERT_EQ(pump.Mode(), PumpMode::Fault);

        high.wet = false;
        pump.Update();

        EXPECT_EQ(pump.State().fault, PumpFault::None);
    }

    TEST_F(PumpControllerTest, UnsyncedClockFaultsAndStopsPump)
    {
        NeedWater();
        pump.Update();
        ASSERT_TRUE(relay.on);

        clock.synced = false;
        pump.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.State().fault, PumpFault::NoTime);

        clock.synced = true;
        pump.Update();
        EXPECT_EQ(pump.State().fault, PumpFault::None);
    }

    TEST_F(PumpControllerTest, FaultDoesNotEraseCooldown)
    {
        NeedWater();
        pump.Update();
        clock.Advance(20 * 60);
        pump.Update();
        ASSERT_EQ(pump.Mode(), PumpMode::Cooldown);

        clock.synced = false;
        pump.Update();
        clock.synced = true;
        pump.Update();

        EXPECT_TRUE(pump.State().isOnCooldown);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, CooldownSurvivesReboot)
    {
        NeedWater();
        pump.Update();
        clock.Advance(20 * 60);
        pump.Update();
        ASSERT_EQ(pump.Mode(), PumpMode::Cooldown);

        Fakes::FakeSwitch relay2;
        PumpController rebooted(relay2, &low, &high, clock, store, log, config);
        rebooted.Begin();

        EXPECT_EQ(rebooted.Mode(), PumpMode::Cooldown);
        rebooted.Update();
        EXPECT_FALSE(relay2.on);
    }

    TEST_F(PumpControllerTest, RunningPumpIsOffAfterRebootAndRespectsMinInterval)
    {
        NeedWater();
        pump.Update();
        ASSERT_TRUE(relay.on);

        clock.Advance(3);
        Fakes::FakeSwitch relay2;
        PumpController rebooted(relay2, &low, &high, clock, store, log, config);
        rebooted.Begin();

        EXPECT_FALSE(relay2.on);
        EXPECT_EQ(rebooted.Mode(), PumpMode::Idle);
        EXPECT_EQ(rebooted.Request(true), PumpResult::TooSoon);
    }

    TEST_F(PumpControllerTest, MissingStoreUsesDefaultsAndWritesThem)
    {
        Fakes::FakeStore empty;
        Fakes::FakeSwitch relay2;
        PumpController fresh(relay2, &low, &high, clock, empty, log, config);

        fresh.Begin();

        EXPECT_EQ(fresh.Mode(), PumpMode::Idle);
        EXPECT_FALSE(empty.values.empty());
    }

    TEST_F(PumpControllerTest, EachStateChangeIsCommittedOnce)
    {
        NeedWater();
        const int before = store.commitCount;

        pump.Update();   // the pump starts

        EXPECT_EQ(store.commitCount, before + 1);
    }

    TEST_F(PumpControllerTest, CommitFailureIsLoggedButPumpStillWorks)
    {
        store.failCommits = true;
        NeedWater();

        pump.Update();

        EXPECT_TRUE(relay.on);
        bool logged = false;
        for (const auto& m : log.messages) logged = logged || m == "Failed to persist state";
        EXPECT_TRUE(logged);
    }

    TEST_F(PumpControllerTest, StoreWriteFailureIsLoggedButPumpStillWorks)
    {
        store.failWrites = true;
        NeedWater();

        pump.Update();

        EXPECT_TRUE(relay.on);
        bool logged = false;
        for (const auto& m : log.messages) logged = logged || m == "Failed to persist state";
        EXPECT_TRUE(logged);
    }

    TEST_F(PumpControllerTest, DoesNothingWhileASensorIsNotConfirmedYet)
    {
        NeedWater();
        low.known = false;

        pump.Update();
        EXPECT_FALSE(relay.on);

        EXPECT_EQ(pump.Request(true), PumpResult::Fault);   // not even by hand
        EXPECT_FALSE(relay.on);

        low.known = true;
        pump.Update();
        EXPECT_TRUE(relay.on);
    }

    TEST_F(PumpControllerTest, ARunningPumpIsStoppedWhenASensorIsLost)
    {
        NeedWater();
        pump.Update();
        ASSERT_TRUE(relay.on);

        high.known = false;                           // the device that has the sensor cannot be reached
        pump.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Idle);
    }

    TEST_F(PumpControllerTest, ALostSensorStopsThePumpEvenBeforeTheMinimumRunTime)
    {
        NeedWater();
        pump.Update();
        ASSERT_TRUE(relay.on);

        low.known = false;
        clock.now += 1;                               // 1 s after the start: a normal stop would be refused
        pump.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, ThePumpDoesNotRestartWhileASensorIsStillLost)
    {
        NeedWater();
        high.known = false;

        pump.Update();
        clock.now += 60;
        pump.Update();

        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, ThePumpRunsAgainOnceTheSensorsAreBack)
    {
        NeedWater();
        pump.Update();
        high.known = false;
        pump.Update();
        ASSERT_FALSE(relay.on);

        clock.now += 11;                              // past the minimum rest
        high.known = true;
        pump.Update();

        EXPECT_TRUE(relay.on);
    }

    TEST_F(PumpControllerTest, SensorsCanBeChangedWhileRunning)
    {
        PumpController bare{relay, nullptr, nullptr, clock, store, log, config};
        bare.Begin();
        bare.Update();
        EXPECT_FALSE(relay.on);                       // no sensors: nothing starts it

        low.wet = false;
        high.wet = false;
        bare.SetSensors(&low, &high);                 // now it has them
        bare.Update();

        EXPECT_TRUE(relay.on);
    }

    TEST_F(PumpControllerTest, LockoutStopsARunningPumpAtOnceAndKeepsItOffForTheGivenTime)
    {
        NeedWater();
        pump.Update();
        ASSERT_TRUE(relay.on);

        pump.Lockout(300);   // no minimum run time applies

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Cooldown);

        clock.now += 299;
        pump.Update();
        EXPECT_FALSE(relay.on);
        EXPECT_EQ(pump.Mode(), PumpMode::Cooldown);

        clock.now += 2;
        pump.Update();
        EXPECT_NE(pump.Mode(), PumpMode::Cooldown);
    }

    TEST_F(PumpControllerTest, LockoutLastsTheGivenTimeEvenWhenTheConfiguredCooldownIsShorter)
    {
        PumpController shortCooldown{relay, &low, &high, clock, store, log, PumpConfig{10, 10, 1200, 60}};
        shortCooldown.Begin();
        shortCooldown.Lockout(300);

        clock.now += 200;
        shortCooldown.Update();
        EXPECT_EQ(shortCooldown.Mode(), PumpMode::Cooldown);

        clock.now += 101;
        shortCooldown.Update();
        EXPECT_NE(shortCooldown.Mode(), PumpMode::Cooldown);
    }

    TEST_F(PumpControllerTest, LockoutSurvivesARestart)
    {
        NeedWater();
        pump.Update();
        pump.Lockout(300);

        PumpController restarted{relay, &low, &high, clock, store, log, config};
        restarted.Begin();

        EXPECT_EQ(restarted.Mode(), PumpMode::Cooldown);
        clock.now += 301;
        restarted.Update();
        EXPECT_NE(restarted.Mode(), PumpMode::Cooldown);
    }


    // ---- devices without level sensors

    TEST_F(PumpControllerTest, WithoutSensorsThePumpNeverStartsByItselfButCanBeStartedAndStoppedByHand)
    {
        PumpController bare{relay, nullptr, nullptr, clock, store, log, config};
        bare.Begin();

        bare.Update();
        EXPECT_FALSE(relay.on);                       // no sensors: nothing to start it

        EXPECT_EQ(bare.Request(true), PumpResult::Ok);
        EXPECT_TRUE(relay.on);

        clock.now += 11;                              // past the minimum run time
        EXPECT_EQ(bare.Request(false), PumpResult::Ok);
        EXPECT_FALSE(relay.on);
    }

    TEST_F(PumpControllerTest, WithoutSensorsTheTimeLimitStillStopsThePump)
    {
        PumpController bare{relay, nullptr, nullptr, clock, store, log, config};
        bare.Begin();
        ASSERT_EQ(bare.Request(true), PumpResult::Ok);

        clock.now += 20 * 60;
        bare.Update();

        EXPECT_FALSE(relay.on);
        EXPECT_EQ(bare.Mode(), PumpMode::Cooldown);
    }

    TEST_F(PumpControllerTest, WithoutAClockThePumpStillRefusesToRun)
    {
        PumpController bare{relay, nullptr, nullptr, clock, store, log, config};
        bare.Begin();
        clock.synced = false;

        EXPECT_EQ(bare.Request(true), PumpResult::Fault);
    }

    TEST_F(PumpControllerTest, OnlyTheHighSensorStopsARunningPumpAndRefusesAStart)
    {
        PumpController onlyHigh{relay, nullptr, &high, clock, store, log, config};
        onlyHigh.Begin();

        onlyHigh.Update();
        EXPECT_FALSE(relay.on);                       // it never starts by itself

        ASSERT_EQ(onlyHigh.Request(true), PumpResult::Ok);
        ASSERT_TRUE(relay.on);

        high.wet = true;
        onlyHigh.Update();
        EXPECT_FALSE(relay.on);                       // tank full: stopped

        clock.now += 11;
        EXPECT_EQ(onlyHigh.Request(true), PumpResult::HighLevel);
    }
}

#include "../support/Main.h"
