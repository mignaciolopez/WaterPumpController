#include <gtest/gtest.h>

#include <ArduinoJson.h>

#include <string>

#include "adapters/codec/RestCodec.h"

using namespace CE;
using namespace CE::Core;
using namespace CE::Adapters::RestCodec;

namespace
{
    const PumpState kPump;
    const LevelState kLevel{true, 80.0f};
    const LevelState kLevel80_04{true, 80.04f};
    const LevelState kLevelUnknown{false, 0.0f};
}

namespace
{
    ErrorCode Pump(const std::string& body, Command& command)
    {
        return DecodePumpBody(body.data(), body.size(), command);
    }

    ErrorCode SettingsBody(const std::string& body, Command& command)
    {
        return DecodeSettingsBody(body.data(), body.size(), command);
    }

    JsonDocument Parse(const std::string& json)
    {
        JsonDocument doc;
        EXPECT_FALSE(deserializeJson(doc, json)) << json;
        return doc;
    }
}

TEST(RestCodecDecodeTest, PumpBodyOnAndOff)
{
    Command c;
    EXPECT_EQ(Pump(R"({"on":true})", c), ErrorCode::None);
    EXPECT_EQ(c.type, CommandType::PumpSet);
    EXPECT_TRUE(c.on);

    EXPECT_EQ(Pump(R"({"on":false})", c), ErrorCode::None);
    EXPECT_FALSE(c.on);
}

TEST(RestCodecDecodeTest, TheClearBodyMustBeAnEmptyObject)
{
    Command command;
    EXPECT_EQ(DecodePumpClearBody("{}", 2, command), ErrorCode::None);
    EXPECT_EQ(command.type, CommandType::PumpClearFault);

    EXPECT_EQ(DecodePumpClearBody("{\"on\":true}", 11, command), ErrorCode::UnknownField);
    EXPECT_EQ(DecodePumpClearBody("[]", 2, command), ErrorCode::BadRequest);
    EXPECT_EQ(DecodePumpClearBody("nope", 4, command), ErrorCode::BadRequest);
    EXPECT_EQ(DecodePumpClearBody("", 0, command), ErrorCode::BadRequest);
}

TEST(RestCodecDecodeTest, PumpBodyRejectsBadInput)
{
    Command c;
    EXPECT_EQ(Pump("", c), ErrorCode::BadRequest);
    EXPECT_EQ(Pump("{not json", c), ErrorCode::BadRequest);
    EXPECT_EQ(Pump("[true]", c), ErrorCode::BadRequest);
    EXPECT_EQ(Pump("{}", c), ErrorCode::BadRequest);
    EXPECT_EQ(Pump(R"({"on":1})", c), ErrorCode::BadRequest);
    EXPECT_EQ(Pump(R"({"on":"true"})", c), ErrorCode::BadRequest);
    EXPECT_EQ(DecodePumpBody(nullptr, 5, c), ErrorCode::BadRequest);
}

TEST(RestCodecDecodeTest, PumpBodyTooLargeIsRejected)
{
    Command c;
    const std::string big = R"({"on":true,"pad":")" + std::string(kMaxBodyBytes, 'x') + "\"}";

    EXPECT_EQ(Pump(big, c), ErrorCode::BadRequest);
}

TEST(RestCodecDecodeTest, SettingsBodyCollectsValues)
{
    Command c;
    ASSERT_EQ(SettingsBody(R"({"minLevelCm":90,"heightCm":100,"utcOffsetHours":-5})", c), ErrorCode::None);

    EXPECT_EQ(c.type, CommandType::SettingsSet);
    ASSERT_EQ(c.valueCount, 3u);
    int64_t offset = 0;
    for (size_t i = 0; i < c.valueCount; ++i)
        if (std::string(c.values[i].name) == "utcOffsetHours") offset = c.values[i].value;
    EXPECT_EQ(offset, -5);
}

TEST(RestCodecDecodeTest, SettingsBodyRejectsBadInput)
{
    Command c;
    EXPECT_EQ(SettingsBody("", c), ErrorCode::BadRequest);
    EXPECT_EQ(SettingsBody("{}", c), ErrorCode::BadRequest);
    EXPECT_EQ(SettingsBody("[1]", c), ErrorCode::BadRequest);
    EXPECT_EQ(SettingsBody(R"({"minLevelCm":1.5})", c), ErrorCode::InvalidValue);
    EXPECT_EQ(SettingsBody(R"({"minLevelCm":"50"})", c), ErrorCode::InvalidValue);
    EXPECT_EQ(SettingsBody(R"({")" + std::string(40, 'a') + R"(":1})", c), ErrorCode::UnknownField);
}

