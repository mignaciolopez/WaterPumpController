#include <gtest/gtest.h>

#include "core/PumpProof.h"

using namespace CE::Core;
using Verdict = PumpProof::Verdict;

namespace
{
    PumpProof Ready(const uint32_t readings = 3, const float baselineCm = 40.0f)
    {
        PumpProof proof;
        proof.SetReadings(readings);
        EXPECT_EQ(proof.OnLevel(baselineCm), Verdict::Waiting);      // the level before the start
        proof.PumpStarted();
        return proof;
    }

    TEST(PumpProofTest, PassesAsSoonAsOneReadingIsHigherThanBeforeTheStart)
    {
        PumpProof proof = Ready();
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        EXPECT_EQ(proof.OnLevel(40.3f), Verdict::Passed);              // the second reading: no need to wait for the third
        EXPECT_FALSE(proof.Active());
    }

    TEST(PumpProofTest, FailsWhenNoneOfTheReadingsIsHigher)
    {
        PumpProof proof = Ready();
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        EXPECT_EQ(proof.OnLevel(39.8f), Verdict::Waiting);             // lower is not rising
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Failed);
        EXPECT_FALSE(proof.Active());
    }

    TEST(PumpProofTest, TheLastReadingCanStillPass)
    {
        PumpProof proof = Ready();
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        EXPECT_EQ(proof.OnLevel(41.0f), Verdict::Passed);
    }

    TEST(PumpProofTest, HigherMeansAtLeastATenthOfACentimetreAboveTheBaseline)
    {
        PumpProof proof = Ready(1, 40.0f);
        EXPECT_EQ(proof.OnLevel(40.04f), Verdict::Failed);             // below 0.1 cm: the same as before at the resolution the page shows

        PumpProof other = Ready(1, 40.0f);
        EXPECT_EQ(other.OnLevel(40.1f), Verdict::Passed);
    }

    TEST(PumpProofTest, WhileThePumpIsOffEveryReadingIsTheNewBaseline)
    {
        PumpProof proof;
        proof.SetReadings(2);
        EXPECT_EQ(proof.OnLevel(30.0f), Verdict::Waiting);
        EXPECT_EQ(proof.OnLevel(45.0f), Verdict::Waiting);             // the tank was filled by something else
        proof.PumpStarted();
        EXPECT_EQ(proof.OnLevel(44.0f), Verdict::Waiting);             // below the latest baseline: not rising
        EXPECT_EQ(proof.OnLevel(44.5f), Verdict::Failed);
    }

    TEST(PumpProofTest, WithoutABaselineOrWithZeroReadingsNothingIsTested)
    {
        PumpProof none;
        none.SetReadings(3);
        none.PumpStarted();                                           // no level was ever known
        EXPECT_FALSE(none.Active());

        PumpProof off = Ready(0);
        EXPECT_FALSE(off.Active());
        EXPECT_EQ(off.OnLevel(50.0f), Verdict::Waiting);               // just a new baseline
    }

    TEST(PumpProofTest, ALevelLostWhileThePumpIsOffForgetsTheBaseline)
    {
        PumpProof proof;
        proof.SetReadings(3);
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        proof.LevelUnknown();
        proof.PumpStarted();
        EXPECT_FALSE(proof.Active());                                  // an old level says nothing about the water now
    }

    TEST(PumpProofTest, ALevelLostWhileTheTestRunsDoesNotEndIt)
    {
        PumpProof proof = Ready();
        proof.LevelUnknown();
        EXPECT_TRUE(proof.Active());
        EXPECT_EQ(proof.OnLevel(41.0f), Verdict::Passed);
    }

    TEST(PumpProofTest, StoppingThePumpBeforeTheVerdictDecidesNothing)
    {
        PumpProof proof = Ready();
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        proof.PumpStopped();
        EXPECT_FALSE(proof.Active());
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);             // a reading with the pump off is a baseline again
    }

    TEST(PumpProofTest, EachStartCountsItsReadingsAgain)
    {
        PumpProof proof = Ready(2);
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);
        proof.PumpStopped();
        proof.PumpStarted();
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Waiting);             // the first of two again
        EXPECT_EQ(proof.OnLevel(40.0f), Verdict::Failed);
    }
}

#include "../support/Main.h"
