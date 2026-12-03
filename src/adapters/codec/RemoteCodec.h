#pragma once

#include <cstddef>

#include "core/RemoteSensors.h"
#include "core/Settings.h"

namespace CE::Adapters::RemoteCodec
{
    /// Reads the answer of GET /api/v1/state of a sensor node: which of the level, the weather and the XKC sensors it has,
    /// and what they say. A block that is missing means the node does not have that sensor. False when the text is not a
    /// state at all.
    bool DecodeNodeState(const char* body, size_t length, Core::RemoteSnapshot& snapshot);

    /// Reads the answer of GET /api/v1/settings of a sensor node: the sensor settings (Core::IsSensorSetting), all of them, each in its
    /// range. False when the text is not a settings object or one of them is missing or out of range; `values` is then unchanged.
    bool DecodeNodeSettings(const char* body, size_t length, Core::Settings& values);
}
