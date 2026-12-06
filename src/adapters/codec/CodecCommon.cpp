#include "adapters/codec/CodecCommon.h"

#include <cmath>
#include <cstring>

namespace CE::Adapters::Codec
{
    using namespace Core;

    const char* ModeName(const PumpMode mode)
    {
        switch (mode)
        {
            case PumpMode::Idle:     return "idle";
            case PumpMode::Running:  return "running";
            case PumpMode::Cooldown: return "cooldown";
            case PumpMode::Fault:    return "fault";
        }
        return "idle";
    }

    const char* FaultName(const PumpFault fault)
    {
        switch (fault)
        {
            case PumpFault::None:               return "none";
            case PumpFault::NoTime:             return "noTime";
            case PumpFault::SensorInconsistent: return "sensorInconsistent";
            case PumpFault::NoLevel:            return "noLevel";
            case PumpFault::PumpDry:            return "pumpDry";
        }
        return "none";
    }

    const char* ImageStateName(const ImageState state)
    {
        switch (state)
        {
            case ImageState::Valid:   return "valid";
            case ImageState::Testing: return "testing";
            case ImageState::Unknown: return "unknown";
        }
        return "unknown";
    }

    const char* UpdateResultName(const UpdateResult result)
    {
        switch (result)
        {
            case UpdateResult::None:       return "none";
            case UpdateResult::Succeeded:  return "succeeded";
            case UpdateResult::RolledBack: return "rolledBack";
        }
        return "none";
    }

    void FillPump(const JsonObject out, const PumpState& pump)
    {
        out["mode"] = ModeName(PumpModeOf(pump));
        out["on"] = pump.isOn;
        out["cooldown"] = pump.isOnCooldown;
        out["fault"] = FaultName(pump.fault);
        out["onAt"] = pump.timeStampOn;
        out["offAt"] = pump.timeStampOff;
        out["cooldownAt"] = pump.timeStampCooldown;
        out["restS"] = pump.cooldownS;
        out["lastRunS"] = pump.lastRunS;
        out["lastRestS"] = pump.lastRestS;
    }

    void FillLevel(const JsonObject out, const LevelState& level)
    {
        const auto tenth = [](const float value) { return std::round(value * 10.0f) / 10.0f; };

        if (level.valid) out["cm"] = tenth(level.cm);
        else out["cm"] = nullptr;
        if (level.valid && level.distanceCm > 0.0f) out["distanceCm"] = tenth(level.distanceCm);
    }

    void FillXkc(const JsonObject out, const XkcState& xkc)
    {
        const auto put = [out](const char* name, const std::optional<XkcReading>& reading) {
            if (!reading.has_value()) return;
            if (reading->known) out[name] = reading->detecting;
            else out[name] = nullptr;
        };
        put("low", xkc.low);
        put("high", xkc.high);

        // Which of them see water that is not confirmed yet (only the sensors that exist).
        if (xkc.low || xkc.high)
        {
            const JsonObject approaching = out["approaching"].to<JsonObject>();
            if (xkc.low) approaching["low"] = xkc.low->approaching;
            if (xkc.high) approaching["high"] = xkc.high->approaching;

            // And which no longer see water that is still confirmed.
            const JsonObject leaving = out["leaving"].to<JsonObject>();
            if (xkc.low) leaving["low"] = xkc.low->leaving;
            if (xkc.high) leaving["high"] = xkc.high->leaving;
        }
    }

    void FillSettings(const JsonObject out, const Settings& settings)
    {
        for (size_t i = 0; i < SettingFieldCount(); ++i)
        {
            const SettingField& field = SettingFieldAt(i);
            out[field.name] = settings.*(field.member);
        }
    }

    void FillSensor(const JsonObject out, const SensorRange& range)
    {
        out["minDistanceCm"] = range.minDistanceCm;
        out["maxDistanceCm"] = range.maxDistanceCm;
    }

    void FillWeather(const JsonObject out, const WeatherSample& weather)
    {
        if (!weather.valid)
        {
            out["temperatureC"] = nullptr;
            out["humidity"] = nullptr;
            out["heatIndexC"] = nullptr;
            return;
        }

        out["temperatureC"] = std::round(weather.temperatureC * 10.0f) / 10.0f;
        out["humidity"] = std::round(weather.humidity * 10.0f) / 10.0f;
        out["heatIndexC"] = std::round(weather.heatIndexC * 10.0f) / 10.0f;
    }

    void FillRemoteSettings(const JsonObject out, const RemoteSettingsView& view)
    {
        out["known"] = view.known;
        out["fresh"] = view.fresh;
        if (view.fresh) out["ageS"] = view.ageS;
        if (!view.known) return;

        const JsonObject settings = out["settings"].to<JsonObject>();
        for (size_t i = 0; i < SettingFieldCount(); ++i)
        {
            const SettingField& field = SettingFieldAt(i);
            if (IsSensorSetting(field.name)) settings[field.name] = view.values.*(field.member);
        }
    }

    void FillBattery(const JsonObject out, const BatteryState& battery)
    {
        out["connected"] = battery.connected;
        if (battery.known) out["volts"] = std::round(static_cast<float>(battery.mv) / 10.0f) / 100.0f;
        else out["volts"] = nullptr;
        if (battery.known && battery.connected) out["percent"] = battery.percent;
        else out["percent"] = nullptr;
        out["status"] = BatteryStatusName(battery.status);
    }

    ErrorCode ReadPumpSet(const JsonVariantConst data, Command& command)
    {
        if (!data["on"].is<bool>()) return ErrorCode::BadRequest;

        command.type = CommandType::PumpSet;
        command.on = data["on"].as<bool>();
        return ErrorCode::None;
    }

    ErrorCode ReadSettingsSet(const JsonVariantConst data, Command& command)
    {
        if (!data.is<JsonObjectConst>()) return ErrorCode::BadRequest;

        command.type = CommandType::SettingsSet;
        command.valueCount = 0;

        for (const JsonPairConst pair : data.as<JsonObjectConst>())
        {
            if (command.valueCount >= Command::kMaxSettingValues) return ErrorCode::BadRequest;

            const char* name = pair.key().c_str();
            if (std::strlen(name) >= SettingValue::kMaxNameLength) return ErrorCode::UnknownField;
            if (!pair.value().is<long long>()) return ErrorCode::InvalidValue;

            SettingValue& value = command.values[command.valueCount++];
            std::strcpy(value.name, name);
            value.value = pair.value().as<long long>();
        }

        return command.valueCount == 0 ? ErrorCode::BadRequest : ErrorCode::None;
    }
}
