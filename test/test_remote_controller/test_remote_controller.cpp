#include <gtest/gtest.h>

#include <ArduinoJson.h>

#include <algorithm>
#include <cstring>

#include "../support/Fakes.h"
#include "app/Controller.h"
#include "core/RemoteFloatSwitch.h"
#include "core/RemoteSensors.h"
#include "core/RemoteSettings.h"

using namespace CE;
using namespace CE::Core;

namespace
{
    JsonDocument Parse(const std::string& json)
    {
        JsonDocument doc;
        EXPECT_FALSE(deserializeJson(doc, json)) << json;
        return doc;
    }

    // A pump controller that has a relay but no sensors of its own: they are on the sensor node.
    class RemoteControllerTest : public ::testing::Test
    {
    protected:
        Fakes::FakeClock clock;
        Fakes::FakeSwitch relay;
        Fakes::FakeStore store;
        Fakes::FakeLog log;
        Fakes::FakeSink sink;

        uint32_t nowMs = 5000;
        RemoteSensors remote{[this] { return nowMs; }};
        RemoteSettings nodeSettings{[this] { return nowMs; }};
        RemoteFloatSwitch remoteLow{remote, RemoteFloatSwitch::Which::Low, "XKC_Y23 Low (sensor node)"};
        RemoteFloatSwitch remoteHigh{remote, RemoteFloatSwitch::Which::High, "XKC_Y23 High (sensor node)"};

        App::Controller controller{&relay, nullptr, nullptr, clock, store, log, sink};

        void SetUp() override
        {
            controller.Begin();
            controller.SetRemoteSensors(&remote, &remoteLow, &remoteHigh);
            controller.SetRemoteSettings(&nodeSettings);
            remote.SetTimeoutMs(10000);
        }

        static RemoteSnapshot NodeSays(const bool lowWet, const bool highWet)
        {
            RemoteSnapshot s;
            s.hasLevel = true;
            s.levelValid = true;
            s.levelCm = 52.0f;
            s.hasWeather = true;
            s.weather = MakeWeatherSample(23.4f, 61.0f, 23.9f);
            s.low = {true, true, lowWet};
            s.high = {true, true, highWet};
            return s;
        }

        static Command PumpSet(const bool on, const int32_t id)
        {
            Command c;
            c.type = CommandType::PumpSet;
            c.id = id;
            c.on = on;
            return c;
        }

        JsonDocument State()
        {
            sink.sent.clear();
            Command c;
            c.type = CommandType::StateGet;
            c.id = 1;
            controller.OnCommand(1, c);
            return Parse(sink.sent[0].message);
        }

        bool Broadcast(const char* event) const
        {
            for (const auto& message : sink.broadcasts)
                if (message.find(event) != std::string::npos) return true;
            return false;
        }
    };

    TEST_F(RemoteControllerTest, UntilAnAddressIsSetTheNodeIsNotUsedAndThePumpIsManual)
    {
        remote.Store(NodeSays(true, false));          // an answer exists, but no address is set
        controller.Update();

        const auto doc = State();
        EXPECT_TRUE(doc["data"]["level"].isNull());
        EXPECT_TRUE(doc["data"]["weather"].isNull());
        EXPECT_TRUE(doc["data"]["xkc"].isNull());
        EXPECT_FALSE(controller.PumpSensorsPresent());

        controller.OnCommand(1, PumpSet(true, 2));
        EXPECT_TRUE(relay.on);                        // by hand, with no sensors
    }

