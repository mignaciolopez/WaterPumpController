#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/Messages.h"
#include "core/Battery.h"
#include "core/RemoteSettings.h"
#include "core/ports/IWeatherSensor.h"

/// Protocol v1 (WebSocket path /ws/v1). See docs/protocol.md.
/// The version is part of the endpoint, so messages carry no version field.
namespace CE::Adapters::CodecV1
{
    /// Larger messages are rejected as BAD_REQUEST.
    constexpr size_t kMaxMessageBytes = 1024;

    struct DecodeResult
    {
        Core::ErrorCode error = Core::ErrorCode::None;

        /// On success the full command. On failure only `id` may be set
        /// (Command::kNoId when the message had no usable id), so an error response can echo it.
        Core::Command command;
    };

    DecodeResult DecodeCommand(const char* json, size_t length);

    // Responses (one per command)
    std::string EncodeOk(int32_t id);
    std::string EncodeError(int32_t id, Core::ErrorCode code);
    /// Each of `pump`, `level` and `weather` is left out of the answer when it is null (the device does not have it).
    std::string EncodeStateResponse(int32_t id, const Core::PumpState* pump, const Core::LevelState* level,
                                    const Core::SensorRange& sensor = {}, const Core::WeatherSample* weather = nullptr,
                                    const Core::XkcState* xkc = nullptr, const Core::BatteryState* battery = nullptr,
                                    uint32_t settingsRev = 0);
    std::string EncodeSettingsResponse(int32_t id, const Core::Settings& settings);

    // Events (pushed to clients)
    std::string EncodePumpStateEvent(const Core::PumpState& pump);
    std::string EncodeTankLevelEvent(const Core::LevelState& level);
    std::string EncodeTankXkcEvent(const Core::XkcState& xkc);
    std::string EncodeTankWeatherEvent(const Core::WeatherSample& weather);
    std::string EncodeTankBatteryEvent(const Core::BatteryState& battery);
    std::string EncodeRemoteSettingsEvent(const Core::RemoteSettingsView& view);
    std::string EncodeSettingsChangedEvent(const Core::Settings& settings);
}
