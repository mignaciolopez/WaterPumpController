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
        ASSERT_TRUE(Decode(R"({"level":{"cm":52.3,"heightCm":140,"maxCm":135,"distanceCm":88,"minCm":50,"criticalCm":20,"stopPercent":92},"sensor":{"minDistanceCm":3,"maxDistanceCm":450},)"
                           R"("weather":{"temperatureC":23.4,"humidity":61,"heatIndexC":23.9},"xkc":{"low":true,"high":false}})", s));

        EXPECT_TRUE(s.hasLevel);
        EXPECT_TRUE(s.levelValid);
        EXPECT_NEAR(s.levelCm, 52.3f, 0.001f);
        EXPECT_NEAR(s.heightCm, 140.0f, 0.001f);
        EXPECT_NEAR(s.maxCm, 135.0f, 0.001f);
        EXPECT_NEAR(s.distanceCm, 88.0f, 0.001f);
        EXPECT_NEAR(s.minCm, 50.0f, 0.001f);
        EXPECT_NEAR(s.criticalCm, 20.0f, 0.001f);
        EXPECT_NEAR(s.stopPercent, 92.0f, 0.001f);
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
        ASSERT_TRUE(Decode(R"({"level":{"cm":null,"heightCm":140},"weather":{"temperatureC":null,"humidity":null,"heatIndexC":null}})", s));

        EXPECT_TRUE(s.hasLevel);
        EXPECT_FALSE(s.levelValid);
        EXPECT_NEAR(s.heightCm, 140.0f, 0.001f);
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

    TEST(RemoteCodecTest, ALevelWithoutAHeightHasHeightZero)
    {
        RemoteSnapshot s;
        ASSERT_TRUE(Decode(R"({"level":{"cm":10}})", s));
        EXPECT_FLOAT_EQ(s.heightCm, 0.0f);
    }
}

#include "../support/Main.h"
