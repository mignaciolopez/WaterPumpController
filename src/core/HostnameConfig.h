#pragma once

#include <string>

#include "core/ports/IStore.h"

namespace CE::Core
{
    /// The name the owner chose for this device on the network (without ".local"), kept in flash. Empty = none chosen: the profile's name
    /// is used. A new name takes effect at the next restart (the name is announced when WiFi starts).
    std::string LoadHostname(const IStore& store);

    /// Saves it. `name` must be empty (go back to the profile's name) or a valid hostname (IsValidHostname). False if it is not, or it
    /// could not be saved.
    [[nodiscard]] bool SaveHostname(IStore& store, const std::string& name);
}
