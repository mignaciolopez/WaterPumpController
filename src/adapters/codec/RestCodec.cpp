#include "adapters/codec/RestCodec.h"

#include <ArduinoJson.h>

#include "adapters/codec/CodecCommon.h"

namespace CE::Adapters::RestCodec
{
    using namespace Core;

    namespace
    {
        std::string Serialize(const JsonDocument& doc)
        {
            std::string out;
            serializeJson(doc, out);
            return out;
        }

        bool ParseObject(const char* body, const size_t length, JsonDocument& doc)
        {
            if (body == nullptr || length == 0 || length > kMaxBodyBytes) return false;
            return !deserializeJson(doc, body, length) && doc.is<JsonObject>();
        }
    }

    ErrorCode DecodePumpBody(const char* body, const size_t length, Command& command)
    {
        JsonDocument doc;
        if (!ParseObject(body, length, doc)) return ErrorCode::BadRequest;
        return Codec::ReadPumpSet(doc, command);
    }

    ErrorCode DecodeSettingsBody(const char* body, const size_t length, Command& command)
    {
        JsonDocument doc;
        if (!ParseObject(body, length, doc)) return ErrorCode::BadRequest;
        return Codec::ReadSettingsSet(doc, command);
    }

    std::string EncodeState(const PumpState* pump, const LevelState* level, const SensorRange& sensor,
                            const WeatherSample* weather)
    {
        JsonDocument doc;
        if (pump != nullptr) Codec::FillPump(doc["pump"].to<JsonObject>(), *pump);
        if (level != nullptr) Codec::FillLevel(doc["level"].to<JsonObject>(), level->valid, level->cm);
        if (sensor.IsKnown()) Codec::FillSensor(doc["sensor"].to<JsonObject>(), sensor);
        if (weather != nullptr) Codec::FillWeather(doc["weather"].to<JsonObject>(), *weather);
        return Serialize(doc);
    }

    std::string EncodeSettings(const Settings& settings)
    {
        JsonDocument doc;
        Codec::FillSettings(doc.to<JsonObject>(), settings);
        return Serialize(doc);
    }

    std::string EncodeInfo(const DeviceInfo& info)
    {
        JsonDocument doc;

        const JsonObject firmware = doc["firmware"].to<JsonObject>();
        firmware["name"] = info.firmware.name;
        firmware["version"] = info.firmware.version;
        firmware["buildTime"] = info.firmware.buildTime;
        firmware["idfVersion"] = info.firmware.idfVersion;
        firmware["partition"] = info.firmware.partition;
        firmware["slotBytes"] = info.firmware.slotBytes;
        firmware["imageBytes"] = info.firmware.imageBytes;
        firmware["state"] = Codec::ImageStateName(info.firmware.state);

        const JsonObject features = doc["features"].to<JsonObject>();
        features["pump"] = info.features.pump;
        features["pumpSensors"] = info.features.pumpSensors;
        features["pumpAutomatic"] = info.features.pumpAutomatic;
        features["level"] = info.features.level;
        features["weather"] = info.features.weather;

        const JsonObject update = doc["update"].to<JsonObject>();
        update["last"] = Codec::UpdateResultName(info.update.last);
        update["reason"] = info.update.reason;
        if (info.update.testSecondsLeft >= 0) update["testSecondsLeft"] = info.update.testSecondsLeft;
        else update["testSecondsLeft"] = nullptr;

        const JsonObject device = doc["device"].to<JsonObject>();
        device["time"] = info.timeUnix;
        device["timeSynced"] = info.timeSynced;
        device["uptimeS"] = info.uptimeS;
        device["resetReason"] = info.resetReason;
        device["freeHeap"] = info.freeHeap;
        device["minFreeHeap"] = info.minFreeHeap;

        return Serialize(doc);
    }

    std::string EncodeWifi(const WifiStatus& status)
    {
        JsonDocument doc;
        doc["ssid"] = status.ssid;
        doc["connected"] = status.connected;
        if (status.connected)
        {
            doc["ip"] = status.ip;
            doc["rssiDbm"] = status.rssiDbm;
        }
        else
        {
            doc["ip"] = nullptr;
            doc["rssiDbm"] = nullptr;
        }
        doc["saved"] = status.saved;
        doc["trying"] = status.trying;
        doc["lastChange"] = status.lastChange;
        return Serialize(doc);
    }

    ErrorCode DecodeWifiBody(const char* body, const size_t length, WifiCredentials& credentials)
    {
        JsonDocument doc;
        if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return ErrorCode::BadRequest;

        const JsonObject object = doc.as<JsonObject>();
        for (const JsonPair pair : object)
        {
            const std::string key = pair.key().c_str();
            if (key != "ssid" && key != "password") return ErrorCode::UnknownField;
        }

        if (!object["ssid"].is<const char*>()) return ErrorCode::BadRequest;
        if (!object["password"].isNull() && !object["password"].is<const char*>()) return ErrorCode::BadRequest;

        WifiCredentials parsed;
        parsed.ssid = object["ssid"].as<const char*>();
        if (object["password"].is<const char*>()) parsed.password = object["password"].as<const char*>();

        if (CheckWifi(parsed) != WifiCheck::Ok) return ErrorCode::InvalidValue;

        credentials = parsed;
        return ErrorCode::None;
    }

    std::string EncodeLog(const std::vector<LogLine>& lines, const uint32_t next)
    {
        JsonDocument doc;
        doc["next"] = next;
        const JsonArray out = doc["lines"].to<JsonArray>();
        for (const LogLine& line : lines)
        {
            const JsonObject item = out.add<JsonObject>();
            item["seq"] = line.seq;
            item["ms"] = line.ms;
            switch (line.level)
            {
                case LogLevel::Debug: item["level"] = "debug"; break;
                case LogLevel::Info:  item["level"] = "info"; break;
                case LogLevel::Warn:  item["level"] = "warn"; break;
                case LogLevel::Error: item["level"] = "error"; break;
            }
            item["tag"] = line.tag;
            item["message"] = line.message;
        }
        return Serialize(doc);
    }

    std::string EncodeOk()
    {
        return R"({"ok":true})";
    }

    std::string EncodeError(const ErrorCode code)
    {
        JsonDocument doc;
        doc["ok"] = false;
        doc["err"] = ErrorCodeName(code);
        return Serialize(doc);
    }

    int HttpStatus(const ErrorCode code)
    {
        switch (code)
        {
            case ErrorCode::None:           return 200;
            case ErrorCode::BadRequest:     return 400;
            case ErrorCode::UnknownField:   return 400;
            case ErrorCode::InvalidValue:   return 422;
            case ErrorCode::UnknownCommand: return 404;
            case ErrorCode::PumpCooldown:   return 409;
            case ErrorCode::PumpTooSoon:    return 409;
            case ErrorCode::HighLevel:      return 409;
            case ErrorCode::PumpFault:      return 409;
            case ErrorCode::NotAvailable:   return 404;
            case ErrorCode::Internal:       return 500;
        }
        return 500;
    }
}
