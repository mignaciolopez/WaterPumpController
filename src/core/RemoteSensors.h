#pragma once

#include <cstdint>
#include <functional>
#include <mutex>

#include "core/Messages.h"
#include "core/SensorRange.h"
#include "core/ports/IWeatherSensor.h"

namespace CE::Core
{
    /// One XKC sensor as the sensor node reports it.
    struct RemoteXkcState
    {
        bool present = false;     // the node has this sensor
        bool known = false;       // and its state is confirmed there
        bool detecting = false;   // only meaningful when `known`
        bool approaching = false; // it sees water but the node is still confirming it
        bool leaving = false;     // it no longer sees water but the node is still confirming it
    };

    /// Everything the sensor node reported in its last answer.
    struct RemoteSnapshot
    {
        bool hasLevel = false;
        bool levelValid = false;
        float levelCm = 0.0f;
        float distanceCm = 0.0f;
        bool hasSensorRange = false;      // the node said what its distance sensor can measure
        SensorRange sensor;
        uint32_t settingsRev = 0;         // changes whenever the node's settings change (0 = the node did not say)

        bool hasWeather = false;
        WeatherSample weather;

        RemoteXkcState low;
        RemoteXkcState high;
    };

    /// The latest answer from the sensor node, shared between the task that fetches it and the control task that uses
    /// it. Data older than the timeout counts as lost: nothing in it is used any more.
    class RemoteSensors
    {
    public:
        using NowMs = std::function<uint32_t()>;

        explicit RemoteSensors(NowMs now) : _now(std::move(now)) { _startMs = _now(); }

        /// While paused (the device is installing a firmware and does not ask the node), time does not pass for the data: it
        /// stays as fresh as it was, and the pause is not counted against the node afterwards.
        void SetPaused(const bool paused)
        {
            std::lock_guard<std::mutex> lock(_mutex);
            if (paused == _paused) return;
            if (paused)
            {
                _pausedAtMs = _now();
                _paused = true;
                return;
            }
            const uint32_t held = static_cast<uint32_t>(_now() - _pausedAtMs);
            _receivedMs += held;
            _startMs += held;
            _paused = false;
        }

        /// How long an answer stays usable.
        void SetTimeoutMs(const uint32_t timeoutMs)
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _timeoutMs = timeoutMs;
        }

        /// A new answer arrived now.
        void Store(const RemoteSnapshot& snapshot)
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _snapshot = snapshot;
            _receivedMs = _now();
            _everReceived = true;
            ++_answers;
        }

        /// How many answers have arrived since the start (never reset): two readings that differ say a new one came in between.
        uint32_t AnswerCount() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _answers;
        }

        /// Forget everything (another address was set, or none): nothing of the old data is used, and the time the node
        /// has to answer starts again.
        void Reset()
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _snapshot = RemoteSnapshot{};
            _everReceived = false;
            _startMs = _now();
        }

        /// The device's network came up: until the node has answered once, the time it has to do so counts from now (nothing
        /// could be fetched before).
        void NoteNetworkUp()
        {
            std::lock_guard<std::mutex> lock(_mutex);
            if (!_everReceived) _startMs = _now();
        }

        /// True when the node has not answered for longer than the timeout: since its last answer, or, if it never answered,
        /// since the address was set (or the network came up). This is the fault.
        bool LinkLost() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return static_cast<uint32_t>(Now() - (_everReceived ? _receivedMs : _startMs)) >= _timeoutMs;
        }

        RemoteSnapshot Get() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _snapshot;
        }

        bool EverReceived() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _everReceived;
        }

        /// True while the last answer is not older than the timeout.
        bool Fresh() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _everReceived && static_cast<uint32_t>(Now() - _receivedMs) < _timeoutMs;
        }

        /// Milliseconds since the last answer (0 when there never was one).
        uint32_t AgeMs() const
        {
            std::lock_guard<std::mutex> lock(_mutex);
            return _everReceived ? static_cast<uint32_t>(Now() - _receivedMs) : 0;
        }

    private:
        uint32_t Now() const { return _paused ? _pausedAtMs : _now(); }   // the lock is held by the caller

        NowMs _now;
        mutable std::mutex _mutex;
        RemoteSnapshot _snapshot;
        uint32_t _timeoutMs = 10000;
        uint32_t _receivedMs = 0;
        uint32_t _startMs = 0;      // when the wait for the first answer began
        bool _everReceived = false;
        uint32_t _answers = 0;
        bool _paused = false;
        uint32_t _pausedAtMs = 0;
    };
}
