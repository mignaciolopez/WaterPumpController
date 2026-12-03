#pragma once

#include <ArduinoJson.h>

#include "core/Battery.h"
#include "core/DeviceInfo.h"
#include "core/Messages.h"
#include "core/PumpController.h"
#include "core/RemoteSettings.h"
#include "core/Settings.h"
#include "core/ports/IWeatherSensor.h"

/// JSON shapes shared by every interface (WebSocket v1, REST): what a pump state, a level and the
/// settings look like, and how command data is read. One place, so the interfaces cannot drift apart.
namespace CE::Adapters::Codec
{
    /// Wire names of the pump mode and fault ("idle", "running", ... / "none", "noTime", ...).
    const char* ModeName(Core::PumpMode mode);
    const char* FaultName(Core::PumpFault fault);

    /// Wire names of the firmware image state ("valid", "testing") and of the last update result
    /// ("none", "succeeded", "rolledBack").
    const char* ImageStateName(Core::ImageState state);
    const char* UpdateResultName(Core::UpdateResult result);

    void FillPump(JsonObject out, const Core::PumpState& pump);

    /// `cm` is null when the level is unknown. 0.1 cm resolution.
    /// `heightCm` > 0 adds the tank height to the level, so a client can show a percentage.
    void FillLevel(JsonObject out, const Core::LevelState& level);

    /// {"low": true|false|null, "high": ...}: only the sensors the device has; null while the state is not confirmed.
    void FillXkc(JsonObject out, const Core::XkcState& xkc);

    void FillSettings(JsonObject out, const Core::Settings& settings);

    /// What the distance sensor can measure: minDistanceCm and maxDistanceCm.
    void FillSensor(JsonObject out, const Core::SensorRange& range);

    /// Temperature, humidity and heat index (0.1 resolution); all three are null while there is no valid reading.
    void FillWeather(JsonObject out, const Core::WeatherSample& weather);

    /// The sensor node's settings as a pump board holds them: known, fresh, ageS (when fresh) and the sensor settings by name (when known).
    void FillRemoteSettings(JsonObject out, const Core::RemoteSettingsView& view);

    /// The battery: connected, volts (0.01 resolution), percent and status (unknown, none, ok, low, critical). Volts and percent
    /// are null while there is no reading (volts) or no battery (percent).
    void FillBattery(JsonObject out, const Core::BatteryState& battery);

    /// Reads {"on": <bool>} into a PumpSet command (type and `on`; the id is left alone).
    Core::ErrorCode ReadPumpSet(JsonVariantConst data, Core::Command& command);

    /// Reads {"<setting>": <integer>, ...} into a SettingsSet command (type and values).
    Core::ErrorCode ReadSettingsSet(JsonVariantConst data, Core::Command& command);
}
