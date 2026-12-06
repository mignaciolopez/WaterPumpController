#pragma once

#include <cstddef>
#include <string>

#include <vector>

#include "core/DeviceInfo.h"
#include "core/LogBuffer.h"
#include "core/RemoteConfig.h"
#include "core/WifiConfig.h"
#include "core/Messages.h"
#include "core/Battery.h"
#include "core/RemoteSettings.h"
#include "core/ports/IWeatherSensor.h"

/// JSON bodies and status codes of the REST interface (see docs/rest-api.md).
/// Unlike the WebSocket protocol, REST has no id/ok envelope: the HTTP status says whether it worked.
namespace CE::Adapters::RestCodec
{
    /// Larger request bodies are rejected.
    constexpr size_t kMaxBodyBytes = 1024;

    /// Body of POST /api/v1/pump: {"on":true}
    /// {"ssid":"...","password":"..."}; password may be left out for an open network.
    Core::ErrorCode DecodeWifiBody(const char* body, size_t length, Core::WifiCredentials& credentials);

    Core::ErrorCode DecodePumpBody(const char* body, size_t length, Core::Command& command);

    /// The body of POST /api/v1/pump/clear must be an empty object: it makes a PumpClearFault command.
    Core::ErrorCode DecodePumpClearBody(const char* body, size_t length, Core::Command& command);

    /// Body of PUT /api/v1/settings: {"minLevelCm":90,...}
    Core::ErrorCode DecodeSettingsBody(const char* body, size_t length, Core::Command& command);

    /// Each of `pump`, `level` and `weather` is left out when it is null (the device does not have it).
    std::string EncodeState(const Core::PumpState* pump, const Core::LevelState* level,
                            const Core::SensorRange& sensor = {}, const Core::WeatherSample* weather = nullptr,
                            const Core::XkcState* xkc = nullptr, const Core::BatteryState* battery = nullptr, uint32_t settingsRev = 0);
    std::string EncodeSettings(const Core::Settings& settings);

    /// GET /api/v1/remote/settings: the sensor node's settings as this device holds them.
    std::string EncodeRemoteSettings(const Core::RemoteSettingsView& view);

    /// The firmware and the device: version, slot, update state, uptime, memory.
    std::string EncodeInfo(const Core::DeviceInfo& info);

    /// {"address":"192.168.100.50"}: the sensor node to take sensor data from (empty = none).
    Core::ErrorCode DecodeRemoteBody(const char* body, size_t length, std::string& address);

    /// Reads {"hostname": "..."}: a valid hostname (letters, digits, hyphens), or empty for the default.
    Core::ErrorCode DecodeHostnameBody(const char* body, size_t length, std::string& hostname);

    /// The link to the sensor node.
    std::string EncodeRemote(const Core::RemoteStatus& status);

    /// The WiFi connection (never includes the password).
    std::string EncodeWifi(const Core::WifiStatus& status);

    /// Log lines; `next` is the number to ask for as `after` to get only newer lines.
    std::string EncodeLog(const std::vector<Core::LogLine>& lines, uint32_t next);
    std::string EncodeOk();                            // {"ok":true}

    /// POST /api/v1/login {"user":..,"password":..}
    Core::ErrorCode DecodeLoginBody(const char* body, size_t length, std::string& user, std::string& password);
    /// POST /api/v1/password {"current":..,"password":..,"user":..}  (`user` is left empty when absent: it stays)
    Core::ErrorCode DecodePasswordBody(const char* body, size_t length, std::string& current, std::string& user, std::string& password);
    std::string EncodeLogin(const std::string& token, const std::string& user, bool isDefault);
    std::string EncodeSession(bool authenticated, const std::string& user, bool isDefault);
    std::string EncodeError(Core::ErrorCode code);     // {"ok":false,"err":"PUMP_COOLDOWN"}

    /// 200 for success, 4xx for refused requests, 500 for internal errors.
    int HttpStatus(Core::ErrorCode code);
}
