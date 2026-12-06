#include <gtest/gtest.h>

#include <ArduinoJson.h>

#include <cstdlib>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>

#include "adapters/codec/CodecCommon.h"
#include "adapters/codec/OpenApi.h"
#include "core/Messages.h"
#include "core/Settings.h"

using namespace CE;
using namespace CE::Core;
using namespace CE::Adapters;

namespace
{
    JsonDocument Document()
    {
        JsonDocument doc;
        const std::string json = OpenApi::BuildDocument();
        EXPECT_FALSE(deserializeJson(doc, json)) << "the document is not valid JSON";
        return doc;
    }

    JsonObjectConst Schema(const JsonDocument& doc, const char* name)
    {
        return doc["components"]["schemas"][name].as<JsonObjectConst>();
    }

    std::set<std::string> Strings(const JsonArrayConst array)
    {
        std::set<std::string> out;
        for (const JsonVariantConst v : array) out.insert(v.as<const char*>());
        return out;
    }

    // Looks a "#/a/b/c" reference up in the document.
    JsonVariantConst Resolve(const JsonDocument& doc, const std::string& ref)
    {
        if (ref.rfind("#/", 0) != 0) return JsonVariantConst();

        JsonVariantConst node = doc.as<JsonVariantConst>();
        std::stringstream parts(ref.substr(2));
        std::string part;
        while (std::getline(parts, part, '/')) node = node[part.c_str()];
        return node;
    }

    // Visits every value under `node`.
    void Walk(const JsonVariantConst node, const std::function<void(const char* key, JsonVariantConst value)>& visit,
              const char* key = "")
    {
        visit(key, node);
        if (node.is<JsonObjectConst>())
            for (const JsonPairConst pair : node.as<JsonObjectConst>()) Walk(pair.value(), visit, pair.key().c_str());
        else if (node.is<JsonArrayConst>())
            for (const JsonVariantConst item : node.as<JsonArrayConst>()) Walk(item, visit, key);
    }

    // The committed copy: docs/openapi.json. The test may run from a different folder than the project root.
    std::string CommittedPath()
    {
        for (const char* candidate : {"docs/openapi.json", "../docs/openapi.json", "../../docs/openapi.json",
                                      "../../../docs/openapi.json", "../../../../docs/openapi.json"})
        {
            if (std::ifstream(candidate).good()) return candidate;
        }
        return "docs/openapi.json";
    }
}

TEST(OpenApiDocumentTest, IsAnOpenApi303DocumentWithTheBasics)
{
    const auto doc = Document();

    EXPECT_STREQ(doc["openapi"], "3.0.3");
    EXPECT_STREQ(doc["info"]["title"], "WaterPumpController REST API");
    EXPECT_STREQ(doc["info"]["version"], OpenApi::kApiVersion);
    EXPECT_STREQ(doc["servers"][0]["url"], "/api/v1");   // relative: the client resolves it against the document's URL
}

TEST(OpenApiDocumentTest, DescribesExactlyTheEndpointsTheDeviceServes)
{
    const auto doc = Document();

    std::set<std::string> operations;
    for (const JsonPairConst path : doc["paths"].as<JsonObjectConst>())
        for (const JsonPairConst method : path.value().as<JsonObjectConst>())
            operations.insert(std::string(method.key().c_str()) + " " + path.key().c_str());

    const std::set<std::string> expected = {"get /state", "get /settings", "put /settings", "post /pump", "post /pump/clear", "post /login", "post /logout", "get /session", "post /password",
                                            "get /openapi.json", "get /info", "get /log", "post /firmware", "get /wifi", "put /wifi", "get /remote", "put /remote", "put /hostname", "get /remote/settings", "post /restart"};
    EXPECT_EQ(operations, expected);
}

TEST(OpenApiDocumentTest, ThePathMatchesWhereTheRouteIsRegistered)
{
    EXPECT_STREQ(OpenApi::kPath, "/api/v1/openapi.json");
}

