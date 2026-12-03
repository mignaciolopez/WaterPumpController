#include "adapters/codec/CodecV1.h"

#include <ArduinoJson.h>

#include <cstring>

#include "adapters/codec/CodecCommon.h"

namespace CE::Adapters::CodecV1
{
    using namespace Core;

    namespace
    {
        std::string Serialize(const JsonDocument& doc)
        {
            // One allocation of exactly the size: a string that grows by pushing characters doubles its buffer, and the old
            // one is still held while the new one is made (std::bad_alloc on a device that has run for a while).
            std::string out;
            out.reserve(measureJson(doc));
            serializeJson(doc, out);
            return out;
        }

        DecodeResult Fail(const ErrorCode error, const int32_t id = Command::kNoId)
        {
            DecodeResult result;
            result.error = error;
            result.command.id = id;
            return result;
        }
    }

    DecodeResult DecodeCommand(const char* json, const size_t length)
    {
        if (json == nullptr || length == 0 || length > kMaxMessageBytes) return Fail(ErrorCode::BadRequest);

        JsonDocument doc;
        if (deserializeJson(doc, json, length) || !doc.is<JsonObject>()) return Fail(ErrorCode::BadRequest);

        const JsonVariantConst idVariant = doc["id"];
        if (!idVariant.is<int32_t>() || idVariant.as<int32_t>() < 0) return Fail(ErrorCode::BadRequest);
        const int32_t id = idVariant.as<int32_t>();

        if (!doc["cmd"].is<const char*>()) return Fail(ErrorCode::BadRequest, id);
        const char* name = doc["cmd"].as<const char*>();
        const JsonVariantConst data = doc["data"];

        DecodeResult result;
        result.command.id = id;

        if (std::strcmp(name, "pump.set") == 0)
        {
            const ErrorCode error = Codec::ReadPumpSet(data, result.command);
            if (error != ErrorCode::None) return Fail(error, id);
        }
        else if (std::strcmp(name, "state.get") == 0)
        {
            result.command.type = CommandType::StateGet;
        }
        else if (std::strcmp(name, "settings.get") == 0)
        {
            result.command.type = CommandType::SettingsGet;
        }
        else if (std::strcmp(name, "settings.set") == 0)
        {
            const ErrorCode error = Codec::ReadSettingsSet(data, result.command);
            if (error != ErrorCode::None) return Fail(error, id);
        }
        else
        {
            return Fail(ErrorCode::UnknownCommand, id);
        }

        return result;
    }

    std::string EncodeOk(const int32_t id)
    {
        JsonDocument doc;
        doc["id"] = id;
        doc["ok"] = true;
        return Serialize(doc);
    }

    std::string EncodeError(const int32_t id, const ErrorCode code)
    {
        JsonDocument doc;
        if (id == Command::kNoId) doc["id"] = nullptr;
        else doc["id"] = id;
        doc["ok"] = false;
        doc["err"] = ErrorCodeName(code);
        return Serialize(doc);
    }

    std::string EncodeStateResponse(const int32_t id, const PumpState* pump, const LevelState* level,
                                    const SensorRange& sensor, const WeatherSample* weather, const XkcState* xkc,
                                    const BatteryState* battery, const uint32_t settingsRev)
    {
        JsonDocument doc;
        doc["id"] = id;
        doc["ok"] = true;
        const JsonObject data = doc["data"].to<JsonObject>();
        if (pump != nullptr) Codec::FillPump(data["pump"].to<JsonObject>(), *pump);
        if (level != nullptr) Codec::FillLevel(data["level"].to<JsonObject>(), *level);
        if (sensor.IsKnown()) Codec::FillSensor(data["sensor"].to<JsonObject>(), sensor);
        if (weather != nullptr) Codec::FillWeather(data["weather"].to<JsonObject>(), *weather);
        if (xkc != nullptr) Codec::FillXkc(data["xkc"].to<JsonObject>(), *xkc);
        if (battery != nullptr) Codec::FillBattery(data["battery"].to<JsonObject>(), *battery);
        if (settingsRev != 0) data["settingsRev"] = settingsRev;
        return Serialize(doc);
    }

    std::string EncodeSettingsResponse(const int32_t id, const Settings& settings)
    {
        JsonDocument doc;
        doc["id"] = id;
        doc["ok"] = true;
        Codec::FillSettings(doc["data"].to<JsonObject>(), settings);
        return Serialize(doc);
    }

    std::string EncodePumpStateEvent(const PumpState& pump)
    {
        JsonDocument doc;
        doc["event"] = "pump.state";
        Codec::FillPump(doc["data"].to<JsonObject>(), pump);
        return Serialize(doc);
    }

    std::string EncodeTankLevelEvent(const LevelState& level)
    {
        JsonDocument doc;
        doc["event"] = "tank.level";
        Codec::FillLevel(doc["data"].to<JsonObject>(), level);
        return Serialize(doc);
    }

    std::string EncodeTankXkcEvent(const XkcState& xkc)
    {
        JsonDocument doc;
        doc["event"] = "tank.xkc";
        Codec::FillXkc(doc["data"].to<JsonObject>(), xkc);
        return Serialize(doc);
    }

    std::string EncodeTankWeatherEvent(const WeatherSample& weather)
    {
        JsonDocument doc;
        doc["event"] = "tank.weather";
        Codec::FillWeather(doc["data"].to<JsonObject>(), weather);
        return Serialize(doc);
    }

    std::string EncodeRemoteSettingsEvent(const RemoteSettingsView& view)
    {
        JsonDocument doc;
        doc["event"] = "remote.settings";
        Codec::FillRemoteSettings(doc["data"].to<JsonObject>(), view);
        return Serialize(doc);
    }

    std::string EncodeTankBatteryEvent(const BatteryState& battery)
    {
        JsonDocument doc;
        doc["event"] = "tank.battery";
        Codec::FillBattery(doc["data"].to<JsonObject>(), battery);
        return Serialize(doc);
    }

    std::string EncodeSettingsChangedEvent(const Settings& settings)
    {
        JsonDocument doc;
        doc["event"] = "settings.changed";
        Codec::FillSettings(doc["data"].to<JsonObject>(), settings);
        return Serialize(doc);
    }
}
