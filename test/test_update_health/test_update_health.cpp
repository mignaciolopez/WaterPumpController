#include <gtest/gtest.h>

#include "core/UpdateHealth.h"

using namespace CE::Core;

namespace
{
    HealthInputs Good() { return HealthInputs{true, true, 0, 200000}; }

    // Runs `seconds` ticks with the same inputs; returns the last verdict.
    HealthVerdict TickFor(UpdateHealth& health, const HealthInputs& inputs, const uint32_t seconds)
    {
        HealthVerdict verdict;
        for (uint32_t i = 0; i < seconds && verdict.result == HealthResult::Testing; ++i) verdict = health.Tick(inputs);
        return verdict;
    }

    TEST(UpdateHealthTest, PassesAfterTheTestTimeWhenEverythingIsFine)
    {
        UpdateHealth health;
        EXPECT_EQ(TickFor(health, Good(), 119).result, HealthResult::Testing);
        EXPECT_EQ(health.Tick(Good()).result, HealthResult::Healthy);
    }

    TEST(UpdateHealthTest, CountsDownTheTimeLeft)
    {
        UpdateHealth health;
        EXPECT_EQ(health.SecondsLeft(), 120u);
        TickFor(health, Good(), 20);
        EXPECT_EQ(health.SecondsLeft(), 100u);
    }

    TEST(UpdateHealthTest, FailsWhenWifiNeverConnects)
    {
        UpdateHealth health;
        HealthInputs in = Good();
        in.wifiUp = false;

        const auto verdict = TickFor(health, in, 200);

        EXPECT_EQ(verdict.result, HealthResult::Failed);
        EXPECT_EQ(verdict.failure, HealthFailure::NoWifi);
    }

    TEST(UpdateHealthTest, FailsWhenTheClockNeverSynchronizes)
    {
        UpdateHealth health;
        HealthInputs in = Good();
        in.clockSynced = false;

        EXPECT_EQ(TickFor(health, in, 200).failure, HealthFailure::NoClock);
    }

    TEST(UpdateHealthTest, ToleratesSlowConnectingWithinTheDeadline)
    {
        UpdateHealth health;
        HealthInputs slow{false, false, 0, 200000};
        TickFor(health, slow, 40);

        EXPECT_EQ(TickFor(health, Good(), 80).result, HealthResult::Healthy);
    }

    TEST(UpdateHealthTest, ToleratesAShortWifiOutage)
    {
        UpdateHealth health;
        TickFor(health, Good(), 50);
        HealthInputs down = Good();
        down.wifiUp = false;
        TickFor(health, down, 20);

        EXPECT_EQ(TickFor(health, Good(), 80).result, HealthResult::Healthy);
    }

    TEST(UpdateHealthTest, FailsWhenWifiStaysDownAfterConnecting)
    {
        UpdateHealth health;
        TickFor(health, Good(), 30);
        HealthInputs down = Good();
        down.wifiUp = false;

        EXPECT_EQ(TickFor(health, down, 60).failure, HealthFailure::WifiLost);
    }

    TEST(UpdateHealthTest, DoesNotPassWhileWifiIsDownAtTheEnd)
    {
        UpdateHealth health;
        TickFor(health, Good(), 100);
        HealthInputs down = Good();
        down.wifiUp = false;

        EXPECT_EQ(TickFor(health, down, 25).result, HealthResult::Testing);
    }

    TEST(UpdateHealthTest, FailsWhenTheControlLoopStalls)
    {
        UpdateHealth health;
        TickFor(health, Good(), 10);
        HealthInputs stalled = Good();
        stalled.loopStalledS = 11;

        EXPECT_EQ(health.Tick(stalled).failure, HealthFailure::LoopStalled);
    }

    TEST(UpdateHealthTest, FailsWhenMemoryRunsLow)
    {
        UpdateHealth health;
        HealthInputs low = Good();
        low.freeHeap = 10000;

        EXPECT_EQ(health.Tick(low).failure, HealthFailure::LowMemory);
    }

    TEST(UpdateHealthTest, EveryFailureHasAText)
    {
        for (const auto failure : {HealthFailure::NoWifi, HealthFailure::NoClock, HealthFailure::WifiLost,
                                   HealthFailure::LoopStalled, HealthFailure::LowMemory, HealthFailure::Crashed})
            EXPECT_STRNE(HealthFailureText(failure), "");
    }
}

#include "../support/Main.h"