TEST(RestCodecEncodeTest, StateHasPumpAndLevelWithoutAnEnvelope)
{
    PumpState pump;
    pump.isOn = true;

    const auto doc = Parse(EncodeState(&pump, &kLevel80_04));

    EXPECT_STREQ(doc["pump"]["mode"], "running");
    EXPECT_NEAR(doc["level"]["cm"].as<float>(), 80.0f, 0.001f);
    EXPECT_TRUE(doc["ok"].isNull());
    EXPECT_TRUE(doc["id"].isNull());
}

TEST(RestCodecEncodeTest, StateCarriesTheSensorRangeWhenKnown)
{
    const auto doc = Parse(EncodeState(&kPump, &kLevel, SensorRange{3.0f, 450.0f}));

    EXPECT_FLOAT_EQ(doc["sensor"]["minDistanceCm"].as<float>(), 3.0f);
    EXPECT_FLOAT_EQ(doc["sensor"]["maxDistanceCm"].as<float>(), 450.0f);
}

TEST(RestCodecEncodeTest, StateLeavesTheSensorOutWhenTheRangeIsUnknown)
{
    EXPECT_TRUE(Parse(EncodeState(&kPump, &kLevel))["sensor"].isNull());
}

TEST(RestCodecEncodeTest, StateCarriesTheWeatherWhenThereIsASensor)
{
    const WeatherSample weather = MakeWeatherSample(23.4f, 61.0f, 24.0f);

    const auto doc = Parse(EncodeState(&kPump, &kLevel, SensorRange{}, &weather));

    EXPECT_NEAR(doc["weather"]["temperatureC"].as<float>(), 23.4f, 0.001f);
    EXPECT_NEAR(doc["weather"]["humidity"].as<float>(), 61.0f, 0.001f);
}

TEST(RestCodecEncodeTest, StateLeavesWeatherOutWithoutASensor)
{
    EXPECT_TRUE(Parse(EncodeState(&kPump, &kLevel))["weather"].isNull());
}

TEST(RestCodecEncodeTest, UnknownLevelIsNull)
{
    EXPECT_TRUE(Parse(EncodeState(&kPump, &kLevelUnknown))["level"]["cm"].isNull());
}

TEST(RestCodecEncodeTest, SettingsAreAFlatObjectWithEveryField)
{
    const CE::Core::Settings settings;

    const auto doc = Parse(EncodeSettings(settings));

    for (size_t i = 0; i < SettingFieldCount(); ++i)
    {
        const auto& field = SettingFieldAt(i);
        EXPECT_EQ(doc[field.name].as<int>(), settings.*(field.member)) << field.name;
    }
}

TEST(RestCodecRoundTripTest, TheFullSettingsObjectFitsInOneRequestBody)
{
    // A client may read all settings and send them back; the body must stay under the request limit.
    const std::string body = EncodeSettings(CE::Core::Settings{});
    ASSERT_LE(body.size(), kMaxBodyBytes) << body.size() << " bytes";

    Command command;
    EXPECT_EQ(DecodeSettingsBody(body.data(), body.size(), command), ErrorCode::None);
    EXPECT_EQ(command.valueCount, SettingFieldCount());
}

