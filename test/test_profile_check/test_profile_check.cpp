#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "app/ProfileCheck.h"

using namespace CE::App;

namespace
{
    // A complete board, as in the real profile.
    Profile Full()
    {
        return Profile{"test", 25, 26, 27, DistanceSensorType::A02YYUW_PWM, 19, 18, 2, WeatherSensorType::Dht11, 21,
                       32, 33, 22, false, 110, true, false, "ssid", "pass", "pool.ntp.org", 80, "tank", kNoPin, 1.0f, false, 0};
    }

    bool Mentions(const std::vector<std::string>& lines, const std::string& text)
    {
        return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(text) != std::string::npos; });
    }

    TEST(ProfileCheckTest, AFullBoardIsFine)
    {
        const ProfileReport report = CheckProfile(Full());
        EXPECT_TRUE(report.errors.empty());
        EXPECT_TRUE(report.warnings.empty());
    }

    TEST(ProfileCheckTest, ThePredicatesTellWhatTheBoardHas)
    {
        Profile p = Full();
        EXPECT_TRUE(HasPump(p));
        EXPECT_TRUE(HasPumpSensors(p));
        EXPECT_TRUE(HasDistance(p));
        EXPECT_TRUE(HasWeather(p));
        EXPECT_TRUE(HasLed(p));

        p.pumpRelayPin = kNoPin;
        p.xkcHighPin = kNoPin;
        p.distanceSensor = DistanceSensorType::None;
        p.weatherSensor = WeatherSensorType::None;
        p.ledRedPin = p.ledGreenPin = p.ledBluePin = kNoPin;
        EXPECT_FALSE(HasPump(p));
        EXPECT_FALSE(HasPumpSensors(p));
        EXPECT_TRUE(HasXkcLow(p));
        EXPECT_FALSE(HasDistance(p));
        EXPECT_FALSE(HasWeather(p));
        EXPECT_FALSE(HasLed(p));
    }

    TEST(ProfileCheckTest, ASensorOnlyNodeIsFine)
    {
        Profile p = Full();
        p.pumpRelayPin = kNoPin;

        const ProfileReport report = CheckProfile(p);
        EXPECT_TRUE(report.errors.empty());
        EXPECT_TRUE(report.warnings.empty());
    }

    TEST(ProfileCheckTest, AManualPumpWithoutAnySensorIsFineButWarned)
    {
        Profile p = Full();
        p.xkcLowPin = p.xkcHighPin = kNoPin;
        p.distanceSensor = DistanceSensorType::None;
        p.weatherSensor = WeatherSensorType::None;

        const ProfileReport report = CheckProfile(p);
        EXPECT_TRUE(report.errors.empty());
        EXPECT_TRUE(Mentions(report.warnings, "by hand"));
    }

    TEST(ProfileCheckTest, APumpNeedsTheNetwork)
    {
        Profile p = Full();
        p.network = false;

        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "needs the network"));
    }

    TEST(ProfileCheckTest, TwoDevicesOnOnePinIsAnError)
    {
        Profile p = Full();
        p.weatherPin = p.xkcLowPin;

        const ProfileReport report = CheckProfile(p);
        EXPECT_TRUE(Mentions(report.errors, "GPIO 26"));
    }

    TEST(ProfileCheckTest, AbsentDevicesDoNotCountAsUsingPins)
    {
        Profile p = Full();
        p.distanceSensor = DistanceSensorType::None;
        p.distanceRxPin = p.distanceTxPin = 5;      // left over, but there is no such sensor
        p.weatherSensor = WeatherSensorType::None;
        p.weatherPin = 5;

        EXPECT_TRUE(CheckProfile(p).errors.empty());
    }

    TEST(ProfileCheckTest, ASensorNeedsItsPins)
    {
        Profile p = Full();
        p.distanceRxPin = kNoPin;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "RX and its TX"));

        p = Full();
        p.weatherPin = kNoPin;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "data pin"));
    }

    TEST(ProfileCheckTest, OneXkcSensorOnlyIsWarned)
    {
        Profile p = Full();
        p.xkcHighPin = kNoPin;

        const ProfileReport report = CheckProfile(p);
        EXPECT_TRUE(report.errors.empty());
        EXPECT_TRUE(Mentions(report.warnings, "only one XKC"));
    }

    TEST(ProfileCheckTest, ASensorNodeLinkNeedsTheNetwork)
    {
        Profile p = Full();
        p.remoteSensors = true;
        EXPECT_TRUE(CheckProfile(p).errors.empty());

        p.pumpRelayPin = kNoPin;
        p.network = false;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "sensor node needs the network"));
    }

    TEST(ProfileCheckTest, TheHostnameMustBeADnsLabel)
    {
        Profile p = Full();
        p.hostname = "Bomba";
        EXPECT_TRUE(CheckProfile(p).errors.empty());
        p.hostname = "";
        EXPECT_TRUE(CheckProfile(p).errors.empty());   // no name is allowed
        p.hostname = "bad name.local";
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "hostname"));
    }

    TEST(ProfileCheckTest, TheBatteryNeedsAGoodDividerAndItsOwnPin)
    {
        Profile p = Full();
        p.batteryPin = 2;
        p.batteryDividerRatio = 2.0f;
        EXPECT_TRUE(CheckProfile(p).errors.empty());

        p.batteryDividerRatio = 0.5f;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "divider ratio"));

        p.batteryDividerRatio = 2.0f;
        p.batteryPin = p.pumpRelayPin;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "battery"));
    }

    TEST(ProfileCheckTest, TheCpuSpeedMustBeOneTheChipHas)
    {
        Profile p = Full();
        for (const uint16_t ok : {0, 80, 160, 240})
        {
            p.cpuMhz = ok;
            EXPECT_TRUE(CheckProfile(p).errors.empty()) << ok;
        }
        p.cpuMhz = 100;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "CPU speed"));
    }

    TEST(ProfileCheckTest, TheNetworkNeedsAPort)
    {
        Profile p = Full();
        p.httpPort = 0;
        EXPECT_TRUE(Mentions(CheckProfile(p).errors, "HTTP port"));
    }

    TEST(ProfileCheckTest, WithoutANetworkOrAPumpOnlyAWarningRemains)
    {
        Profile p = Full();
        p.pumpRelayPin = kNoPin;
        p.network = false;

        const ProfileReport report = CheckProfile(p);
        EXPECT_TRUE(report.errors.empty());
        EXPECT_TRUE(Mentions(report.warnings, "no network and no pump"));
    }
}

#include "../support/Main.h"
