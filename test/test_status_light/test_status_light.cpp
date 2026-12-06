#include <gtest/gtest.h>

#include "core/StatusLight.h"

using namespace CE::Core;

namespace
{
    const LedPattern kSteadyGreen{LedColor::Green, LedEffect::Steady};
    const LedPattern kPumpBreathing{LedColor::GreenBlue, LedEffect::Breathe};
    const LedPattern kSteadyYellow{LedColor::Yellow, LedEffect::Steady};
    const LedPattern kFastYellowBlink{LedColor::Yellow, LedEffect::FastBlink};
    const LedPattern kYellowBlink{LedColor::Yellow, LedEffect::Blink};
    const LedPattern kYellowBreathing{LedColor::Yellow, LedEffect::Breathe};
    const LedPattern kSteadyRed{LedColor::Red, LedEffect::Steady};
    const LedPattern kSensorFault{LedColor::GreenRed, LedEffect::BreatheFast};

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

    TEST(StatusLightTest, GreenAndBlueBreathingWhileThePumpRuns)
    {
        StatusInputs in = AllFine();
        in.pumpOn = true;
        EXPECT_EQ(DecideLed(in), kPumpBreathing);
    }

    TEST(StatusLightTest, SteadyYellowWhileStartingWithNoWifi)
    {
        EXPECT_EQ(DecideLed(StatusInputs{}), kSteadyYellow);
    }

    TEST(StatusLightTest, SteadyYellowWithoutWifiOrUntilTheClockIsSet)
    {
        StatusInputs in = AllFine();
        in.wifiUp = false;
        EXPECT_EQ(DecideLed(in), kSteadyYellow);

        in = AllFine();
        in.clockSynced = false;
        in.pumpFault = PumpFault::NoTime;   // waiting for the clock is not a red fault
        EXPECT_EQ(DecideLed(in), kSteadyYellow);
    }

    TEST(StatusLightTest, FastYellowBlinkWhileTheFileIsArriving)
    {
        StatusInputs in = AllFine();
        in.uploading = true;
        EXPECT_EQ(DecideLed(in), kFastYellowBlink);
    }

    TEST(StatusLightTest, NormalYellowBlinkWhileRestartingIntoTheNewFirmware)
    {
        StatusInputs in = AllFine();
        in.restarting = true;
        EXPECT_EQ(DecideLed(in), kYellowBlink);
    }

    TEST(StatusLightTest, YellowBreathingWhileTheNewFirmwareIsTested)
    {
        StatusInputs in = AllFine();
        in.testingFirmware = true;
        EXPECT_EQ(DecideLed(in), kYellowBreathing);
    }

    TEST(StatusLightTest, AWaterLevelModePumpWithoutALevelForTooLongIsRedSteady)
    {
        StatusInputs in = AllFine();
        in.pumpFault = PumpFault::NoLevel;
        EXPECT_EQ(DecideLed(in), (LedPattern{LedColor::Red, LedEffect::Steady}));
    }

    TEST(StatusLightTest, APumpThatDidNotMoveWaterIsRedSteady)
    {
        StatusInputs in = AllFine();
        in.pumpFault = PumpFault::PumpDry;
        EXPECT_EQ(DecideLed(in), (LedPattern{LedColor::Red, LedEffect::Steady}));
    }

    TEST(StatusLightTest, ALevelMissingForTooLongIsGreenAndRedBreathingFast)
    {
        StatusInputs in = AllFine();
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), (LedPattern{LedColor::GreenRed, LedEffect::BreatheFast}));
    }

    TEST(StatusLightTest, FirmwareWorkWinsOverThePumpAndSilentSensors)
    {
        StatusInputs in = AllFine();
        in.testingFirmware = true;
        in.pumpOn = true;
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kYellowBreathing);
    }

    TEST(StatusLightTest, TheLaterStepOfAnUpdateWinsOverTheEarlierOne)
    {
        StatusInputs in = AllFine();
        in.uploading = true;
        in.restarting = true;
        in.testingFirmware = true;
        EXPECT_EQ(DecideLed(in), kFastYellowBlink);

        in.uploading = false;
        EXPECT_EQ(DecideLed(in), kYellowBlink);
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

    TEST(StatusLightTest, FastGreenRedBreathingWhenTheDistanceHasNoData)
    {
        StatusInputs in = AllFine();
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kSensorFault);
    }

    TEST(StatusLightTest, FastGreenRedBreathingWhenTheWeatherHasNoData)
    {
        StatusInputs in = AllFine();
        in.weatherMissing = true;
        EXPECT_EQ(DecideLed(in), kSensorFault);
    }

    TEST(StatusLightTest, MissingSensorDataWinsOverTheRunningPump)
    {
        StatusInputs in = AllFine();
        in.pumpOn = true;
        in.weatherMissing = true;
        EXPECT_EQ(DecideLed(in), kSensorFault);
    }

    TEST(StatusLightTest, MissingSensorDataIsNotAFaultDuringTheStartupGrace)
    {
        StatusInputs in = AllFine();
        in.distanceMissing = true;
        in.weatherMissing = true;
        in.startupGrace = true;
        EXPECT_EQ(DecideLed(in), kSteadyGreen);

        in.pumpOn = true;
        EXPECT_EQ(DecideLed(in), kPumpBreathing);
    }

    TEST(StatusLightTest, ALostSensorNodeIsASteadyRedFault)
    {
        StatusInputs in = AllFine();
        in.linkLost = true;
        EXPECT_EQ(DecideLed(in), kSteadyRed);
    }

    TEST(StatusLightTest, ALostSensorNodeWinsOverEverythingLikeAnyFault)
    {
        StatusInputs in = AllFine();
        in.linkLost = true;
        in.uploading = true;
        in.pumpOn = true;
        in.nodeDataMissing = true;
        EXPECT_EQ(DecideLed(in), kSteadyRed);
    }

    TEST(StatusLightTest, NoDataFromTheSensorNodeBreathesFastAtOnce)
    {
        StatusInputs in = AllFine();
        in.nodeDataMissing = true;
        in.startupGrace = true;                        // the grace period is for the device's own sensors, not for the node
        EXPECT_EQ(DecideLed(in), kSensorFault);
    }

    TEST(StatusLightTest, AnXkcSensorWithoutAConfirmedStateBreathesFastAfterTheStartupGrace)
    {
        StatusInputs in = AllFine();
        in.xkcMissing = true;
        in.startupGrace = true;
        EXPECT_EQ(DecideLed(in), kSteadyGreen);

        in.startupGrace = false;
        EXPECT_EQ(DecideLed(in), kSensorFault);
    }

    TEST(StatusLightTest, ADeviceWithoutANetworkDoesNotWaitForWifiOrTheClock)
    {
        StatusInputs in;            // no WiFi, no clock
        in.hasNetwork = false;
        EXPECT_EQ(DecideLed(in), kSteadyGreen);

        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kSensorFault);
    }

    TEST(StatusLightTest, NoWifiStaysYellowEvenWhenASensorIsSilent)
    {
        StatusInputs in;
        in.distanceMissing = true;
        EXPECT_EQ(DecideLed(in), kSteadyYellow);
    }
}

#include "../support/Main.h"
