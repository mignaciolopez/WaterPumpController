#pragma once

#include <mutex>
#include <string>

#include "core/RemoteSensors.h"
#include "core/ports/ILog.h"

namespace CE::Adapters
{
    /// Fetches GET /api/v1/state from the sensor node about once a second and hands the answer to RemoteSensors. It does
    /// nothing while no address is set. It runs in a task of its own: a request can take a second or two when the node is
    /// off, and nothing else may wait for it.
    class RemoteClient
    {
    public:
        RemoteClient(Core::RemoteSensors& sensors, Core::ILog& log) : _sensors(sensors), _log(log) {}

        /// Sets (or, when empty, clears) the address. Safe to call from any task.
        void SetAddress(const std::string& address);
        std::string Address() const;

        /// Why the last attempt failed ("" when it did not, or while no address is set).
        std::string LastError() const;

        /// Starts the task.
        [[nodiscard]] bool Begin();

    private:
        static constexpr const char* kTag = "SensorNode";

        static void Task(void* self);
        void Loop();
        bool Poll(const std::string& address, std::string& error);

        Core::RemoteSensors& _sensors;
        Core::ILog& _log;

        mutable std::mutex _mutex;
        std::string _address;
        std::string _error;
    };
}