TEST(RestCodecEncodeTest, InfoCarriesTheFirmwareTheUpdateAndTheDevice)
{
    DeviceInfo info;
    info.firmware.name = "WaterPumpController";
    info.firmware.version = "2ff725e";
    info.firmware.buildTime = "2026-11-28T18:02:11Z";
    info.firmware.target = "esp32u-devkit";
    info.firmware.partition = "app1";
    info.firmware.slotBytes = 1310720;
    info.firmware.imageBytes = 918993;
    info.firmware.state = ImageState::Testing;
    info.update.last = UpdateResult::RolledBack;
    info.update.reason = "WiFi did not come back";
    info.update.testSecondsLeft = 42;
    info.timeUnix = 1795875075;
    info.timeSynced = true;
    info.uptimeS = 77;
    info.resetReason = "software";
    info.hostname = "Tanque";
    info.freeHeap = 200000;
    info.minFreeHeap = 183000;

    const auto doc = Parse(EncodeInfo(info));

    EXPECT_STREQ(doc["firmware"]["version"], "2ff725e");
    EXPECT_STREQ(doc["firmware"]["target"], "esp32u-devkit");
    EXPECT_STREQ(doc["firmware"]["partition"], "app1");
    EXPECT_STREQ(doc["firmware"]["state"], "testing");
    EXPECT_EQ(doc["firmware"]["slotBytes"].as<int>(), 1310720);
    EXPECT_STREQ(doc["update"]["last"], "rolledBack");
    EXPECT_STREQ(doc["update"]["reason"], "WiFi did not come back");
    EXPECT_EQ(doc["update"]["testSecondsLeft"].as<int>(), 42);
    EXPECT_EQ(doc["device"]["time"].as<long long>(), 1795875075LL);
    EXPECT_TRUE(doc["device"]["timeSynced"].as<bool>());
    EXPECT_STREQ(doc["device"]["resetReason"], "software");
    EXPECT_STREQ(doc["device"]["hostname"], "Tanque");
}

TEST(RestCodecEncodeTest, InfoHasANullTestTimeWhenNothingIsBeingTested)
{
    const auto doc = Parse(EncodeInfo(DeviceInfo{}));

    EXPECT_TRUE(doc["update"]["testSecondsLeft"].isNull());
    EXPECT_STREQ(doc["firmware"]["state"], "valid");
    EXPECT_STREQ(doc["update"]["last"], "none");
}

TEST(RestCodecWifiTest, DecodesANetworkAndItsPassword)
{
    WifiCredentials c;
    const std::string body = R"({"ssid":"Home","password":"12345678"})";
    ASSERT_EQ(DecodeWifiBody(body.c_str(), body.size(), c), ErrorCode::None);
    EXPECT_EQ(c.ssid, "Home");
    EXPECT_EQ(c.password, "12345678");
}

TEST(RestCodecWifiTest, AnOpenNetworkNeedsNoPassword)
{
    WifiCredentials c;
    const std::string body = R"({"ssid":"Cafe"})";
    ASSERT_EQ(DecodeWifiBody(body.c_str(), body.size(), c), ErrorCode::None);
    EXPECT_EQ(c.password, "");
}

TEST(RestCodecWifiTest, RejectsBadBodies)
{
    WifiCredentials c{"keep", "keep"};
    auto decode = [&](const std::string& body) { return DecodeWifiBody(body.c_str(), body.size(), c); };

    EXPECT_EQ(decode("nope"), ErrorCode::BadRequest);
    EXPECT_EQ(decode("[]"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"password":"12345678"})"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"ssid":5})"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"ssid":"Home","password":5})"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"ssid":"Home","color":"red"})"), ErrorCode::UnknownField);
    EXPECT_EQ(decode(R"({"ssid":"","password":"12345678"})"), ErrorCode::InvalidValue);
    EXPECT_EQ(decode(R"({"ssid":"Home","password":"short"})"), ErrorCode::InvalidValue);
    EXPECT_EQ(c.ssid, "keep");   // nothing changed by a refused body
}

TEST(RestCodecWifiTest, StatusNeverCarriesAPasswordAndHasNullsWhenOffline)
{
    WifiStatus status;
    status.ssid = "Home";
    status.saved = true;

    const auto offline = Parse(EncodeWifi(status));
    EXPECT_STREQ(offline["ssid"], "Home");
    EXPECT_FALSE(offline["connected"].as<bool>());
    EXPECT_TRUE(offline["ip"].isNull());
    EXPECT_TRUE(offline["rssiDbm"].isNull());
    EXPECT_TRUE(offline["gateway"].isNull());
    EXPECT_TRUE(offline["latencyMs"].isNull());
    EXPECT_FALSE(offline["password"].is<const char*>());

    status.connected = true;
    status.ip = "192.168.1.50";
    status.rssiDbm = -61;
    status.gateway = "192.168.1.1";
    status.latencyMs = 4;
    const auto online = Parse(EncodeWifi(status));
    EXPECT_STREQ(online["ip"], "192.168.1.50");
    EXPECT_STREQ(online["gateway"], "192.168.1.1");
    EXPECT_EQ(online["latencyMs"].as<int>(), 4);
    EXPECT_EQ(online["rssiDbm"].as<int>(), -61);
    EXPECT_STREQ(online["lastChange"], "none");
}

