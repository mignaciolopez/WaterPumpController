#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>

#include "core/RemoteSensors.h"
#include "core/RemoteSettings.h"
#include "core/ports/ILog.h"

namespace CE::Adapters
{
#ifdef WPC_NO_REMOTE_CLIENT
    /// A build for a device that never takes sensor data from another one (the sensor node): the same interface, doing nothing, so the
    /// code that polls a node (and the HTTP client library it needs) is not part of the firmware.
    class RemoteClient
    {
    public:
        RemoteClient(Core::RemoteSensors&, Core::RemoteSettings&, Core::ILog&) {}
        void SetAddress(const std::string&) {}
        std::string Address() const { return std::string(); }
        std::string LastError() const { return std::string(); }
        void SetBusyCheck(std::function<bool()>) {}
        void SetPace(uint32_t, uint32_t) {}
        void SetPumpOn(bool) {}
        [[nodiscard]] bool Begin() { return true; }
    };
#else
    /// Fetches GET /api/v1/state from the sensor node about once a second and hands the answer to RemoteSensors. It does
    /// nothing while no address is set. It runs in a task of its own: a request can take a second or two when the node is
    /// off, and nothing else may wait for it.
    class RemoteClient
    {
    public:
        RemoteClient(Core::RemoteSensors& sensors, Core::RemoteSettings& settings, Core::ILog& log)
            : _sensors(sensors), _settings(settings), _log(log) {}

        /// Sets (or, when empty, clears) the address. Safe to call from any task.
        void SetAddress(const std::string& address);
        std::string Address() const;

        /// Why the last attempt failed ("" when it did not, or while no address is set).
        std::string LastError() const;

        /// While this says true (a firmware is being installed) nothing is fetched, and the time does not count against the node.
        void SetBusyCheck(std::function<bool()> busy) { _busy = std::move(busy); }

        /// Milliseconds between the requests while the pump is off and while it is on (the settings remotePollIdleS and remotePollActiveS).
        /// Safe to call from any task.
        void SetPace(const uint32_t idleMs, const uint32_t activeMs)
        {
            _pollIdleMs = idleMs;
            _pollActiveMs = activeMs;
        }

        /// Whether this device's pump is on: it picks the pace, every request tells the node (so it reads its sensors at the matching pace), and
        /// a change is told at once, without waiting for the end of the wait. Safe to call from any task.
        void SetPumpOn(const bool on) { _pumpOn = on; }

        /// Starts the task.
        [[nodiscard]] bool Begin();

    private:
        static constexpr const char* kTag = "SensorNode";

        static void Task(void* self);
        void Loop();
        bool Poll(const std::string& address, bool pumpOn, std::string& error);
        bool ReadSettings(const std::string& address, uint32_t revision, std::string& error);

        Core::RemoteSensors& _sensors;
        Core::RemoteSettings& _settings;
        Core::ILog& _log;

        mutable std::mutex _mutex;
        std::string _address;
        std::string _error;
        std::function<bool()> _busy;
        std::atomic<uint32_t> _pollIdleMs{30000};
        std::atomic<uint32_t> _pollActiveMs{5000};
        std::atomic<bool> _pumpOn{false};
        bool _settingsFailureLogged = false;     // only the client task touches it
    };
#endif
}
