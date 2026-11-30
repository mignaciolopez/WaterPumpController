#include "adapters/platform/EspFirmware.h"

#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_system.h>

#if __has_include("build_info.h")
#include "build_info.h"
#endif

#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "unknown"
#endif
#ifndef FIRMWARE_BUILD_TIME
#define FIRMWARE_BUILD_TIME "unknown"
#endif
#ifndef FIRMWARE_TARGET
#define FIRMWARE_TARGET "unknown"
#endif

namespace CE::Adapters::EspFirmware
{
    namespace
    {
        // Stays in the binary: the update check looks for this text in an uploaded image.
        __attribute__((used)) const char kMagic[] = "WaterPumpController-firmware-image-v1";

        // Read by the web page from the file the user chooses, before it is uploaded: version, build time and what it is
        // built for, separated by "|". Nothing on the device reads it.
        __attribute__((used)) const char kVersionMarker[] = "WPC-VERSION:" FIRMWARE_VERSION "|" FIRMWARE_BUILD_TIME "|" FIRMWARE_TARGET;
    }

    const char* Magic()
    {
        return kMagic;
    }

    Core::FirmwareInfo Read()
    {
        // Referenced (volatile, so it cannot be optimized away) to keep the version marker in the image: the linker drops
        // data nothing refers to.
        static const char* volatile keepMarker = kVersionMarker;
        (void)keepMarker;

        Core::FirmwareInfo info;
        info.name = "WaterPumpController";
        info.version = FIRMWARE_VERSION;
        info.buildTime = FIRMWARE_BUILD_TIME;
        info.target = FIRMWARE_TARGET;

        if (const esp_app_desc_t* description = esp_ota_get_app_description()) info.idfVersion = description->idf_ver;

        info.imageBytes = ESP.getSketchSize();

        if (const esp_partition_t* running = esp_ota_get_running_partition())
        {
            info.partition = running->label;
            info.slotBytes = running->size;

            esp_ota_img_states_t state;
            if (esp_ota_get_state_partition(running, &state) == ESP_OK)
                info.state = state == ESP_OTA_IMG_PENDING_VERIFY ? Core::ImageState::Testing : Core::ImageState::Valid;
            else
                info.state = Core::ImageState::Valid;   // not an update: flashed over USB
        }
        return info;
    }

    void MarkValid()
    {
        esp_ota_mark_app_valid_cancel_rollback();
    }

    void RollBack()
    {
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }

    bool PreviousUpdateWasAbandoned()
    {
        return esp_ota_get_last_invalid_partition() != nullptr;
    }

    const char* ResetReason()
    {
        switch (esp_reset_reason())
        {
            case ESP_RST_POWERON:   return "poweron";
            case ESP_RST_EXT:       return "external";
            case ESP_RST_SW:        return "software";
            case ESP_RST_PANIC:     return "panic";
            case ESP_RST_INT_WDT:   return "interruptWatchdog";
            case ESP_RST_TASK_WDT:  return "taskWatchdog";
            case ESP_RST_WDT:       return "watchdog";
            case ESP_RST_DEEPSLEEP: return "deepSleep";
            case ESP_RST_BROWNOUT:  return "brownout";
            case ESP_RST_SDIO:      return "sdio";
            default:                return "unknown";
        }
    }

    void FillRuntime(Core::DeviceInfo& info)
    {
        info.uptimeS = static_cast<uint32_t>(millis() / 1000);
        info.resetReason = ResetReason();
        info.freeHeap = ESP.getFreeHeap();
        info.minFreeHeap = ESP.getMinFreeHeap();
    }
}

// The Arduino core confirms a new image on its own at startup unless this says otherwise. We confirm it
// ourselves, only after the image has run healthy for a while (see UpdateHealth).
extern "C" bool verifyRollbackLater()
{
    return true;
}