TEST(RestCodecEncodeTest, OkAndErrorBodies)
{
    EXPECT_EQ(EncodeOk(), R"({"ok":true})");
    EXPECT_EQ(EncodeError(ErrorCode::PumpCooldown), R"({"ok":false,"err":"PUMP_COOLDOWN"})");
}

TEST(RestCodecEncodeTest, HttpStatusMapping)
{
    EXPECT_EQ(HttpStatus(ErrorCode::None), 200);
    EXPECT_EQ(HttpStatus(ErrorCode::BadRequest), 400);
    EXPECT_EQ(HttpStatus(ErrorCode::UnknownField), 400);
    EXPECT_EQ(HttpStatus(ErrorCode::InvalidValue), 422);
    EXPECT_EQ(HttpStatus(ErrorCode::PumpCooldown), 409);
    EXPECT_EQ(HttpStatus(ErrorCode::PumpTooSoon), 409);
    EXPECT_EQ(HttpStatus(ErrorCode::HighLevel), 409);
    EXPECT_EQ(HttpStatus(ErrorCode::PumpFault), 409);
    EXPECT_EQ(HttpStatus(ErrorCode::Internal), 500);
}

namespace
{
    TEST(RestCodecXkcTest, TheStateCarriesTheXkcSensorsAndTheLevelWithoutTheTanksScale)
    {
        XkcState xkc;
        xkc.low = XkcReading{true, false};
        xkc.high = XkcReading{true, true};
        const LevelState level{true, 52.0f, 88.0f};

        const auto doc = Parse(EncodeState(&kPump, &level, SensorRange{}, nullptr, &xkc));

        EXPECT_FALSE(doc["xkc"]["low"].as<bool>());
        EXPECT_TRUE(doc["xkc"]["high"].as<bool>());
        EXPECT_NEAR(doc["level"]["cm"].as<float>(), 52.0f, 0.001f);
        EXPECT_FALSE(doc["level"].containsKey("heightCm"));
    }

    TEST(RestCodecXkcTest, TheStateSaysWhenTheSettingsChange)
    {
        EXPECT_EQ(Parse(EncodeState(&kPump, &kLevel, SensorRange{}, nullptr, nullptr, nullptr, 424242u))["settingsRev"].as<uint32_t>(), 424242u);
        EXPECT_FALSE(Parse(EncodeState(&kPump, &kLevel)).containsKey("settingsRev"));
    }

    TEST(RestCodecXkcTest, WithoutXkcTheStateHasNoXkcBlock)
    {
        EXPECT_FALSE(Parse(EncodeState(&kPump, &kLevel)).containsKey("xkc"));
    }
}

namespace
{
    TEST(RestCodecRemoteTest, DecodesAnAddress)
    {
        std::string address = "keep";
        const std::string body = R"({"address":"192.168.100.50"})";
        ASSERT_EQ(DecodeRemoteBody(body.c_str(), body.size(), address), ErrorCode::None);
        EXPECT_EQ(address, "192.168.100.50");
    }

    TEST(RestCodecRemoteTest, AnEmptyAddressClearsIt)
    {
        std::string address = "keep";
        const std::string body = R"({"address":""})";
        ASSERT_EQ(DecodeRemoteBody(body.c_str(), body.size(), address), ErrorCode::None);
        EXPECT_EQ(address, "");
    }

    TEST(RestCodecRemoteTest, RejectsBadBodies)
    {
        std::string address = "keep";
        auto decode = [&](const std::string& body) { return DecodeRemoteBody(body.c_str(), body.size(), address); };

        EXPECT_EQ(decode("nope"), ErrorCode::BadRequest);
        EXPECT_EQ(decode("[]"), ErrorCode::BadRequest);
        EXPECT_EQ(decode("{}"), ErrorCode::BadRequest);
        EXPECT_EQ(decode(R"({"address":5})"), ErrorCode::BadRequest);
        EXPECT_EQ(decode(R"({"address":"1.2.3.4","port":80})"), ErrorCode::UnknownField);
        EXPECT_EQ(decode(R"({"address":"node..local"})"), ErrorCode::InvalidValue);
        EXPECT_EQ(decode(R"({"address":"1.2.3"})"), ErrorCode::InvalidValue);
        EXPECT_EQ(address, "keep");                     // nothing changed by a refused body
    }

