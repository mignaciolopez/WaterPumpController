#include "app/Controller.h"

#include <cmath>
#include <cstdio>

#include "adapters/codec/CodecV1.h"

namespace CE::App
{
    using namespace Core;
    namespace Codec = Adapters::CodecV1;

    namespace
    {
        bool SamePump(const PumpState& a, const PumpState& b)
        {
            return a.isOn == b.isOn && a.isOnCooldown == b.isOnCooldown && a.fault == b.fault &&
                   a.timeStampOn == b.timeStampOn && a.timeStampOff == b.timeStampOff &&
                   a.timeStampCooldown == b.timeStampCooldown && a.cooldownS == b.cooldownS &&
                   a.lastRunS == b.lastRunS && a.lastRestS == b.lastRestS;
        }

        // The same as far as what is sent goes (volts to a hundredth).
        bool SameBattery(const BatteryState& a, const BatteryState& b)
        {
            return a.known == b.known && a.connected == b.connected && a.percent == b.percent && a.status == b.status &&
                   a.mv / 10 == b.mv / 10;
        }

        bool SameWeather(const WeatherSample& a, const WeatherSample& b)
        {
            if (a.valid != b.valid) return false;
            if (!a.valid) return true;

            auto tenth = [](const float v) { return std::round(v * 10.0f); };
            return tenth(a.temperatureC) == tenth(b.temperatureC) && tenth(a.humidity) == tenth(b.humidity) &&
                   tenth(a.heatIndexC) == tenth(b.heatIndexC);
        }

        // The same as far as what is sent goes (a tenth of a cm).
        float Tenth(const float value) { return std::round(value * 10.0f) / 10.0f; }

        bool SameLevel(const LevelState& a, const LevelState& b)
        {
            return a.valid == b.valid && (!a.valid || Tenth(a.cm) == Tenth(b.cm)) && Tenth(a.distanceCm) == Tenth(b.distanceCm);
        }

        float Rounded(const float cm)
        {
            return std::round(cm * 10.0f) / 10.0f;  // same resolution as the protocol
        }
    }

    Controller::Controller(ISwitch* relay, IFloatSwitch* lowSensor, IFloatSwitch* highSensor, IClock& clock,
                           IStore& store, ILog& log, IMessageSink& sink)
        : _sink(sink), _store(store), _log(log), _clock(clock), _localXkcLow(lowSensor), _localXkcHigh(highSensor),
          _xkcLow(lowSensor), _xkcHigh(highSensor),
          _hasPump(relay != nullptr),
          _pump(relay != nullptr ? *relay : _noRelay, lowSensor, highSensor, clock, store, log),
          _tank(relay != nullptr ? &_pump : nullptr, clock, _settings),
          _handler(relay != nullptr ? &_pump : nullptr, _settings, store)
    {
    }

    void Controller::SetRemoteActive(const bool active)
    {
        _remoteActive = active && _remote != nullptr;
        // Until the node has answered, it is expected to have everything: the widgets show at once, waiting for data.
        _remoteHasLevel = _remoteHasWeather = _remoteHasLow = _remoteHasHigh = _remoteActive;
        _remoteLevel = LevelState{};
        _tank.SetExternalLevel(false, false, 0.0f, 0.0f);
        UseXkc();
        ++_revision;
    }

    void Controller::SetRemoteSettings(RemoteSettings* settings)
    {
        _nodeSettings = settings;
        if (settings == nullptr) return;

        Settings kept;
        uint32_t revision = 0;
        if (LoadRemoteSettings(_store, kept, revision)) settings->Restore(kept, revision);
    }

    // Which XKC sensors are in use: the ones this device has; for the ones it lacks, the sensor node's (when one is set).
    void Controller::UseXkc()
    {
        _xkcLow = _localXkcLow != nullptr ? _localXkcLow : (_remoteActive ? _remoteXkcLow : nullptr);
        _xkcHigh = _localXkcHigh != nullptr ? _localXkcHigh : (_remoteActive ? _remoteXkcHigh : nullptr);
        _pump.SetSensors(_xkcLow, _xkcHigh);
        _lastXkcLow.reset();     // the next confirmed states are logged again
        _lastXkcHigh.reset();
    }

