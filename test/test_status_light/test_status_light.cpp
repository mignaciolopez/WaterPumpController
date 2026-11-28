#include <gtest/gtest.h>

#include "core/StatusLight.h"

using namespace CE::Core;

namespace
{
    const LedPattern kSteadyGreen{LedColor::Green, LedEffect::Steady};
    const LedPattern kSteadyYellow{LedColor::Yellow, LedEffect::Steady};
    const LedPattern kSteadyBlue{LedColor::Blue, LedEffect::Steady};
    const LedPattern kFastBlueBlink{LedColor::Blue, LedEffect::FastBlink};
    const LedPattern kBlinkBlue{LedColor::Blue, LedEffect::Blink};
    const LedPattern kBreatheBlue{LedColor::Blue, LedEffect::Breathe};
    const LedPattern kSteadyRed{LedColor::Red, LedEffect::Steady};
    const LedPattern kBlinkRed{LedColor::Red, LedEffect::Blink};

    StatusInputs AllFine()
    {
        StatusInputs in;
        in.wifiUp = true;
        in.clockSynced = true;
        return in;
    }

    TEST(StatusLightTest, SteadyGreenWhenEverythingIsFine)
    {
        EXPECT_EQ(DecideLed(AllFine()), kSteadyGreen);
    }

    TEST(StatusLightTest, SteadyYellowWhileThePumpRuns)
    {
        StatusInputs in = AllFine();
        in.pumpOn = true;
        EXPECT_EQ(DecideLed(in), kSteadyYellow);
    }

    TEST(StatusLightTest, SteadyBlueWhileStartingWithNoWifi)
    {
        EXPECT_EQ(DecideLed(StatusInputs{}), kSteadyBlue);
    }

    TEST(StatusLightTest, SteadyBlueWithoutWifiOrUntilTheClockIsSet)
    {
        StatusInputs in = AllFine();
        in.wifiUp = false;
        EXPECT_EQ(DecideLed(in), kSteadyBlue);

        in = AllFine();
        in.clockSynced = false;
        in.pumpFault = PumpFault::NoTime;   // waiting for the clock is not a red fault
        EXPECT_EQ(DecideLed(in), kSteadyBlue);
    }

    TEST(StatusLightTest, FastBlueBlinkWhileTheFileIsArriving)
    {
        StatusInputs in = AllFine();
        in.uploading = true;
        EXPECT_EQ(DecideLed(in), kFastBlueBlink);
    }

    TEST(StatusLightTest, NormalBlueBlinkWhileRestartingIntoTheNewFirmware)
    {
        StatusInputs in = AllFine();
        in.restarting = true;
        EXPECT_EQ(DecideLed(in), kBlinkBlue);
    }

    TEST(StatusLightTest, BlueBreathingWhileTheNewFirmwareIsTested)
    {
        StatusInputs in = AllFine();
        in.testingFirmware = true;
        EXPECT_EQ(DecideLed(in), kBreatheBlue);
    }

    TEST(StatusLightTest, FirmwareWorkWinsOverThePumpAndSilentSensors)
    {
        StatusInputs in = AllFine();
        in.testingFirmware = true;
        in.pumpOn = true;
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kBreatheBlue);
    }

    TEST(StatusLightTest, TheLaterStepOfAnUpdateWinsOverTheEarlierOne)
    {
        StatusInputs in = AllFine();
        in.uploading = true;
        in.restarting = true;
        in.testingFirmware = true;
        EXPECT_EQ(DecideLed(in), kFastBlueBlink);

        in.uploading = false;
        EXPECT_EQ(DecideLed(in), kBlinkBlue);
    }

    TEST(StatusLightTest, SteadyRedForAPumpFaultOrASystemFault)
    {
        StatusInputs in = AllFine();
        in.pumpFault = PumpFault::SensorInconsistent;
        EXPECT_EQ(DecideLed(in), kSteadyRed);

        in = AllFine();
        in.systemFault = true;
        EXPECT_EQ(DecideLed(in), kSteadyRed);
    }

    TEST(StatusLightTest, ASteadyFaultWinsOverEverything)
    {
        StatusInputs in;
        in.uploading = true;
        in.systemFault = true;
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kSteadyRed);
    }

    TEST(StatusLightTest, BlinkingRedWhenTheDistanceHasNoData)
    {
        StatusInputs in = AllFine();
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kBlinkRed);
    }

    TEST(StatusLightTest, BlinkingRedWhenTheWeatherHasNoData)
    {
        StatusInputs in = AllFine();
        in.weatherMissing = true;
        EXPECT_EQ(DecideLed(in), kBlinkRed);
    }

    TEST(StatusLightTest, BlinkingRedWinsOverTheRunningPump)
    {
        StatusInputs in = AllFine();
        in.pumpOn = true;
        in.weatherMissing = true;
        EXPECT_EQ(DecideLed(in), kBlinkRed);
    }

    TEST(StatusLightTest, MissingSensorDataIsNotAFaultDuringTheStartupGrace)
    {
        StatusInputs in = AllFine();
        in.distanceMissing = true;
        in.weatherMissing = true;
        in.startupGrace = true;
        EXPECT_EQ(DecideLed(in), kSteadyGreen);

        in.pumpOn = true;
        EXPECT_EQ(DecideLed(in), kSteadyYellow);
    }

    TEST(StatusLightTest, NoWifiStaysBlueEvenWhenASensorIsSilent)
    {
        StatusInputs in;
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kSteadyBlue);
    }
}

#include "../support/Main.h"
