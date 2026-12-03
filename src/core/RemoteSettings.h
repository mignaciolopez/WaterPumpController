#pragma once

#include <cstdint>
#include <functional>
#include <mutex>

#include "core/Settings.h"
#include "core/ports/IStore.h"

namespace CE::Core
{
    /// The settings that belong to the sensors, which a pump board does not own: it asks the sensor node for them.
    /// (heightCm, the three levels, the margin and the offset, the sensors' delays and the XKC confirmation.)
    bool IsSensorSetting(const char* name);

    /// What a pump board knows about the sensor node's settings.
    struct RemoteSettingsView
    {
        Settings values;              // only the sensor settings (IsSensorSetting) mean anything
        bool known = false;           // a copy exists (read from the node, or kept in flash from an earlier run)
        bool fresh = false;           // read from the node since the address was set or the device started
        uint32_t ageS = 0;            // seconds since it was read (meaningful when fresh)
        uint32_t nodeRevision = 0;    // the node's settingsRev at that time (0 = it did not say)
        uint32_t generation = 0;      // grows with every copy taken in: a reader that sees a new one knows to look again
    };

    /// The sensor node's settings as the pump board keeps them: read at start, when the Settings page opens and when the node says
    /// they changed; kept in flash so the board has them after a restart while the node does not answer. Shared between the task that
    /// asks the node and the control task. Safe to use from any task.
    class RemoteSettings
    {
    public:
        using NowMs = std::function<uint32_t()>;

        explicit RemoteSettings(NowMs now) : _now(std::move(now)) {}

        /// A copy read from the node just now.
        void Store(const Settings& values, uint32_t nodeRevision)
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _view.values = values;
            _view.known = true;
            _view.fresh = true;
            _view.nodeRevision = nodeRevision;
            _readMs = _now();
            ++_view.generation;
            _syncWanted = false;
        }

        /// A copy kept from an earlier run: used, but not fresh until the node has been asked.
        void Restore(const Settings& values, uint32_t nodeRevision)
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _view.values = values;
            _view.known = true;
            _view.fresh = false;
            _view.nodeRevision = nodeRevision;
            ++_view.generation;
        }

        /// Another node (or none) was set: what is held belongs to the old one, so it counts as old until the new one answers.
        void MarkStale()
        {
            std::lock_guard<std::mutex> lock(_mutex);
            if (!_view.fresh) return;
            _view.fresh = false;
            ++_view.generation;
            _syncWanted = true;
        }

        /// Someone (the Settings page) wants the values read again now.
        void RequestSync()
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _syncWanted = true;
        }

        bool SyncWanted() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _syncWanted;
        }

        RemoteSettingsView Get() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            RemoteSettingsView view = _view;
            if (view.fresh) view.ageS = static_cast<uint32_t>(_now() - _readMs) / 1000;
            return view;
        }

    private:
        NowMs _now;
        mutable std::mutex _mutex;
        RemoteSettingsView _view;
        uint32_t _readMs = 0;
        bool _syncWanted = false;
    };

    /// The copy kept in flash (keys "node.<name>" and "node.rev"), so a board has the node's values after a restart.
    bool SaveRemoteSettings(IStore& store, const Settings& values, uint32_t nodeRevision);
    bool LoadRemoteSettings(const IStore& store, Settings& values, uint32_t& nodeRevision);
}
