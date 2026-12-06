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
            // One allocation of exactly the size: a string that grows by pushing characters doubles its buffer, and the old
            // one is still held while the new one is made (std::bad_alloc on a device that has run for a while).
            std::string out;
            out.reserve(measureJson(doc));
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

    ErrorCode DecodePumpClearBody(const char* body, const size_t length, Command& command)
    {
        JsonDocument doc;
        if (!ParseObject(body, length, doc)) return ErrorCode::BadRequest;
        if (!doc.as<JsonObject>().isNull() && doc.as<JsonObject>().size() != 0) return ErrorCode::UnknownField;

        command.type = CommandType::PumpClearFault;
        return ErrorCode::None;
    }

    ErrorCode DecodeSettingsBody(const char* body, const size_t length, Command& command)
    {
        JsonDocument doc;
        if (!ParseObject(body, length, doc)) return ErrorCode::BadRequest;
        return Codec::ReadSettingsSet(doc, command);
    }

    std::string EncodeState(const PumpState* pump, const LevelState* level, const SensorRange& sensor,
                            const WeatherSample* weather, const XkcState* xkc, const BatteryState* battery, const uint32_t settingsRev)
    {
        JsonDocument doc;
        if (pump != nullptr) Codec::FillPump(doc["pump"].to<JsonObject>(), *pump);
        if (level != nullptr) Codec::FillLevel(doc["level"].to<JsonObject>(), *level);
        if (sensor.IsKnown()) Codec::FillSensor(doc["sensor"].to<JsonObject>(), sensor);
        if (weather != nullptr) Codec::FillWeather(doc["weather"].to<JsonObject>(), *weather);
        if (xkc != nullptr) Codec::FillXkc(doc["xkc"].to<JsonObject>(), *xkc);
        if (battery != nullptr) Codec::FillBattery(doc["battery"].to<JsonObject>(), *battery);
        if (settingsRev != 0) doc["settingsRev"] = settingsRev;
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
        firmware["target"] = info.firmware.target;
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
        features["xkc"] = info.features.xkc;
        features["xkcLocal"] = info.features.xkcLocal;
        features["levelLocal"] = info.features.levelLocal;
        features["weatherLocal"] = info.features.weatherLocal;
        features["remote"] = info.features.remote;
        features["battery"] = info.features.battery;
        features["led"] = info.features.led;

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
        if (!info.hostname.empty()) device["hostname"] = info.hostname;
        if (!info.hostnameDefault.empty()) device["hostnameDefault"] = info.hostnameDefault;
        if (!info.hostnameNext.empty() && info.hostnameNext != info.hostname) device["hostnameNext"] = info.hostnameNext;
        device["freeHeap"] = info.freeHeap;
        device["minFreeHeap"] = info.minFreeHeap;

        return Serialize(doc);
    }

    namespace
    {
        // The object {name: text, ...} with only the allowed names; the required ones must be text.
        ErrorCode ReadTexts(const char* body, const size_t length, const std::vector<std::pair<const char*, std::string*>>& fields,
                            const size_t required)
        {
            JsonDocument doc;
            if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return ErrorCode::BadRequest;

            const JsonObject object = doc.as<JsonObject>();
            for (const JsonPair pair : object)
            {
                bool known = false;
                for (const auto& field : fields) known = known || std::string(pair.key().c_str()) == field.first;
                if (!known) return ErrorCode::UnknownField;
            }

            for (size_t i = 0; i < fields.size(); ++i)
            {
                const JsonVariant value = object[fields[i].first];
                if (value.isNull() && i >= required) continue;
                if (!value.is<const char*>()) return ErrorCode::BadRequest;
                *fields[i].second = value.as<const char*>();
            }
            return ErrorCode::None;
        }
    }

    ErrorCode DecodeLoginBody(const char* body, const size_t length, std::string& user, std::string& password)
    {
        return ReadTexts(body, length, {{"user", &user}, {"password", &password}}, 2);
    }

    ErrorCode DecodePasswordBody(const char* body, const size_t length, std::string& current, std::string& user, std::string& password)
    {
        user.clear();
        return ReadTexts(body, length, {{"current", &current}, {"password", &password}, {"user", &user}}, 2);
    }

    std::string EncodeLogin(const std::string& token, const std::string& user, const bool isDefault)
    {
        JsonDocument doc;
        doc["ok"] = true;
        doc["token"] = token;
        doc["user"] = user;
        doc["isDefault"] = isDefault;
        return Serialize(doc);
    }

    std::string EncodeSession(const bool authenticated, const std::string& user, const bool isDefault)
    {
        JsonDocument doc;
        doc["authenticated"] = authenticated;
        if (authenticated)
        {
            doc["user"] = user;
            doc["isDefault"] = isDefault;
        }
        return Serialize(doc);
    }

    std::string EncodeRemoteSettings(const RemoteSettingsView& view)
    {
        JsonDocument doc;
        Codec::FillRemoteSettings(doc.to<JsonObject>(), view);
        return Serialize(doc);
    }

    std::string EncodeRemote(const RemoteStatus& status)
    {
        JsonDocument doc;
        doc["address"] = status.address;
        doc["linked"] = status.linked;
        doc["everLinked"] = status.everLinked;
        if (status.everLinked) doc["lastContactS"] = status.lastContactS;
        else doc["lastContactS"] = nullptr;
        doc["timeoutS"] = status.timeoutS;
        if (status.error.empty()) doc["error"] = nullptr;
        else doc["error"] = status.error;
        return Serialize(doc);
    }

    ErrorCode DecodeRemoteBody(const char* body, const size_t length, std::string& address)
    {
        JsonDocument doc;
        if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return ErrorCode::BadRequest;

        const JsonObject object = doc.as<JsonObject>();
        for (const JsonPair pair : object)
            if (std::string(pair.key().c_str()) != "address") return ErrorCode::UnknownField;

        if (!object["address"].is<const char*>()) return ErrorCode::BadRequest;

        const std::string parsed = object["address"].as<const char*>();
        if (!IsValidRemoteAddress(parsed)) return ErrorCode::InvalidValue;

        address = parsed;
        return ErrorCode::None;
    }

    ErrorCode DecodeHostnameBody(const char* body, const size_t length, std::string& hostname)
    {
        JsonDocument doc;
        if (deserializeJson(doc, body, length) || !doc.is<JsonObject>()) return ErrorCode::BadRequest;

        const JsonObject object = doc.as<JsonObject>();
        for (const JsonPair pair : object)
            if (std::string(pair.key().c_str()) != "hostname") return ErrorCode::UnknownField;

        if (!object["hostname"].is<const char*>()) return ErrorCode::BadRequest;

        const std::string parsed = object["hostname"].as<const char*>();
        if (!parsed.empty() && !IsValidHostname(parsed)) return ErrorCode::InvalidValue;

        hostname = parsed;
        return ErrorCode::None;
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
        if (status.gateway.empty()) doc["gateway"] = nullptr;
        else doc["gateway"] = status.gateway;
        if (status.latencyMs >= 0) doc["latencyMs"] = status.latencyMs;
        else doc["latencyMs"] = nullptr;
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
            if (line.epochS > 0) item["time"] = line.epochS;   // the clock was set when it was written; left out before
            switch (line.level)
            {
                case LogLevel::Debug: item["level"] = "debug"; break;
                case LogLevel::Info:  item["level"] = "info"; break;
                case LogLevel::Warn:  item["level"] = "warn"; break;
                case LogLevel::Error: item["level"] = "error"; break;
            }
            item["tag"] = line.tag;
            item["message"] = line.message;
            if (line.system) item["system"] = true;   // from a library or the ESP-IDF; left out for this firmware's own lines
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
            case ErrorCode::Unauthorized:   return 401;
            case ErrorCode::TooManyAttempts: return 429;
            case ErrorCode::Internal:       return 500;
        }
        return 500;
    }
}