    // Takes in what the sensor node reported last. Whatever it says is used only while the data is fresh: when the node
    // cannot be reached, its level and weather become unknown (the page keeps the last values with a spinner) and its
    // XKC sensors count as unknown, which stops the pump.
    void Controller::ApplyRemote()
    {
        if (!_remoteActive || _remote == nullptr) return;

        const RemoteSnapshot snapshot = _remote->Get();
        const bool fresh = _remote->Fresh();

        // Once the node has answered, what its answer lacks is not shown (it does not have it).
        if (_remote->EverReceived())
        {
            const bool changed = _remoteHasLevel != snapshot.hasLevel || _remoteHasWeather != snapshot.hasWeather ||
                                 _remoteHasLow != snapshot.low.present || _remoteHasHigh != snapshot.high.present;
            _remoteHasLevel = snapshot.hasLevel;
            _remoteHasWeather = snapshot.hasWeather;
            _remoteHasLow = snapshot.low.present;
            _remoteHasHigh = snapshot.high.present;
            if (changed) ++_revision;
        }

        if (_remoteHasLevel) _remoteLevel = LevelState{fresh && snapshot.levelValid, snapshot.levelCm, snapshot.distanceCm};

        // A reading of the node's level is one of its answers: each counts once for the test that the water rises.
        if (!_hasLevelSensor && _remoteHasLevel && _remote->AnswerCount() != _proofAnswers)
        {
            _proofAnswers = _remote->AnswerCount();
            if (_remoteLevel.valid) FeedProof(_remoteLevel.cm);
            else _proof.LevelUnknown();
        }

        // What the node's distance sensor can measure: without a sensor of its own this device shows the node's range.
        if (!_hasLevelSensor && snapshot.hasSensorRange && !(snapshot.sensor == _sensorRange)) SetSensorRange(snapshot.sensor);

        // The node's settings: a copy read at start, when the Settings page opened or when the node said they changed (kept in flash).
        RemoteSettingsView node;
        if (_nodeSettings != nullptr)
        {
            node = _nodeSettings->Get();
            if (node.generation != _nodeSettingsGeneration)
            {
                _nodeSettingsGeneration = node.generation;
                if (node.fresh) SaveRemoteSettings(_store, node.values, node.nodeRevision);
                ++_revision;
            }
        }

        // A device without a distance sensor drives the pump by the node's level (the level modes), with the node's scale and levels
        // from its settings; until it has them, with this device's own.
        float maxCm = 0.0f, minCm = 0.0f, criticalCm = 0.0f, stopPercent = 0.0f;
        if (node.known && _sensorRange.IsKnown())
        {
            maxCm = MaxLevelCm(node.values, _sensorRange);
            minCm = static_cast<float>(node.values.minLevelCm);
            criticalCm = static_cast<float>(node.values.criticalLevelCm);
            stopPercent = static_cast<float>(node.values.levelStopPercent);
        }
        _tank.SetExternalLevel(!_hasLevelSensor && _remoteHasLevel, _remoteLevel.valid, _remoteLevel.cm, maxCm, minCm, criticalCm, stopPercent);
        if (_remoteHasWeather && !_hasWeatherSensor) _weather = fresh && snapshot.weather.valid ? snapshot.weather : WeatherSample{};
    }

    LevelState Controller::Level() const
    {
        if (_hasLevelSensor)
            return LevelState{_tank.HasLevel(), _tank.LevelCm(), _tank.HasLevel() ? _tank.MedianDistanceCm() : 0.0f};
        if (_remoteActive && _remoteHasLevel) return _remoteLevel;
        return LevelState{};
    }

    XkcState Controller::Xkc() const
    {
        XkcState state;
        const auto view = [](IFloatSwitch* sensor) {
            XkcReading reading;
            reading.known = sensor->IsKnown();
            reading.detecting = reading.known && sensor->IsDetectingWater();
            reading.approaching = reading.known && sensor->IsWaterApproaching();
            reading.leaving = reading.known && sensor->IsWaterLeaving();
            return reading;
        };

        if (_xkcLow != nullptr && (_xkcLow == _localXkcLow || _remoteHasLow)) state.low = view(_xkcLow);
        if (_xkcHigh != nullptr && (_xkcHigh == _localXkcHigh || _remoteHasHigh)) state.high = view(_xkcHigh);
        return state;
    }

    bool Controller::RemoteDataMissing() const
    {
        if (!_remoteActive) return false;

        if (!_hasWeatherSensor && _remoteHasWeather && !_weather.valid) return true;
        if (_xkcLow != nullptr && _xkcLow != _localXkcLow && _remoteHasLow && !_xkcLow->IsKnown()) return true;
        if (_xkcHigh != nullptr && _xkcHigh != _localXkcHigh && _remoteHasHigh && !_xkcHigh->IsKnown()) return true;
        return false;
    }