    TEST(RestCodecRemoteTest, TheLinkIsEncoded)
    {
        RemoteStatus status;
        status.address = "192.168.100.50";
        status.linked = true;
        status.everLinked = true;
        status.lastContactS = 2;
        status.timeoutS = 10;

        const auto doc = Parse(EncodeRemote(status));
        EXPECT_STREQ(doc["address"], "192.168.100.50");
        EXPECT_TRUE(doc["linked"].as<bool>());
        EXPECT_EQ(doc["lastContactS"].as<int>(), 2);
        EXPECT_EQ(doc["timeoutS"].as<int>(), 10);
        EXPECT_TRUE(doc["error"].isNull());
    }

    TEST(RestCodecRemoteTest, WithoutAContactTheLastContactIsNullAndTheErrorIsShown)
    {
        RemoteStatus status;
        status.address = "192.168.100.50";
        status.error = "no answer";

        const auto doc = Parse(EncodeRemote(status));
        EXPECT_FALSE(doc["linked"].as<bool>());
        EXPECT_TRUE(doc["lastContactS"].isNull());
        EXPECT_STREQ(doc["error"], "no answer");
    }
}

TEST(RestCodecLogTest, LibraryLinesAreMarkedAndTheFirmwaresOwnAreNot)
{
    std::vector<LogLine> lines(2);
    lines[0].seq = 1; lines[0].tag = "REST"; lines[0].message = "ours";
    lines[1].seq = 2; lines[1].tag = "wifi"; lines[1].message = "theirs"; lines[1].system = true;

    const auto doc = Parse(EncodeLog(lines, 2));

    EXPECT_FALSE(doc["lines"][0].containsKey("time"));          // the clock was not set when these were written
    EXPECT_FALSE(doc["lines"][0].containsKey("system"));
    EXPECT_TRUE(doc["lines"][1]["system"].as<bool>());
}

TEST(RestCodecLogTest, ALineWrittenWithTheClockSetCarriesItsTime)
{
    std::vector<LogLine> lines(2);
    lines[0].seq = 1; lines[0].ms = 5000; lines[0].tag = "A"; lines[0].message = "after the clock was set"; lines[0].epochS = 1795875075;
    lines[1].seq = 2; lines[1].ms = 5100; lines[1].tag = "A"; lines[1].message = "before";

    const auto doc = Parse(EncodeLog(lines, 2));

    EXPECT_EQ(doc["lines"][0]["time"].as<int64_t>(), 1795875075);   // Unix seconds, UTC
    EXPECT_EQ(doc["lines"][0]["ms"].as<int>(), 5000);               // the uptime stays
    EXPECT_FALSE(doc["lines"][1].containsKey("time"));
}

TEST(RestCodecLoginTest, ALoginBodyHasAUserAndAPassword)
{
    std::string user, password;
    const std::string ok = R"({"user":"admin","password":"s3cret"})";
    EXPECT_EQ(DecodeLoginBody(ok.c_str(), ok.size(), user, password), ErrorCode::None);
    EXPECT_EQ(user, "admin");
    EXPECT_EQ(password, "s3cret");
}

TEST(RestCodecLoginTest, ARefusedLoginBody)
{
    std::string user, password;
    auto decode = [&](const std::string& body) { return DecodeLoginBody(body.c_str(), body.size(), user, password); };
    EXPECT_EQ(decode("nope"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"user":"admin"})"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"user":"admin","password":5})"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"user":"admin","password":"x","extra":1})"), ErrorCode::UnknownField);
}

TEST(RestCodecLoginTest, ThePasswordBodyMayLeaveTheUserOut)
{
    std::string current, user = "old", password;
    const std::string body = R"({"current":"admin","password":"newpass"})";
    EXPECT_EQ(DecodePasswordBody(body.c_str(), body.size(), current, user, password), ErrorCode::None);
    EXPECT_EQ(current, "admin");
    EXPECT_EQ(password, "newpass");
    EXPECT_TRUE(user.empty());

    const std::string withUser = R"({"current":"admin","password":"newpass","user":"tank"})";
    EXPECT_EQ(DecodePasswordBody(withUser.c_str(), withUser.size(), current, user, password), ErrorCode::None);
    EXPECT_EQ(user, "tank");

    const std::string missing = R"({"password":"newpass"})";
    EXPECT_EQ(DecodePasswordBody(missing.c_str(), missing.size(), current, user, password), ErrorCode::BadRequest);
}

