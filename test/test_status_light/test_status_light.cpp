#include <gtest/gtest.h>

#include "core/StatusLight.h"

using namespace CE::Core;

namespace
{
    StatusInputs AllFine()
    {
        StatusInputs in;
        in.wifiUp = true;
        in.clockSynced = true;
        return in;
    }

    TEST(StatusLightTest, GreenWhenEverythingIsFine)
    {
        EXPECT_EQ(DecideLed(AllFine()), LedColor::Green);
    }

    TEST(StatusLightTest, BlueWhileStartingWithNoWifi)
    {
        EXPECT_EQ(DecideLed(StatusInputs{}), LedColor::Blue);
    }

    TEST(StatusLightTest, BlueWithoutWifiEvenWhenTheClockIsSet)
    {
        StatusInputs in = AllFine();
        in.wifiUp = false;
        EXPECT_EQ(DecideLed(in), LedColor::Blue);
    }

    TEST(StatusLightTest, BlueUntilTheClockIsSet)
    {
        StatusInputs in = AllFine();
        in.clockSynced = false;
        in.pumpFault = PumpFault::NoTime;   // waiting for the clock is not a red fault
        EXPECT_EQ(DecideLed(in), LedColor::Blue);
    }

    TEST(StatusLightTest, BlueWhileUpdatingAndWhileTestingTheNewFirmware)
    {
        StatusInputs in = AllFine();
        in.updating = true;
        EXPECT_EQ(DecideLed(in), LedColor::Blue);

        in.updating = false;
        in.testingFirmware = true;
        EXPECT_EQ(DecideLed(in), LedColor::Blue);
    }

    TEST(StatusLightTest, RedForAPumpFault)
    {
        StatusInputs in = AllFine();
        in.pumpFault = PumpFault::SensorInconsistent;
        EXPECT_EQ(DecideLed(in), LedColor::Red);
    }

    TEST(StatusLightTest, RedForASystemFault)
    {
        StatusInputs in = AllFine();
        in.systemFault = true;
        EXPECT_EQ(DecideLed(in), LedColor::Red);
    }

    TEST(StatusLightTest, AFaultWinsOverNotReadyAndUpdating)
    {
        StatusInputs in;
        in.updating = true;
        in.systemFault = true;
        EXPECT_EQ(DecideLed(in), LedColor::Red);
    }
}

#include "../support/Main.h"