    void Controller::Begin()
    {
        LoadSettings(_store, _settings);
        if (_hasPump)
        {
            _pump.SetConfig(PumpConfigFrom(_settings));
            _pump.Begin();
        }

        // No rules are registered on purpose: the pump acts only on the XKC_Y23 sensors (start when the low one sees no
        // water, stop when the high one sees water) plus its own safety limits. The distance sensor only reports the
        // level. LevelRule and NightRule still exist in core/rules; register them on the tank to use the radar again.
    }

    void Controller::OnDistance(const DistanceSample& reading)
    {
        DistanceSample sample = reading;

        // No echo at all. Water inside the sensor's blind zone gives exactly this, but so does a sensor that is
        // unplugged or broken. The high XKC_Y23 sensor decides: if it sees water the tank is full, so the water
        // is in the blind zone. Otherwise it is a real failure (the level becomes unknown).
        if (!sample.valid && sample.silent && sample.blindZoneCm > 0.0f && _xkcHigh != nullptr && _xkcHigh->IsDetectingWater())
        {
            sample.valid = true;
            sample.cm = sample.blindZoneCm;
            if (!_blindZoneAssumed)
            {
                _blindZoneAssumed = true;
                _log.Log(LogLevel::Info, "A02YYUW",
                         "No echo while the high sensor sees water: assuming the water is inside the sensor's blind zone");
            }
        }
        else if (sample.valid && sample.inferred)
        {
            // The sensor went silent right after reading very close, so the water is taken to be in the blind zone.
            // That is only possible if the water is at least up to the low sensor: if that one is dry, the
            // sensor has simply stopped working and "full" would be wrong (the pump would be stopped over and over).
            if (_xkcLow == nullptr || !_xkcLow->IsDetectingWater())   // without the low sensor nothing confirms it
            {
                sample.valid = false;
            }
            else if (!_blindZoneAssumed)
            {
                _blindZoneAssumed = true;
                _log.Log(LogLevel::Info, "A02YYUW",
                         "No echo right after a reading near the minimum range: assuming the water is inside the sensor's blind zone");
            }
        }
        else if (sample.valid)
        {
            _blindZoneAssumed = false;
        }

        if (!sample.valid)
        {
            _tank.OnDistanceFailure();
            if (!_tank.HasLevel()) _proof.LevelUnknown();
            return;
        }

        _tank.OnDistanceSample(sample.cm);

        if (_tank.HasLevel())
        {
            // The window is full: this sample produced a new median.
            RecordMedian(_tank.MedianDistanceCm());
            FeedProof(_tank.LevelCm());

            const int64_t now = _clock.NowS();
            if (!_medianLogged || now - _lastMedianLogAt >= kMedianLogIntervalS) LogMedian(now);
        }
    }

    void Controller::RecordMedian(const float distanceCm)
    {
        _medians[_medianNext] = distanceCm;
        _medianNext = (_medianNext + 1) % kMedianHistory;
        if (_medianCount < kMedianHistory) ++_medianCount;
    }

    void Controller::LogMedian(const int64_t now)
    {
        _medianLogged = true;
        _lastMedianLogAt = now;

        // "New median: 90.0 cm (water level 50.0 cm) (88, 89, 90 cm)": the list is oldest first, whole
        // numbers, and only the last one carries the unit.
        char message[224];
        int length = std::snprintf(message, sizeof(message), "New median: %.1f cm (water level %.1f cm) (",
                                   _tank.MedianDistanceCm(), _tank.LevelCm());

        const size_t first = (_medianNext + kMedianHistory - _medianCount) % kMedianHistory;
        for (size_t i = 0; i < _medianCount && length > 0 && static_cast<size_t>(length) < sizeof(message); ++i)
        {
            const bool last = i + 1 == _medianCount;
            const long value = std::lround(_medians[(first + i) % kMedianHistory]);
            length += std::snprintf(message + length, sizeof(message) - length, last ? "%ld cm)" : "%ld, ", value);
        }

        _log.Log(LogLevel::Info, "A02YYUW", message);
    }

    void Controller::OnBattery(const int32_t rawMv)
    {
        _batteryRawMv = rawMv;
        _batteryKnown = true;
    }

    BatteryState Controller::Battery() const
    {
        return _batteryKnown ? EvaluateBattery(_batteryRawMv, _settings) : BatteryState{};
    }