TEST(OpenApiDocumentTest, EveryOperationHasAUniqueIdAndEveryResponseADescription)
{
    const auto doc = Document();
    std::set<std::string> ids;

    for (const JsonPairConst path : doc["paths"].as<JsonObjectConst>())
    {
        for (const JsonPairConst method : path.value().as<JsonObjectConst>())
        {
            const JsonObjectConst operation = method.value().as<JsonObjectConst>();
            const std::string id = operation["operationId"] | "";
            EXPECT_FALSE(id.empty()) << path.key().c_str();
            EXPECT_TRUE(ids.insert(id).second) << "duplicate operationId " << id;
            EXPECT_FALSE(operation["responses"].isNull()) << id;

            for (const JsonPairConst response : operation["responses"].as<JsonObjectConst>())
                EXPECT_FALSE(response.value()["description"].isNull()) << id << " " << response.key().c_str();
        }
    }
}

TEST(OpenApiDocumentTest, EveryReferenceResolves)
{
    const auto doc = Document();
    int refs = 0;

    Walk(doc.as<JsonVariantConst>(), [&](const char* key, const JsonVariantConst value) {
        if (std::string(key) != "$ref" || !value.is<const char*>()) return;
        ++refs;
        EXPECT_FALSE(Resolve(doc, value.as<const char*>()).isNull()) << "dangling reference " << value.as<const char*>();
    });

    EXPECT_GT(refs, 5);   // the check really looked at something
}

TEST(OpenApiDocumentTest, TheSettingsSchemaIsBuiltFromTheFirmwareTable)
{
    const auto doc = Document();
    const Settings defaults;
    const JsonObjectConst settings = Schema(doc, "Settings");
    const JsonObjectConst update = Schema(doc, "SettingsUpdate");

    ASSERT_EQ(settings["properties"].size(), SettingFieldCount());
    ASSERT_EQ(update["properties"].size(), SettingFieldCount());
    EXPECT_EQ(settings["required"].size(), SettingFieldCount());

    for (size_t i = 0; i < SettingFieldCount(); ++i)
    {
        const SettingField& field = SettingFieldAt(i);
        for (const JsonObjectConst schema : {settings, update})
        {
            const JsonObjectConst p = schema["properties"][field.name].as<JsonObjectConst>();
            ASSERT_FALSE(p.isNull()) << field.name;
            EXPECT_STREQ(p["type"], "integer") << field.name;
            EXPECT_EQ(p["minimum"].as<int>(), field.min) << field.name;
            EXPECT_EQ(p["maximum"].as<int>(), field.max) << field.name;
            EXPECT_EQ(p["default"].as<int>(), defaults.*(field.member)) << field.name;
        }
        // The meaning is said once (in Settings, which the page reads); the update takes the same names.
        EXPECT_GT(std::string(settings["properties"][field.name]["description"] | "").size(), 10u) << field.name;
    }
}

TEST(OpenApiDocumentTest, AnUpdateNeedsAtLeastOneKnownSettingAndNothingElse)
{
    const auto doc = Document();   // keep it alive: Schema() points into it
    const JsonObjectConst update = Schema(doc, "SettingsUpdate");

    EXPECT_EQ(update["minProperties"].as<int>(), 1);
    EXPECT_FALSE(update["additionalProperties"].as<bool>());
    EXPECT_TRUE(update["required"].isNull());   // every setting is optional in an update
}

TEST(OpenApiDocumentTest, TheErrorCodesAreTheOnesTheDeviceSends)
{
    const auto doc = Document();
    std::set<std::string> expected;
    for (const ErrorCode code : kErrorCodes) expected.insert(ErrorCodeName(code));

    EXPECT_EQ(Strings(Schema(doc, "Error")["properties"]["err"]["enum"]), expected);
    EXPECT_EQ(expected.size(), 12u);
}

TEST(OpenApiDocumentTest, ThePumpModesAndFaultsAreTheOnesTheDeviceSends)
{
    const auto doc = Document();
    const JsonObjectConst pump = Schema(doc, "PumpState");

    EXPECT_EQ(Strings(pump["properties"]["mode"]["enum"]), (std::set<std::string>{"idle", "running", "cooldown", "fault"}));
    EXPECT_EQ(Strings(pump["properties"]["fault"]["enum"]), (std::set<std::string>{"none", "noTime", "sensorInconsistent", "noLevel", "pumpDry"}));
    EXPECT_EQ(Strings(pump["required"]),
              (std::set<std::string>{"mode", "on", "cooldown", "fault", "onAt", "offAt", "cooldownAt"}));
}

