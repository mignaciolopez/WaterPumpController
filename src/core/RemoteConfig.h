#pragma once

#include <cstdint>
#include <string>

#include "core/ports/IStore.h"

namespace CE::Core
{
    /// The link to the sensor node, as the page shows it.
    struct RemoteStatus
    {
        std::string address;          // empty = no sensor node set
        bool linked = false;          // an answer arrived within the timeout
        bool everLinked = false;      // an answer has arrived at least once since the address was set
        uint32_t lastContactS = 0;    // seconds since the last answer (meaningful when everLinked)
        uint32_t timeoutS = 10;       // the setting remoteTimeoutS
        std::string error;            // why the last attempt failed ("" when it did not)
    };

    /// The address of the sensor node this device takes its sensor data from. Empty = none (the device uses only its own
    /// sensors). For now it is a fixed IPv4 address; a name and automatic discovery can come later.
    bool IsValidRemoteAddress(const std::string& address);

    /// Reads the saved address. False when none was saved (the address is then left empty).
    bool LoadRemoteAddress(const IStore& store, std::string& address);

    /// Saves and commits. False when it could not be written.
    bool SaveRemoteAddress(IStore& store, const std::string& address);
}