    void Controller::OnWeather(const WeatherSample& sample)
    {
        if (sample.valid)
        {
            if (_weatherInvalidInARow > 0)
            {
                char recovered[64];
                std::snprintf(recovered, sizeof(recovered), "Weather read ok again after %u invalid readings",
                              static_cast<unsigned>(_weatherInvalidInARow));
                _log.Log(LogLevel::Info, "DHTDevice", recovered);
                _weatherInvalidInARow = 0;
            }
            _weather = sample;

            char message[96];
            std::snprintf(message, sizeof(message), "%.1f C, %.0f %% humidity (heat index %.1f C)", sample.temperatureC,
                          sample.humidity, sample.heatIndexC);
            _log.Log(LogLevel::Info, "DHTDevice", message);
            return;
        }

        // Like the level when the distance sensor fails: an invalid reading makes the weather unknown right away (clients
        // are told, the status LED reacts), and the next good reading makes it known again.
        // The sensor is read every second or two while it fails: say it once, and then only now and then.
        ++_weatherInvalidInARow;
        if (_weatherInvalidInARow == 1)
        {
            _log.Log(LogLevel::Warn, "DHTDevice", "Weather read invalid");
        }
        else if (_weatherInvalidInARow % kWeatherInvalidLogEvery == 0)
        {
            char still[64];
            std::snprintf(still, sizeof(still), "Weather still invalid after %u readings", static_cast<unsigned>(_weatherInvalidInARow));
            _log.Log(LogLevel::Warn, "DHTDevice", still);
        }
        _weather = WeatherSample{};
    }

    void Controller::OnCommand(const uint32_t clientId, const Command& command)
    {
        const CommandOutcome outcome = _handler.Handle(command);
        WatchPump();
        LogFailure(outcome);

        if (outcome.error != ErrorCode::None)
        {
            _sink.Send(clientId, Codec::EncodeError(command.id, outcome.error));
            return;
        }

        switch (command.type)
        {
            case CommandType::StateGet:
            {
                const LevelState level = Level();
                const XkcState xkc = Xkc();
                const BatteryState battery = Battery();
                _sink.Send(clientId, Codec::EncodeStateResponse(command.id, _hasPump ? &_pump.State() : nullptr,
                                                                HasLevelSensor() ? &level : nullptr, _sensorRange, WeatherOrNull(),
                                                                xkc.low || xkc.high ? &xkc : nullptr, _hasBattery ? &battery : nullptr,
                                                                SettingsRevision(_settings)));
                break;
            }
            case CommandType::SettingsGet:
                _sink.Send(clientId, Codec::EncodeSettingsResponse(command.id, _settings));
                break;
            case CommandType::PumpSet:
            case CommandType::SettingsSet:
            case CommandType::PumpClearFault:
                _sink.Send(clientId, Codec::EncodeOk(command.id));
                break;
        }

        Announce(outcome);
    }

    CommandOutcome Controller::Execute(const Command& command)
    {
        const CommandOutcome outcome = _handler.Handle(command);
        WatchPump();                        // a start by hand begins the test at once
        LogFailure(outcome);
        Announce(outcome);
        return outcome;
    }

    void Controller::LogFailure(const CommandOutcome& outcome)
    {
        if (outcome.error == ErrorCode::Internal)
            _log.Log(LogLevel::Error, "Controller", "Command failed: the settings could not be saved");
    }

    void Controller::Announce(const CommandOutcome& outcome)
    {
        if (outcome.settingsChanged)
        {
            ++_revision;
            _sink.Broadcast(Codec::EncodeSettingsChangedEvent(_settings));
        }
        PublishChanges();
    }

    // The test that the pump moves water: see PumpProof. The verdict is the PumpController's business (the retries and the latched fault).
    void Controller::FeedProof(const float levelCm)
    {
        if (!_hasPump) return;

        switch (_proof.OnLevel(levelCm))
        {
            case PumpProof::Verdict::Passed:
                _log.Log(LogLevel::Info, "Controller", "The water is rising: the pump is moving water");
                _pump.ProofPassed();
                break;
            case PumpProof::Verdict::Failed:
                _log.Log(LogLevel::Warn, "Controller", "The water is not rising after the start");
                _pump.ProofFailed();
                WatchPump();                    // it is off now: the next start is a new test
                break;
            case PumpProof::Verdict::Waiting:
                break;
        }
    }