TEST(OpenApiDocumentTest, TheStateSchemaMakesSensorAndWeatherOptionalAndTheLevelNullable)
{
    const auto doc = Document();
    const JsonObjectConst state = Schema(doc, "State");

    EXPECT_TRUE(state["required"].isNull());   // every block is there only when the device has the feature
    EXPECT_FALSE(state["properties"]["sensor"].isNull());
    EXPECT_FALSE(state["properties"]["weather"].isNull());
    EXPECT_TRUE(Schema(doc, "Level")["properties"]["cm"]["nullable"].as<bool>());
}

TEST(OpenApiDocumentTest, TheWriteEndpointsListTheStatusCodesTheyReallyUse)
{
    const auto doc = Document();

    const auto codes = [&](const char* path, const char* method) {
        std::set<std::string> out;
        for (const JsonPairConst r : doc["paths"][path][method]["responses"].as<JsonObjectConst>()) out.insert(r.key().c_str());
        return out;
    };

    EXPECT_EQ(codes("/pump", "post"), (std::set<std::string>{"200", "400", "404", "409", "415", "500"}));
    EXPECT_EQ(codes("/settings", "put"), (std::set<std::string>{"200", "400", "401", "415", "422", "500"}));
    EXPECT_EQ(codes("/state", "get"), (std::set<std::string>{"200"}));
}

TEST(OpenApiDocumentTest, TheInfoSchemaListsTheStatesTheDeviceReports)
{
    const auto doc = Document();
    const JsonObjectConst info = Schema(doc, "Info");

    EXPECT_EQ(Strings(info["required"]), (std::set<std::string>{"firmware", "features", "update", "device"}));
    EXPECT_EQ(Strings(info["properties"]["firmware"]["properties"]["state"]["enum"]),
              (std::set<std::string>{"valid", "testing", "unknown"}));
    EXPECT_EQ(Strings(info["properties"]["update"]["properties"]["last"]["enum"]),
              (std::set<std::string>{"none", "succeeded", "rolledBack"}));
    EXPECT_TRUE(info["properties"]["update"]["properties"]["testSecondsLeft"]["nullable"].as<bool>());
}

TEST(OpenApiDocumentTest, StaysSmallEnoughToServeFromTheDevice)
{
    const std::string json = OpenApi::BuildDocument();

    // The device does not build this document any more (it serves the compressed file embedded in the firmware, about a fifth of this size);
    // the limit keeps the generator, which the tests still run, from growing without notice.
    EXPECT_LT(json.size(), 48u * 1024u) << json.size() << " bytes";
    // Built in one allocation of its own size: a string grown character by character doubles (32 KB, then 64 KB), which
    // failed at start-up on the device once this document passed 32 KB.
    EXPECT_LE(json.capacity(), json.size() + 64u) << "capacity " << json.capacity() << " for " << json.size() << " bytes";
}

TEST(OpenApiDocumentTest, TheCommittedCopyInDocsIsUpToDate)
{
    // docs/openapi.json lets a client generate code at build time without a device. When the firmware's
    // description changes, regenerate it with:  OPENAPI_UPDATE=1 pio test -e native -f test_openapi
    const std::string generated = OpenApi::BuildDocument();
    const std::string path = CommittedPath();

    if (std::getenv("OPENAPI_UPDATE") != nullptr)
    {
        JsonDocument doc;
        ASSERT_FALSE(deserializeJson(doc, generated));
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.good()) << "cannot write " << path;
        serializeJsonPretty(doc, out);
        out << '\n';
        return;
    }

    std::ifstream in(path, std::ios::binary);
    ASSERT_TRUE(in.good()) << "docs/openapi.json is missing: run OPENAPI_UPDATE=1 pio test -e native -f test_openapi";
    std::stringstream text;
    text << in.rdbuf();

    JsonDocument committed, fresh;
    ASSERT_FALSE(deserializeJson(committed, text.str())) << "docs/openapi.json is not valid JSON";
    ASSERT_FALSE(deserializeJson(fresh, generated));

    std::string a, b;
    serializeJson(committed, a);
    serializeJson(fresh, b);
    EXPECT_EQ(a, b) << "docs/openapi.json is out of date: run OPENAPI_UPDATE=1 pio test -e native -f test_openapi";
}

#include "../support/Main.h"
