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

        /// The running image passed its tests: keep it (cancels the rollback).
        void MarkValid();

        /// The running image failed its tests: go back to the previous firmware now. Does not return.
        void RollBack();

        /// True when the bootloader went back to the previous firmware because the last update was never confirmed.
        bool PreviousUpdateWasAbandoned();

        /// Seconds since boot, free heap and the lowest free heap so far.
        void FillRuntime(Core::DeviceInfo& info);
    }
}