    void Controller::WatchPump()
    {
        if (!_hasPump) return;

        _proof.SetReadings(static_cast<uint32_t>(_settings.pumpProveReadings));
        const bool on = _pump.State().isOn;
        if (on && !_proofPumpWasOn) _proof.PumpStarted();
        if (!on && _proofPumpWasOn) _proof.PumpStopped();
        _proofPumpWasOn = on;
    }

    void Controller::Update()
    {
        ApplyRemote();
        LogXkcChanges();
        _tank.Update();
        WatchPump();
        LogCooldown();
        PublishChanges();
    }

    void Controller::LogCooldown()
    {
        if (!_hasPump) return;

        const PumpState& pump = _pump.State();
        if (!pump.isOnCooldown || !_clock.IsSynced())
        {
            _cooldownLogged = false;   // the next cooldown is announced right away
            return;
        }

        const int64_t now = _clock.NowS();
        if (_cooldownLogged && now - _lastCooldownLogAt < kCooldownLogIntervalS) return;

        const int64_t endsAt = pump.timeStampCooldown + static_cast<int64_t>(_settings.pumpCooldownTimeM) * 60;
        const int64_t secondsLeft = endsAt - now;
        if (secondsLeft <= 0) return;   // the pump logic clears the cooldown on its next update

        _cooldownLogged = true;
        _lastCooldownLogAt = now;

        char message[64];
        std::snprintf(message, sizeof(message), "Pump on cooldown: %lld min left",
                      static_cast<long long>((secondsLeft + 59) / 60));   // rounded up: 1 until the last second
        _log.Log(LogLevel::Info, "PumpController", message);
    }

    void Controller::LogXkcChanges()
    {
        // The first reading is logged; after that only changes. The tag is the name each sensor gives itself.
        // The first confirmed states are logged when they arrive.
        if (_xkcLow != nullptr && _xkcLow->IsKnown())
        {
            const bool low = _xkcLow->IsDetectingWater();
            if (!_lastXkcLow || *_lastXkcLow != low) _log.Log(LogLevel::Info, _xkcLow->Name(), low ? "water detected" : "no water");
            _lastXkcLow = low;
        }
        if (_xkcHigh != nullptr && _xkcHigh->IsKnown())
        {
            const bool high = _xkcHigh->IsDetectingWater();
            if (!_lastXkcHigh || *_lastXkcHigh != high) _log.Log(LogLevel::Info, _xkcHigh->Name(), high ? "water detected" : "no water");
            _lastXkcHigh = high;
        }
    }

    void Controller::PublishChanges()
    {
        const PumpState& pump = _pump.State();
        if (_hasPump && (!_published || !SamePump(pump, _lastPump)))
        {
            _lastPump = pump;
            ++_revision;
            _sink.Broadcast(Codec::EncodePumpStateEvent(pump));
        }

        const LevelState level = Level();
        if (HasLevelSensor() && (!_published || !SameLevel(level, _lastLevel)))
        {
            _lastLevel = level;
            ++_revision;
            LevelState sent = level;                          // rounded to a tenth, and nothing of a level that is not known
            if (sent.valid) sent.cm = Rounded(sent.cm);
            else sent.distanceCm = 0.0f;
            _sink.Broadcast(Codec::EncodeTankLevelEvent(sent));
        }

        const XkcState xkc = Xkc();
        if ((xkc.low || xkc.high) && (!_xkcPublished || !(xkc == _lastXkc)))
        {
            _xkcPublished = true;
            _lastXkc = xkc;
            ++_revision;
            _sink.Broadcast(Codec::EncodeTankXkcEvent(xkc));
        }

        if (HasWeatherSensor() && (!_weatherPublished || !SameWeather(_weather, _lastPublishedWeather)))
        {
            _weatherPublished = true;
            _lastPublishedWeather = _weather;
            ++_revision;
            _sink.Broadcast(Codec::EncodeTankWeatherEvent(_weather));
        }

        if (_nodeSettings != nullptr && _remoteActive && _nodeSettingsGeneration != _nodeSettingsPublished)
        {
            _nodeSettingsPublished = _nodeSettingsGeneration;
            _sink.Broadcast(Codec::EncodeRemoteSettingsEvent(_nodeSettings->Get()));
        }

        if (_hasBattery)
        {
            const BatteryState battery = Battery();
            if (!_batteryPublished || !SameBattery(battery, _lastPublishedBattery))
            {
                _batteryPublished = true;
                _lastPublishedBattery = battery;
                ++_revision;
                _sink.Broadcast(Codec::EncodeTankBatteryEvent(battery));
            }
        }

        _published = true;
    }
}
