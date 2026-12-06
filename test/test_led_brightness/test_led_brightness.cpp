#include <gtest/gtest.h>

#include "core/LedBrightness.h"

using namespace CE::Core;

namespace
{
    Settings Configured(const int day, const int night)
    {
        Settings s;
        s.ledDayPercent = day;
        s.ledNightPercent = night;
        s.nightStartHour = 22;
        s.nightEndHour = 8;
        return s;
    }

    TEST(LedBrightnessTest, TheDefaultsAreFullByDayAndAFifthAtNight)
    {
        const Settings s;
        EXPECT_EQ(s.ledDayPercent, 100);
        EXPECT_EQ(s.ledNightPercent, 20);
    }

    TEST(LedBrightnessTest, ByDayItIsTheDayBrightness)
    {
        const LedLevels levels = LedLevelsFor(Configured(80, 10), true, 12);
        EXPECT_EQ(levels.percent, 80);
        EXPECT_EQ(levels.alertPercent, 80);
    }

    TEST(LedBrightnessTest, DuringThePumpsNightHoursItIsTheNightBrightness)
    {
        for (const int hour : {22, 23, 0, 3, 7})
            EXPECT_EQ(LedLevelsFor(Configured(80, 10), true, hour).percent, 10) << hour;
        for (const int hour : {8, 9, 21})
            EXPECT_EQ(LedLevelsFor(Configured(80, 10), true, hour).percent, 80) << hour;
    }

    TEST(LedBrightnessTest, AFaultIsNeverDimmedByTheNightBrightness)
    {
        const LedLevels levels = LedLevelsFor(Configured(80, 0), true, 2);
        EXPECT_EQ(levels.percent, 0);                       // everything else is dark
        EXPECT_EQ(levels.alertPercent, 80);                 // but a fault is shown at the day brightness
    }

    TEST(LedBrightnessTest, AFaultIsNeverHiddenEvenWhenTheDayBrightnessIsZero)
    {
        const LedLevels levels = LedLevelsFor(Configured(0, 0), true, 12);
        EXPECT_EQ(levels.percent, 0);
        EXPECT_EQ(levels.alertPercent, 100);
    }

    TEST(LedBrightnessTest, WhileTheClockIsNotSetItIsDay)
    {
        const LedLevels levels = LedLevelsFor(Configured(70, 5), false, 2);
        EXPECT_EQ(levels.percent, 70);
    }

    TEST(LedBrightnessTest, TheNightHoursAreTheSameTheLevelRulesUse)
    {
        Settings s = Configured(100, 20);
        s.nightStartHour = 1;
        s.nightEndHour = 5;                                  // a night that does not cross midnight
        EXPECT_EQ(LedLevelsFor(s, true, 3).percent, 20);
        EXPECT_EQ(LedLevelsFor(s, true, 6).percent, 100);
        EXPECT_EQ(LedLevelsFor(s, true, 23).percent, 100);
    }
}

#include "../support/Main.h"
