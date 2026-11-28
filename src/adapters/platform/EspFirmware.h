#pragma once

#include "core/DeviceInfo.h"

namespace CE::Adapters
{
    /// What the ESP32 knows about the firmware that is running: version, slot, and whether an over-the-air
    /// update is still being tested. Reads only; safe to call from any task.
    namespace EspFirmware
    {
        /// Text that appears in every image built from this project. An uploaded file without it is not our firmware.
        const char* Magic();

        /// Fills in the firmware part of the device info.
        Core::FirmwareInfo Read();

        /// Why the board last restarted, e.g. "poweron", "software", "panic".
        const char* ResetReason();

        /// Seconds since boot, free heap and the lowest free heap so far.
        void FillRuntime(Core::DeviceInfo& info);
    }
}