    TEST_F(RemoteControllerTest, WithAnAddressThePumpWaitsForTheNode)
    {
        controller.SetRemoteActive(true);
        controller.Update();

        EXPECT_TRUE(controller.PumpSensorsPresent());
        const auto doc = State();
        EXPECT_FALSE(doc["data"]["level"].isNull());          // polled, so shown at once, with no value yet
        EXPECT_TRUE(doc["data"]["level"]["cm"].isNull());
        EXPECT_FALSE(doc["data"]["xkc"].isNull());
        EXPECT_TRUE(doc["data"]["xkc"]["low"].isNull());
        EXPECT_TRUE(doc["data"]["xkc"]["high"].isNull());
        EXPECT_FALSE(doc["data"]["weather"].isNull());
        EXPECT_TRUE(doc["data"]["weather"]["temperatureC"].isNull());
        EXPECT_TRUE(controller.HasLevelSensor());
        EXPECT_TRUE(controller.HasWeatherSensor());
        EXPECT_TRUE(controller.RemoteDataMissing());

        controller.OnCommand(1, PumpSet(true, 2));
        EXPECT_FALSE(relay.on);                               // not even by hand: nothing can tell when the tank is full
    }

    TEST_F(RemoteControllerTest, OnceTheNodeAnswersTheLevelTheWeatherAndTheXkcSensorsAppear)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(true, false));
        sink.broadcasts.clear();

        controller.Update();

        const auto doc = State();
        EXPECT_NEAR(doc["data"]["level"]["cm"].as<float>(), 52.0f, 0.001f);
        EXPECT_NEAR(doc["data"]["weather"]["temperatureC"].as<float>(), 23.4f, 0.001f);
        EXPECT_TRUE(doc["data"]["xkc"]["low"].as<bool>());
        EXPECT_FALSE(doc["data"]["xkc"]["high"].as<bool>());
        EXPECT_TRUE(Broadcast("tank.level"));
        EXPECT_TRUE(Broadcast("tank.weather"));
        EXPECT_TRUE(Broadcast("tank.xkc"));
        EXPECT_TRUE(controller.HasLevelSensor());
        EXPECT_TRUE(controller.HasWeatherSensor());
        EXPECT_FALSE(controller.HasLocalLevelSensor());
    }

    static Settings NodeValues()
    {
        Settings s;
        s.heightCm = 20;
        s.distanceMarginCm = 1;
        s.minLevelCm = 5;
        s.criticalLevelCm = 2;
        s.levelStopPercent = 92;
        return s;
    }

    TEST_F(RemoteControllerTest, TheLevelOfTheNodeCarriesOnlyTheReadingAndItsRange)
    {
        controller.SetRemoteActive(true);
        RemoteSnapshot node = NodeSays(true, false);
        node.distanceCm = 12.0f;
        node.hasSensorRange = true;
        node.sensor = SensorRange{3.0f, 450.0f};
        remote.Store(node);
        controller.Update();

        const auto doc = State();
        EXPECT_NEAR(doc["data"]["level"]["cm"].as<float>(), 52.0f, 0.001f);
        EXPECT_NEAR(doc["data"]["level"]["distanceCm"].as<float>(), 12.0f, 0.001f);
        for (const char* scale : {"heightCm", "maxCm", "minCm", "criticalCm", "stopPercent"})
            EXPECT_FALSE(doc["data"]["level"].containsKey(scale)) << scale;
        EXPECT_NEAR(doc["data"]["sensor"]["minDistanceCm"].as<float>(), 3.0f, 0.001f);   // the node's range, for the page's percent
        EXPECT_NEAR(doc["data"]["sensor"]["maxDistanceCm"].as<float>(), 450.0f, 0.001f);
    }

    TEST_F(RemoteControllerTest, TheNodesSettingsAreAnnouncedOnceWhenTheyArrive)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(true, false));
        controller.Update();
        const size_t before = std::count_if(sink.broadcasts.begin(), sink.broadcasts.end(), [](const std::string& m) { return m.find("remote.settings") != std::string::npos; });

        nodeSettings.Store(NodeValues(), 77);
        controller.Update();
        controller.Update();                          // nothing new: nothing more is said

        const size_t after = std::count_if(sink.broadcasts.begin(), sink.broadcasts.end(), [](const std::string& m) { return m.find("remote.settings") != std::string::npos; });
        EXPECT_EQ(after, before + 1);
        EXPECT_TRUE(Broadcast("\"heightCm\":20"));
    }

    TEST_F(RemoteControllerTest, TheNodesStartAndStopLevelsDriveTheLevelModesOfAPumpBoard)
    {
        controller.SetRemoteActive(true);
        nodeSettings.Store(NodeValues(), 1);          // 20 cm tank, margin 1: 100 % is 16 cm; starts at 5 cm, stops at 92 %

        RemoteSnapshot node = NodeSays(true, false);
        node.hasSensorRange = true;
        node.sensor = SensorRange{3.0f, 450.0f};
        node.levelCm = 4.0f;                          // below the node's start level (this board's own is 50)
        remote.Store(node);

        Command mode;
        mode.type = CommandType::SettingsSet;
        mode.id = 9;
        std::strcpy(mode.values[0].name, "pumpMode");
        mode.values[0].value = PumpDrive::Level;
        mode.valueCount = 1;
        controller.OnCommand(1, mode);
        Command confirm = mode;
        std::strcpy(confirm.values[0].name, "levelConfirmS");
        confirm.values[0].value = 0;
        controller.OnCommand(1, confirm);

        controller.Update();
        EXPECT_TRUE(relay.on);                        // 4 cm is at or below the node's 5 cm
    }

    TEST_F(RemoteControllerTest, TheNodesSettingsAreKeptInFlashAndComeBackOldAfterARestart)
    {
        controller.SetRemoteActive(true);
        nodeSettings.Store(NodeValues(), 4321);
        controller.Update();                          // taken in: kept in flash

        RemoteSettings restarted{[this] { return nowMs; }};
        App::Controller again{&relay, nullptr, nullptr, clock, store, log, sink};
        again.Begin();
        again.SetRemoteSettings(&restarted);

        const auto view = restarted.Get();
        EXPECT_TRUE(view.known);
        EXPECT_FALSE(view.fresh);                     // used, but old until the node answers
        EXPECT_EQ(view.nodeRevision, 4321u);
        EXPECT_EQ(view.values.levelStopPercent, 92);
    }

    TEST_F(RemoteControllerTest, TheAutomaticPumpFollowsTheNodesSensors)
    {
        controller.SetRemoteActive(true);

        remote.Store(NodeSays(false, false));         // low dry, high dry: water is needed
        controller.Update();
        EXPECT_TRUE(relay.on);

        remote.Store(NodeSays(true, true));           // the tank is full
        controller.Update();
        EXPECT_FALSE(relay.on);
    }

    TEST_F(RemoteControllerTest, WhenTheNodeCannotBeReachedThePumpStopsAndTheValuesBecomeUnknown)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(false, false));
        controller.Update();
        ASSERT_TRUE(relay.on);

        nowMs += 10001;                               // no answer for more than the timeout
        controller.Update();

        EXPECT_FALSE(relay.on);
        const auto doc = State();
        EXPECT_TRUE(doc["data"]["level"]["cm"].isNull());
        EXPECT_TRUE(doc["data"]["weather"]["temperatureC"].isNull());
        EXPECT_TRUE(doc["data"]["xkc"].containsKey("low"));
        EXPECT_TRUE(doc["data"]["xkc"]["low"].isNull());
        EXPECT_FALSE(controller.GetWeather().valid);
    }

    TEST_F(RemoteControllerTest, WhenTheNodeIsBackEverythingIsKnownAgain)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(true, false));
        controller.Update();
        nowMs += 20000;
        controller.Update();
        ASSERT_FALSE(controller.HasLevel());

        remote.Store(NodeSays(true, false));
        controller.Update();

        EXPECT_TRUE(controller.HasLevel());
        EXPECT_TRUE(controller.GetWeather().valid);
    }

    TEST_F(RemoteControllerTest, ClearingTheAddressRemovesWhatCameFromTheNode)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(true, false));
        controller.Update();
        ASSERT_TRUE(controller.HasLevelSensor());

        controller.SetRemoteActive(false);
        controller.Update();

        const auto doc = State();
        EXPECT_TRUE(doc["data"]["level"].isNull());
        EXPECT_TRUE(doc["data"]["weather"].isNull());
        EXPECT_TRUE(doc["data"]["xkc"].isNull());
        EXPECT_FALSE(controller.PumpSensorsPresent());
    }

    TEST_F(RemoteControllerTest, NothingIsMissingOnceTheNodeGivesEverything)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(true, false));
        controller.Update();

        EXPECT_FALSE(controller.RemoteDataMissing());
    }

    TEST_F(RemoteControllerTest, ALevelTheNodeCannotGiveIsMissingOnlyForTheLightAfterTheSetTime)
    {
        controller.SetRemoteActive(true);
        RemoteSnapshot s = NodeSays(true, false);
        s.levelValid = false;                         // the node's distance sensor has no reading
        remote.Store(s);
        controller.Update();

        EXPECT_TRUE(controller.LevelExpected());
        EXPECT_FALSE(controller.HasLevel());
        EXPECT_FALSE(controller.RemoteDataMissing());   // not at once: the level waits levelLostStopS like every level
        EXPECT_FALSE(controller.LevelLost());
        controller.SetLevelMissingS(controller.GetSettings().levelLostStopS);
        EXPECT_TRUE(controller.LevelLost());
    }

    TEST_F(RemoteControllerTest, WhenTheNodeIsLostItsValuesAreMissing)
    {
        controller.SetRemoteActive(true);
        remote.Store(NodeSays(true, false));
        controller.Update();
        nowMs += 10001;
        controller.Update();

        EXPECT_TRUE(controller.RemoteDataMissing());
    }

    TEST_F(RemoteControllerTest, NothingIsMissingWhenNoNodeIsSet)
    {
        controller.Update();
        EXPECT_FALSE(controller.RemoteDataMissing());
    }

    TEST_F(RemoteControllerTest, ASensorTheNodeDoesNotHaveIsNotShown)
    {
        controller.SetRemoteActive(true);
        RemoteSnapshot s = NodeSays(true, false);
        s.high = {};                                  // the node has no high sensor
        s.hasWeather = false;
        remote.Store(s);

        controller.Update();

        const auto doc = State();
        EXPECT_TRUE(doc["data"]["xkc"].containsKey("low"));
        EXPECT_FALSE(doc["data"]["xkc"].containsKey("high"));
        EXPECT_TRUE(doc["data"]["weather"].isNull());
    }

    TEST_F(RemoteControllerTest, ThePumpDoesNotStartByItselfWhenTheNodeHasNoHighSensor)
    {
        controller.SetRemoteActive(true);
        RemoteSnapshot s = NodeSays(false, false);
        s.high = {};
        remote.Store(s);

        controller.Update();

        EXPECT_FALSE(relay.on);                       // without both sensors known it never starts
    }

    TEST(RemoteControllerLocalTest, ASensorTheDeviceHasItselfIsNeverReplacedByTheNode)
    {
        Fakes::FakeClock clock;
        Fakes::FakeSwitch relay;
        Fakes::FakeFloat low, high;
        Fakes::FakeStore store;
        Fakes::FakeLog log;
        Fakes::FakeSink sink;
        uint32_t nowMs = 1000;
        RemoteSensors remote{[&] { return nowMs; }};
        RemoteFloatSwitch remoteLow{remote, RemoteFloatSwitch::Which::Low, "remote low"};
        RemoteFloatSwitch remoteHigh{remote, RemoteFloatSwitch::Which::High, "remote high"};
        App::Controller controller{&relay, &low, &high, clock, store, log, sink};
        controller.Begin();
        controller.SetRemoteSensors(&remote, &remoteLow, &remoteHigh);
        controller.SetRemoteActive(true);

        low.wet = false;                              // the local low sensor is dry
        high.wet = false;
        RemoteSnapshot s;
        s.low = {true, true, true};                   // the node says its own low sensor is wet: must not matter
        s.high = {true, true, true};
        remote.Store(s);
        controller.Update();

        EXPECT_TRUE(relay.on);
    }
}

#include "../support/Main.h"
