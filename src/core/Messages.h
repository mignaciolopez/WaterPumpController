#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/PumpController.h"
#include "core/SensorRange.h"
#include "core/Settings.h"

namespace CE::Core
{
    /// Stable error codes shared by every interface (see docs/protocol.md).
    enum class ErrorCode : uint8_t
    {
        None,
        BadRequest,      // malformed message or wrong field types
        UnknownCommand,
        UnknownField,    // unknown setting name
        InvalidValue,    // out of range or violates a rule between settings
        PumpCooldown,
        PumpTooSoon,
        HighLevel,
        PumpFault,
        NotAvailable,    // this device does not have that feature (for example no pump)
        Unauthorized,    // not logged in (or a wrong user, password or session)
        TooManyAttempts, // too many wrong logins in a row: wait a minute
        Internal
    };

    /// Every error code that can be sent (all but None). Keep in step with the enum: test_openapi checks the names.
    inline constexpr ErrorCode kErrorCodes[] = {
        ErrorCode::BadRequest, ErrorCode::UnknownCommand, ErrorCode::UnknownField, ErrorCode::InvalidValue,
        ErrorCode::PumpCooldown, ErrorCode::PumpTooSoon, ErrorCode::HighLevel, ErrorCode::PumpFault,
        ErrorCode::NotAvailable, ErrorCode::Unauthorized, ErrorCode::TooManyAttempts, ErrorCode::Internal};

    /// Wire name of an error code, e.g. "PUMP_COOLDOWN". "" for None.
    const char* ErrorCodeName(ErrorCode code);

    ErrorCode ToErrorCode(PumpResult result);
    ErrorCode ToErrorCode(SettingResult result);

    /// The water level as clients see it: `valid` is false while the level is unknown.
    struct LevelState
    {
        bool valid = false;
        float cm = 0.0f;
        float heightCm = 0.0f;   // the height of the tank the level belongs to (0 = not known)
        float distanceCm = 0.0f; // what the sensor measured, from the sensor down to the water (0 = not known): shows a heightCm that does not fit it
        float maxCm = 0.0f;      // the highest level the sensor can show (0 = not known): 100 % of the tank, so a client can show a percentage
        // The tank's own levels, as set on the device that has the distance sensor (0 = not known). A pump board that takes the
        // level from a sensor node uses these, not its own: the levels belong to the tank the sensor looks into.
        float minCm = 0.0f;          // the pump starts at or below this level by day (level modes)
        float criticalCm = 0.0f;     // ... at night
        float stopPercent = 0.0f;    // the pump stops at or above this percent of the full tank
    };

    /// What one XKC level sensor says. `known` is false while its state is not confirmed (or, for a sensor on another
    /// device, while that device cannot be reached).
    struct XkcReading
    {
        bool known = false;
        bool detecting = false;   // only meaningful when `known`
        bool approaching = false; // it sees water, but the state is still "no water" until the confirmation time passes
        bool leaving = false;     // it no longer sees water, but the state is still "water" until the confirmation time passes
    };

    /// The XKC sensors as clients see them. An empty value means the device does not have that sensor.
    struct XkcState
    {
        std::optional<XkcReading> low;
        std::optional<XkcReading> high;

        bool operator==(const XkcState& other) const
        {
            const auto same = [](const std::optional<XkcReading>& a, const std::optional<XkcReading>& b) {
                if (a.has_value() != b.has_value()) return false;
                return !a.has_value() || (a->known == b->known && a->approaching == b->approaching && a->leaving == b->leaving && (!a->known || a->detecting == b->detecting));
            };
            return same(low, other.low) && same(high, other.high);
        }
    };

    enum class CommandType : uint8_t
    {
        PumpSet,      // turn the pump on or off
        StateGet,     // snapshot of pump and level
        SettingsGet,
        SettingsSet   // atomic update of one or more settings
    };

    struct SettingValue
    {
        static constexpr size_t kMaxNameLength = 32;

        char    name[kMaxNameLength] = {};
        int64_t value = 0;
    };

    /// A decoded request, independent of the wire format.
    struct Command
    {
        // Room for every setting plus some to grow (a client may send all of them back at once).
        // test_settings fails when the settings outgrow it.
        static constexpr size_t kMaxSettingValues = 32;
        static constexpr int32_t kNoId = -1;

        CommandType  type = CommandType::StateGet;
        int32_t      id = kNoId;     // chosen by the client; echoed in the response
        bool         on = false;     // PumpSet
        SettingValue values[kMaxSettingValues];  // SettingsSet
        size_t       valueCount = 0;
    };
}
