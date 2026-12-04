#include <gtest/gtest.h>

#include <string>

#include "adapters/codec/RemoteCodec.h"

using namespace CE::Core;
using CE::Adapters::RemoteCodec::DecodeNodeState;

namespace
{
    bool Decode(const std::string& json, RemoteSnapshot& s)
    {
        return DecodeNodeState(json.c_str(), json.size(), s);
    }

    TEST(RemoteCodecTest, ReadsAFullStateOfASensorNode)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"level":{"cm":52.3,"distanceCm":88},"sensor":{"minDistanceCm":3,"maxDistanceCm":450},"settingsRev":987654,)"
                           R"("weather":{"temperatureC":23.4,"humidity":61,"heatIndexC":23.9},"xkc":{"low":true,"high":false}})", s));

        EXPECT_TRUE(s.hasLevel);
        EXPECT_TRUE(s.levelValid);
        EXPECT_NEAR(s.levelCm, 52.3f, 0.001f);
        EXPECT_NEAR(s.distanceCm, 88.0f, 0.001f);
        EXPECT_TRUE(s.hasSensorRange);
        EXPECT_FLOAT_EQ(s.sensor.minDistanceCm, 3.0f);
        EXPECT_FLOAT_EQ(s.sensor.maxDistanceCm, 450.0f);
        EXPECT_EQ(s.settingsRev, 987654u);
        EXPECT_TRUE(s.hasWeather);
        EXPECT_TRUE(s.weather.valid);
        EXPECT_NEAR(s.weather.temperatureC, 23.4f, 0.001f);
        EXPECT_TRUE(s.low.present);
        EXPECT_TRUE(s.low.known);
        EXPECT_TRUE(s.low.detecting);
        EXPECT_TRUE(s.high.present);
        EXPECT_TRUE(s.high.known);
        EXPECT_FALSE(s.high.detecting);
    }

    TEST(RemoteCodecTest, AnUnknownLevelAndWeatherAreStillPresent)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"level":{"cm":null},"weather":{"temperatureC":null,"humidity":null,"heatIndexC":null}})", s));

        EXPECT_TRUE(s.hasLevel);
        EXPECT_FALSE(s.levelValid);
        EXPECT_TRUE(s.hasWeather);
        EXPECT_FALSE(s.weather.valid);
    }

    TEST(RemoteCodecTest, ReadsWhichSensorsSeeWaterApproaching)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"xkc":{"low":false,"high":false,"approaching":{"low":true,"high":false}}})", s));

        EXPECT_TRUE(s.low.approaching);
        EXPECT_FALSE(s.high.approaching);
    }

    TEST(RemoteCodecTest, ReadsWhichSensorsSeeWaterLeaving)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"xkc":{"low":true,"high":true,"approaching":{"low":false,"high":false},"leaving":{"low":false,"high":true}}})", s));

        EXPECT_FALSE(s.low.leaving);
        EXPECT_TRUE(s.high.leaving);
    }

    TEST(RemoteCodecTest, AnOlderNodeWithoutTheApproachingInformationHasNoneApproaching)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"xkc":{"low":false,"high":false}})", s));

        EXPECT_FALSE(s.low.approaching);
        EXPECT_FALSE(s.high.approaching);
    }

    TEST(RemoteCodecTest, AnXkcSensorThatIsNotConfirmedIsPresentButNotKnown)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"xkc":{"low":null,"high":true}})", s));

        EXPECT_TRUE(s.low.present);
        EXPECT_FALSE(s.low.known);
        EXPECT_TRUE(s.high.known);
    }

    TEST(RemoteCodecTest, WhatTheNodeDoesNotHaveIsNotPresent)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"pump":{"mode":"idle"},"xkc":{"low":true}})", s));   // no level, no weather, no high sensor

        EXPECT_FALSE(s.hasLevel);
        EXPECT_FALSE(s.hasWeather);
        EXPECT_TRUE(s.low.present);
        EXPECT_FALSE(s.high.present);
    }

    TEST(RemoteCodecTest, AStateWithoutXkcHasNone)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"level":{"cm":10}})", s));

        EXPECT_FALSE(s.low.present);
        EXPECT_FALSE(s.high.present);
    }

    TEST(RemoteCodecTest, AWeatherWithOutOfRangeValuesIsInvalid)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"weather":{"temperatureC":23,"humidity":200,"heatIndexC":23}})", s));

        EXPECT_TRUE(s.hasWeather);
        EXPECT_FALSE(s.weather.valid);
    }

    TEST(RemoteCodecTest, RejectsWhatIsNotAState)
    {
        RemoteSnapshot s;
        s.hasLevel = true;
        EXPECT_FALSE(Decode("not json", s));
        EXPECT_FALSE(Decode("[]", s));
        EXPECT_FALSE(Decode("", s));
        EXPECT_TRUE(s.hasLevel);                        // untouched by a failed decode
    }

    TEST(RemoteCodecTest, AnOlderNodeThatSaysNoRevisionOrRangeLeavesThemOut)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"level":{"cm":10,"heightCm":140,"maxCm":135}})", s));     // the fields of an older node are ignored
        EXPECT_EQ(s.settingsRev, 0u);
        EXPECT_FALSE(s.hasSensorRange);
    }

    TEST(RemoteCodecTest, ReadsTheNodesSensorSettings)
    {
        Settings values;
        const std::string body = R"({"heightCm":20,"minLevelCm":5,"criticalLevelCm":2,"levelStopPercent":92,"distanceMarginCm":1,)"
                                 R"("filteredDistanceOffsetCm":3,"radarDelayIdleS":4,"radarDelayActiveS":2,"medianWindow":7,"weatherDelayS":45,"xkcConfirmS":8,"xkcReadIdleS":3,"xkcReadActiveS":1,)"
                                 R"("pumpMode":3,"batteryLowPercent":30})";                  // what is not the sensors' is not taken
        ASSERT_TRUE(CE::Adapters::RemoteCodec::DecodeNodeSettings(body.c_str(), body.size(), values));

        EXPECT_EQ(values.heightCm, 20);
        EXPECT_EQ(values.minLevelCm, 5);
        EXPECT_EQ(values.criticalLevelCm, 2);
        EXPECT_EQ(values.levelStopPercent, 92);
        EXPECT_EQ(values.xkcConfirmS, 8);
        EXPECT_EQ(values.pumpMode, Settings{}.pumpMode);
        EXPECT_EQ(values.batteryLowPercent, Settings{}.batteryLowPercent);
    }

    TEST(RemoteCodecTest, SettingsThatAreIncompleteOrOutOfRangeAreNotTaken)
    {
        Settings values;
        const std::string missing = R"({"heightCm":20,"minLevelCm":5})";
        EXPECT_FALSE(CE::Adapters::RemoteCodec::DecodeNodeSettings(missing.c_str(), missing.size(), values));
        EXPECT_EQ(values.heightCm, Settings{}.heightCm);                                      // nothing of it was taken

        const std::string bad = R"({"heightCm":5,"minLevelCm":5,"criticalLevelCm":2,"levelStopPercent":92,"distanceMarginCm":1,)"
                                R"("filteredDistanceOffsetCm":3,"radarDelayIdleS":4,"radarDelayActiveS":2,"medianWindow":7,"weatherDelayS":45,"xkcConfirmS":8,"xkcReadIdleS":3,"xkcReadActiveS":1})";
        EXPECT_FALSE(CE::Adapters::RemoteCodec::DecodeNodeSettings(bad.c_str(), bad.size(), values));       // heightCm 5 is below 20

        EXPECT_FALSE(CE::Adapters::RemoteCodec::DecodeNodeSettings("not json", 8, values));
    }
}

#include "../support/Main.h"
