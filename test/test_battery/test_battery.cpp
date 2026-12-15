#include "../support/Fakes.h"
#include <gtest/gtest.h>

#include <ArduinoJson.h>

#include "adapters/codec/CodecCommon.h"
#include "core/Battery.h"
#include "core/Settings.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    TEST(LiIonPercentTest, TheCurvePointsAreWhatTheyAre)
    {
        EXPECT_EQ(LiIonPercent(4200), 100);
        EXPECT_EQ(LiIonPercent(3950), 75);
        EXPECT_EQ(LiIonPercent(3800), 50);
        EXPECT_EQ(LiIonPercent(3700), 25);
        EXPECT_EQ(LiIonPercent(3500), 5);
        EXPECT_EQ(LiIonPercent(3300), 0);
    }

    TEST(LiIonPercentTest, ItIsLimitedAtBothEnds)
    {
        EXPECT_EQ(LiIonPercent(4350), 100);
        EXPECT_EQ(LiIonPercent(3100), 0);
        EXPECT_EQ(LiIonPercent(0), 0);
    }

    TEST(LiIonPercentTest, ItGoesInStraightLinesBetweenThePoints)
    {
        EXPECT_EQ(LiIonPercent(4075), 88);     // halfway between 75 and 100 (87.5 rounds up)
        EXPECT_EQ(LiIonPercent(3875), 63);     // halfway between 50 and 75
        EXPECT_EQ(LiIonPercent(3750), 38);     // halfway between 25 and 50 (37.5)
        EXPECT_EQ(LiIonPercent(3600), 15);     // halfway between 5 and 25
        EXPECT_EQ(LiIonPercent(3400), 3);      // halfway between 0 and 5 (2.5)
    }

    TEST(LiIonPercentTest, ItNeverGoesDownWhenTheVoltageGoesUp)
    {
        int32_t last = -1;
        for (int32_t mv = 3000; mv <= 4400; ++mv)
        {
            const int32_t percent = LiIonPercent(mv);
            EXPECT_GE(percent, last) << mv << " mV";
            last = percent;
        }
    }

    TEST(EvaluateBatteryTest, AFullCellIsOk)
    {
        const Settings settings;
        const BatteryState state = EvaluateBattery(4150, settings);
        EXPECT_TRUE(state.known);
        EXPECT_TRUE(state.connected);
        EXPECT_EQ(state.mv, 4150);
        EXPECT_EQ(state.status, BatteryStatus::Ok);
        EXPECT_GT(state.percent, 90);
    }

    TEST(EvaluateBatteryTest, TheThresholdsAreTheSettings)
    {
        Settings settings;               // low 20, critical 10
        EXPECT_EQ(EvaluateBattery(3650, settings).status, BatteryStatus::Low);        // 3650 mV = 15 %
        EXPECT_EQ(EvaluateBattery(3540, settings).status, BatteryStatus::Critical);   // 9 %
        EXPECT_EQ(EvaluateBattery(3800, settings).status, BatteryStatus::Ok);         // 50 %

        settings.batteryLowPercent = 60;
        EXPECT_EQ(EvaluateBattery(3800, settings).status, BatteryStatus::Low);        // 50 % is low now
    }

    TEST(BatteryTypeTest, LiPoIsTheDefaultAndKeepsTheCurveItAlwaysHad)
    {
        const Settings settings;
        EXPECT_EQ(settings.batteryType, BatteryType::LiPo);
        EXPECT_EQ(EvaluateBattery(3800, settings).percent, 50);
        EXPECT_EQ(EvaluateBattery(4200, settings).percent, 100);
        EXPECT_EQ(EvaluateBattery(3300, settings).percent, 0);
    }

    TEST(BatteryTypeTest, LiFePO4UsesItsOwnFlatCurve)
    {
        Settings settings;
        settings.batteryType = BatteryType::LiFePO4;
        EXPECT_EQ(BatteryPercent(3600, CurveFor(settings)), 100);
        EXPECT_EQ(BatteryPercent(3330, CurveFor(settings)), 75);
        EXPECT_EQ(BatteryPercent(3300, CurveFor(settings)), 50);
        EXPECT_EQ(BatteryPercent(3250, CurveFor(settings)), 25);
        EXPECT_EQ(BatteryPercent(3100, CurveFor(settings)), 5);
        EXPECT_EQ(BatteryPercent(2800, CurveFor(settings)), 0);
        EXPECT_EQ(EvaluateBattery(3300, settings).percent, 50);     // a LiPo cell at 3.30 V is empty; a LiFePO4 one is half full
        EXPECT_EQ(EvaluateBattery(3700, settings).percent, 100);
        EXPECT_EQ(EvaluateBattery(2700, settings).percent, 0);
    }

    TEST(BatteryTypeTest, TheCustomCurveIsTheSixVoltagesOfTheSettings)
    {
        Settings settings;
        settings.batteryType = BatteryType::Custom;
        settings.batteryCustomMv100 = 12600;                       // not a cell voltage: any six falling numbers are a curve
        settings.batteryCustomMv75 = 12000;
        settings.batteryCustomMv50 = 11500;
        settings.batteryCustomMv25 = 11000;
        settings.batteryCustomMv5 = 10500;
        settings.batteryCustomMv0 = 10000;
        const BatteryCurve curve = CurveFor(settings);
        EXPECT_EQ(BatteryPercent(12600, curve), 100);
        EXPECT_EQ(BatteryPercent(11500, curve), 50);
        EXPECT_EQ(BatteryPercent(10000, curve), 0);
        EXPECT_EQ(BatteryPercent(11750, curve), 63);               // halfway between 75 and 50 (62.5)
    }

    TEST(BatteryTypeTest, TheDefaultCustomCurveIsTheLiPoOne)
    {
        Settings custom;
        custom.batteryType = BatteryType::Custom;
        const Settings lipo;
        for (int32_t mv = 3200; mv <= 4300; mv += 25)
            EXPECT_EQ(EvaluateBattery(mv, custom).percent, EvaluateBattery(mv, lipo).percent) << mv;
    }

    TEST(BatteryTypeTest, ACurveThatDoesNotGoDownIsRefusedAndNothingChanges)
    {
        Settings settings;
        const SettingUpdate lower[] = {{"batteryCustomMv50", 3900}};     // still below the 75 % voltage (3950)
        EXPECT_EQ(SetSettings(settings, lower, 1), SettingResult::Ok);

        const SettingUpdate bad[] = {{"batteryCustomMv25", 3950}};       // not below the 50 % voltage (3900)
        EXPECT_NE(SetSettings(settings, bad, 1), SettingResult::Ok);
        EXPECT_EQ(settings.batteryCustomMv25, 3700);

        const SettingUpdate together[] = {{"batteryCustomMv50", 3600}, {"batteryCustomMv25", 3550}};   // both at once: falling again
        EXPECT_EQ(SetSettings(settings, together, 2), SettingResult::Ok);
    }

    TEST(BatteryTypeTest, TheTypeAndTheSamplesHaveTheirRanges)
    {
        Settings settings;
        EXPECT_EQ(settings.batterySamples, 16);
        const SettingUpdate okay[] = {{"batteryType", 2}, {"batterySamples", 64}};
        EXPECT_EQ(SetSettings(settings, okay, 2), SettingResult::Ok);
        const SettingUpdate type[] = {{"batteryType", 3}};
        EXPECT_NE(SetSettings(settings, type, 1), SettingResult::Ok);
        const SettingUpdate none[] = {{"batterySamples", 0}};
        EXPECT_NE(SetSettings(settings, none, 1), SettingResult::Ok);
        const SettingUpdate many[] = {{"batterySamples", 65}};
        EXPECT_NE(SetSettings(settings, many, 1), SettingResult::Ok);
    }

    TEST(EvaluateBatteryTest, TheCalibrationIsAddedToTheReading)
    {
        Settings settings;
        settings.batteryCalibrationMv = -100;
        const BatteryState state = EvaluateBattery(3900, settings);
        EXPECT_EQ(state.mv, 3800);
        EXPECT_EQ(state.percent, 50);
    }

    TEST(EvaluateBatteryTest, NothingWiredIsNotABattery)
    {
        const Settings settings;
        for (const int32_t mv : {0, 150, 1999})
        {
            const BatteryState state = EvaluateBattery(mv, settings);
            EXPECT_TRUE(state.known) << mv;
            EXPECT_FALSE(state.connected) << mv;
            EXPECT_EQ(state.status, BatteryStatus::NotConnected) << mv;
            EXPECT_EQ(state.percent, 0) << mv;
        }
        EXPECT_TRUE(EvaluateBattery(2000, settings).connected);
    }

    TEST(EvaluateBatteryTest, AReadingNoCellCanGiveIsNoBatteryEither)
    {
        const Settings settings;                                    // a pin left floating reads high: 5.79 V with the divider's ratio of 2
        for (const int32_t mv : {4801, 5790, 6600})
        {
            const BatteryState state = EvaluateBattery(mv, settings);
            EXPECT_FALSE(state.connected) << mv;
            EXPECT_EQ(state.status, BatteryStatus::NotConnected) << mv;
            EXPECT_EQ(state.percent, 0) << mv;
        }
        EXPECT_TRUE(EvaluateBattery(4800, settings).connected);     // the limit itself is still a battery
        EXPECT_TRUE(EvaluateBattery(4200, settings).connected);
    }

    TEST(BatteryStatusNameTest, TheWireNames)
    {
        EXPECT_STREQ(BatteryStatusName(BatteryStatus::Unknown), "unknown");
        EXPECT_STREQ(BatteryStatusName(BatteryStatus::NotConnected), "none");
        EXPECT_STREQ(BatteryStatusName(BatteryStatus::Ok), "ok");
        EXPECT_STREQ(BatteryStatusName(BatteryStatus::Low), "low");
        EXPECT_STREQ(BatteryStatusName(BatteryStatus::Critical), "critical");
    }

    TEST(BatterySettingsTest, TheThresholdsHaveTheirRulesAndRanges)
    {
        Settings s;
        EXPECT_EQ(s.batteryCalibrationMv, 0);
        EXPECT_EQ(s.batteryReadS, 10);
        EXPECT_EQ(s.batteryLowPercent, 20);
        EXPECT_EQ(s.batteryCriticalPercent, 10);

        EXPECT_EQ(SetSetting(s, "batteryCalibrationMv", 501), SettingResult::OutOfRange);
        EXPECT_EQ(SetSetting(s, "batteryCalibrationMv", -500), SettingResult::Ok);
        EXPECT_EQ(SetSetting(s, "batteryReadS", 0), SettingResult::OutOfRange);
        EXPECT_EQ(SetSetting(s, "batteryReadS", 3600), SettingResult::Ok);
        EXPECT_EQ(SetSetting(s, "batteryCriticalPercent", 20), SettingResult::Inconsistent);   // not below the low one
        EXPECT_EQ(SetSetting(s, "batteryLowPercent", 10), SettingResult::Inconsistent);        // not above the critical one
        EXPECT_EQ(SetSetting(s, "batteryLowPercent", 30), SettingResult::Ok);
        EXPECT_EQ(SetSetting(s, "batteryCriticalPercent", 25), SettingResult::Ok);
    }

    TEST(BatteryCodecTest, TheStateIsShownWithVoltsPercentAndStatus)
    {
        const Settings settings;
        JsonDocument doc;
        Adapters::Codec::FillBattery(doc.to<JsonObject>(), EvaluateBattery(3917, settings));
        EXPECT_TRUE(doc["connected"].as<bool>());
        EXPECT_NEAR(doc["volts"].as<float>(), 3.92f, 0.001f);
        EXPECT_EQ(doc["percent"].as<int>(), 70);
        EXPECT_STREQ(doc["status"], "ok");
    }

    TEST(BatteryCodecTest, WithoutAReadingOrABatteryTheNumbersAreNull)
    {
        JsonDocument unknown;
        Adapters::Codec::FillBattery(unknown.to<JsonObject>(), BatteryState{});
        EXPECT_FALSE(unknown["connected"].as<bool>());
        EXPECT_TRUE(unknown["volts"].isNull());
        EXPECT_TRUE(unknown["percent"].isNull());
        EXPECT_STREQ(unknown["status"], "unknown");

        const Settings settings;
        JsonDocument none;
        Adapters::Codec::FillBattery(none.to<JsonObject>(), EvaluateBattery(120, settings));
        EXPECT_FALSE(none["connected"].as<bool>());
        EXPECT_NEAR(none["volts"].as<float>(), 0.12f, 0.001f);   // what the pin reads is still shown
        EXPECT_TRUE(none["percent"].isNull());
        EXPECT_STREQ(none["status"], "none");
    }
}

#include "../support/Main.h"