TEST(RestCodecLoginTest, TheAnswersCarryTheTokenAndTheSession)
{
    const auto login = Parse(EncodeLogin("abc", "admin", true));
    EXPECT_TRUE(login["ok"].as<bool>());
    EXPECT_STREQ(login["token"], "abc");
    EXPECT_TRUE(login["isDefault"].as<bool>());

    const auto session = Parse(EncodeSession(true, "admin", false));
    EXPECT_TRUE(session["authenticated"].as<bool>());
    EXPECT_FALSE(session["isDefault"].as<bool>());

    const auto none = Parse(EncodeSession(false, "", false));
    EXPECT_FALSE(none["authenticated"].as<bool>());
    EXPECT_FALSE(none.containsKey("user"));                  // nothing about the account for someone not logged in
}

TEST(RestCodecLoginTest, TheNewErrorsMapToTheRightHttpStatus)
{
    EXPECT_EQ(HttpStatus(ErrorCode::Unauthorized), 401);
    EXPECT_EQ(HttpStatus(ErrorCode::TooManyAttempts), 429);
    EXPECT_STREQ(ErrorCodeName(ErrorCode::Unauthorized), "UNAUTHORIZED");
    EXPECT_STREQ(ErrorCodeName(ErrorCode::TooManyAttempts), "TOO_MANY_ATTEMPTS");
}

TEST(RestCodecHostnameTest, ReadsAValidNameOrAnEmptyOne)
{
    std::string name = "old";
    const std::string valid = R"({"hostname":"garden-pump"})";
    ASSERT_EQ(DecodeHostnameBody(valid.c_str(), valid.size(), name), ErrorCode::None);
    EXPECT_EQ(name, "garden-pump");

    const std::string empty = R"({"hostname":""})";
    ASSERT_EQ(DecodeHostnameBody(empty.c_str(), empty.size(), name), ErrorCode::None);
    EXPECT_EQ(name, "");
}

TEST(RestCodecHostnameTest, RefusesAnythingElse)
{
    std::string name = "keep";
    auto decode = [&](const std::string& body) { return DecodeHostnameBody(body.c_str(), body.size(), name); };

    EXPECT_EQ(decode("not json"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"hostname":5})"), ErrorCode::BadRequest);
    EXPECT_EQ(decode("{}"), ErrorCode::BadRequest);
    EXPECT_EQ(decode(R"({"hostname":"a","other":1})"), ErrorCode::UnknownField);
    EXPECT_EQ(decode(R"({"hostname":"pump.local"})"), ErrorCode::InvalidValue);
    EXPECT_EQ(decode(R"({"hostname":"-pump"})"), ErrorCode::InvalidValue);
    EXPECT_EQ(decode(R"({"hostname":"bad name"})"), ErrorCode::InvalidValue);
    EXPECT_EQ(name, "keep");                                  // nothing was taken
}

TEST(RestCodecHostnameTest, TheInfoSaysTheDefaultAndTheNameAfterTheNextRestartOnlyWhenItDiffers)
{
    DeviceInfo info;
    info.hostname = "Pump";
    info.hostnameDefault = "Pump";
    info.hostnameNext = "Pump";
    auto doc = Parse(EncodeInfo(info));
    EXPECT_STREQ(doc["device"]["hostnameDefault"], "Pump");
    EXPECT_TRUE(doc["device"]["hostnameNext"].isNull());      // the same name: nothing is pending

    info.hostnameNext = "garden-pump";
    doc = Parse(EncodeInfo(info));
    EXPECT_STREQ(doc["device"]["hostnameNext"], "garden-pump");
}

TEST(RestCodecInfoTest, TheInfoSaysWhetherTheDeviceHasAnRgbLed)
{
    DeviceInfo info;
    EXPECT_FALSE(Parse(EncodeInfo(info))["features"]["led"].as<bool>());
    info.features.led = true;
    EXPECT_TRUE(Parse(EncodeInfo(info))["features"]["led"].as<bool>());
}

#include "../support/Main.h"
