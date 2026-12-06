#pragma once

#include <cstdint>
#include <string>

namespace CE::Core
{
    /// Where the running firmware stands after an update.
    enum class ImageState : uint8_t
    {
        Valid,     // flashed over USB, or an update that passed its health test
        Testing,   // just updated over the air: being tested; it rolls back if the test fails
        Unknown
    };

    enum class UpdateResult : uint8_t
    {
        None,        // no update since the last USB flash
        Succeeded,   // the last update passed its health test
        RolledBack   // the last update failed its health test; the previous firmware is running again
    };

    struct FirmwareInfo
    {
        std::string name;          // "WaterPumpController"
        std::string version;       // git describe of the source it was built from
        std::string buildTime;     // ISO 8601, UTC
        std::string target;        // the environment it was built for, e.g. "esp32u-devkit"
        std::string idfVersion;    // the ESP-IDF version of the core
        std::string partition;     // the slot it runs from: "app0" or "app1"
        uint32_t slotBytes = 0;    // size of one firmware slot: an update must fit in it
        uint32_t imageBytes = 0;   // size of the running image
        ImageState state = ImageState::Valid;
    };

    struct UpdateStatus
    {
        UpdateResult last = UpdateResult::None;
        std::string reason;                 // why the last update was rolled back (empty otherwise)
        int32_t testSecondsLeft = -1;       // while Testing: seconds until the test gives up; -1 otherwise
    };

    /// What this device has, so a client shows only what exists.
    struct Features
    {
        bool pump = false;            // a relay: the pump can be started and stopped
        bool pumpSensors = false;     // both XKC level sensors: the pump can also run by itself
        bool pumpAutomatic = false;   // the sensors really start and stop it (the setting pumpMode and the sensors it needs)
        bool level = false;           // a water level exists (a distance sensor here, or on the sensor node)
        bool weather = false;         // a temperature / humidity reading exists (here or on the sensor node)
        bool xkc = false;             // at least one XKC level sensor state exists (here or on the sensor node)

        // Which of those this device has itself (the rest, if any, come from the sensor node). The settings of a sensor can
        // only be changed on the device that has it.
        bool xkcLocal = false;
        bool levelLocal = false;
        bool weatherLocal = false;

        bool remote = false;          // this device can take sensor data from a sensor node (an address can be set)
        bool battery = false;         // this device measures its battery
        bool led = false;             // this device has an RGB LED (its brightness is a setting)
    };

    /// What the web page and the API show about the device itself.
    struct DeviceInfo
    {
        FirmwareInfo firmware;
        Features features;
        UpdateStatus update;
        int64_t timeUnix = 0;               // the device's clock (Unix seconds, UTC)
        bool timeSynced = false;
        uint32_t uptimeS = 0;
        std::string hostname;      // the name it answers to on the network, without ".local" (empty = none)
        std::string hostnameDefault;   // the name of this firmware (its profile), without ".local"
        std::string hostnameNext;      // the name it will answer to after the next restart, when that is not the one in use (empty = the same)
        std::string resetReason;            // why it last restarted: "poweron", "software", "panic", ...
        uint32_t freeHeap = 0;
        uint32_t minFreeHeap = 0;           // the lowest free heap since start
    };
}
