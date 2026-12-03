#include "adapters/codec/RemoteCodec.h"

#include <ArduinoJson.h>

#include <cstring>

#include "core/RemoteSettings.h"

namespace CE::Adapters::RemoteCodec
{
    using namespace CE::Core;

    namespace
    {
        // Whether the object has the key at all (a key whose value is null counts).
        bool HasKey(const JsonObjectConst object, const char* name)
        {
            for (const JsonPairConst pair : object)
                if (std::strcmp(pair.key().c_str(), name) == 0) return true;
            return false;
        }

        RemoteXkcState ReadXkc(const JsonObjectConst xkc, const char* name)
        {
            RemoteXkcState state;
            if (!HasKey(xkc, name)) return state;   // the node does not have this sensor
            state.approaching = xkc["approaching"][name] | false;
            state.leaving = xkc["leaving"][name] | false;

            state.present = true;
            const JsonVariantConst value = xkc[name];
            if (value.is<bool>())
            {
                state.known = true;
                state.detecting = value.as<bool>();
            }
            return state;                               // null: present, not confirmed
        }
    }

    bool DecodeNodeState(const char* body, const size_t length, RemoteSnapshot& snapshot)
    {
        JsonDocument doc;
        if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return false;

        RemoteSnapshot out;
        const JsonObjectConst root = doc.as<JsonObjectConst>();

        if (root["level"].is<JsonObjectConst>())
        {
            const JsonObjectConst level = root["level"];
            out.hasLevel = true;
            out.levelValid = level["cm"].is<float>();
            out.levelCm = out.levelValid ? level["cm"].as<float>() : 0.0f;
            out.distanceCm = level["distanceCm"].is<float>() ? level["distanceCm"].as<float>() : 0.0f;
        }

        if (root["sensor"].is<JsonObjectConst>())
        {
            const JsonObjectConst sensor = root["sensor"];
            if (sensor["minDistanceCm"].is<float>() && sensor["maxDistanceCm"].is<float>())
            {
                out.hasSensorRange = true;
                out.sensor = SensorRange{sensor["minDistanceCm"].as<float>(), sensor["maxDistanceCm"].as<float>()};
            }
        }

        out.settingsRev = root["settingsRev"].is<uint32_t>() ? root["settingsRev"].as<uint32_t>() : 0;

        if (root["weather"].is<JsonObjectConst>())
        {
            const JsonObjectConst weather = root["weather"];
            out.hasWeather = true;
            if (weather["temperatureC"].is<float>() && weather["humidity"].is<float>() && weather["heatIndexC"].is<float>())
                out.weather = MakeWeatherSample(weather["temperatureC"].as<float>(), weather["humidity"].as<float>(),
                                                weather["heatIndexC"].as<float>());
        }

        if (root["xkc"].is<JsonObjectConst>())
        {
            const JsonObjectConst xkc = root["xkc"];
            out.low = ReadXkc(xkc, "low");
            out.high = ReadXkc(xkc, "high");
        }

        snapshot = out;
        return true;
    }

    bool DecodeNodeSettings(const char* body, const size_t length, Settings& values)
    {
        JsonDocument doc;
        if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return false;

        Settings out = values;
        const JsonObjectConst root = doc.as<JsonObjectConst>();
        for (size_t i = 0; i < SettingFieldCount(); ++i)
        {
            const SettingField& field = SettingFieldAt(i);
            if (!IsSensorSetting(field.name)) continue;
            if (!root[field.name].is<int64_t>() || !AssignSetting(out, field.name, root[field.name].as<int64_t>())) return false;
        }

        values = out;
        return true;
    }
}
