#include "core/PumpController.h"

namespace CE::Core
{
    namespace
    {
        constexpr const char* kKeyIsOn     = "pump.isOn";
        constexpr const char* kKeyCooldown = "pump.cd";
        constexpr const char* kKeyOn       = "pump.tOn";
        constexpr const char* kKeyOff      = "pump.tOff";
        constexpr const char* kKeyCdAt     = "pump.tCd";
        constexpr const char* kKeyCdLen    = "pump.cdS";
        constexpr const char* kKeyLastRun  = "pump.run";
        constexpr const char* kKeyLastRest = "pump.rest";
        constexpr const char* kKeyDryFails = "pump.dry";
        constexpr const char* kKeyDryLatch = "pump.dryL";
    }

    PumpController::PumpController(ISwitch& relay, IFloatSwitch* lowSensor, IFloatSwitch* highSensor,
                                   IClock& clock, IStore& store, ILog& log, const PumpConfig config)
        : _relay(relay), _low(lowSensor), _high(highSensor), _clock(clock), _store(store), _log(log),
          _config(config)
    {
    }

    void PumpController::Begin()
    {
        // Fail safe: whatever the relay was doing before boot, it is off now.
        _relay.Set(false);

        int64_t dryFails = 0, dryLatched = 0;       // the failed tests and the latched fault outlive everything, even a state that cannot be read
        if (_store.GetI64(kKeyDryFails, dryFails) && dryFails > 0) _dryFails = static_cast<uint32_t>(dryFails);
        if (_store.GetI64(kKeyDryLatch, dryLatched) && dryLatched != 0)
        {
            _dryLatched = true;
            _state.fault = PumpFault::PumpDry;
        }

        int64_t isOn = 0, cooldown = 0, tOn = 0, tOff = 0, tCd = 0;
        const bool restored = _store.GetI64(kKeyIsOn, isOn) && _store.GetI64(kKeyCooldown, cooldown) &&
                              _store.GetI64(kKeyOn, tOn) && _store.GetI64(kKeyOff, tOff) &&
                              _store.GetI64(kKeyCdAt, tCd);

        if (!restored)
        {
            _log.Log(LogLevel::Warn, kTag, "No stored state, using defaults");
            _state = {};
            if (_dryLatched) _state.fault = PumpFault::PumpDry;
            Persist();
            return;
        }

        _state.isOn = false;
        _state.isOnCooldown = cooldown != 0;
        _state.timeStampOn = tOn;
        _state.timeStampOff = tOff;
        _state.timeStampCooldown = tCd;
        int64_t cdLen = 0, lastRun = 0, lastRest = 0;       // newer keys: a state saved by an older firmware has a rest as long as the setting
        _state.cooldownS = _store.GetI64(kKeyCdLen, cdLen) && cdLen >= 0 ? static_cast<uint32_t>(cdLen) : _config.cooldownS;
        if (_store.GetI64(kKeyLastRun, lastRun) && lastRun >= 0) _state.lastRunS = static_cast<uint32_t>(lastRun);
        if (_store.GetI64(kKeyLastRest, lastRest) && lastRest >= 0) _state.lastRestS = static_cast<uint32_t>(lastRest);

        if (isOn != 0)
        {
            // The pump was running when power was lost: it counts as stopped now.
            if (_clock.IsSynced()) _state.timeStampOff = _clock.NowS();
            Persist();
        }
    }

    PumpMode PumpController::Mode() const
    {
        return PumpModeOf(_state);
    }

    void PumpController::SetConfig(const PumpConfig& config)
    {
        _config = config;
    }

    void PumpController::Update(const AutoStart autoStart)
    {
        IFloatSwitch* const low = Low();
        IFloatSwitch* const high = High();

        if (_dryLatched)
        {
            Fail(PumpFault::PumpDry);       // not cleared by itself: a person has to look at the pump
            return;
        }

        if (!_clock.IsSynced())
        {
            Fail(PumpFault::NoTime);
            return;
        }

        if (_levelLost)
        {
            Fail(PumpFault::NoLevel);
            return;
        }

        // A sensor whose state is not confirmed yet (just started): nothing happens until it is. The relay is already off.
        // The same when a sensor is lost later (the device that has it cannot be reached): a pump that is running is stopped,
        // because nothing can tell any more when the tank is full. It runs again by itself once the sensors are back.
        if ((low != nullptr && !low->IsKnown()) || (high != nullptr && !high->IsKnown()))
        {
            if (_state.isOn)
            {
                _log.Log(LogLevel::Warn, kTag, "A level sensor is not available: stopping the pump");
                Stop(_clock.NowS());
            }
            return;
        }

        // What the sensors read; empty for a sensor the device does not have (no value is invented for it).
        std::optional<bool> lowWet, highWet;
        if (low != nullptr) lowWet = low->IsDetectingWater();
        if (high != nullptr) highWet = high->IsDetectingWater();

        if (lowWet.has_value() && highWet.has_value() && *highWet && !*lowWet)
        {
            Fail(PumpFault::SensorInconsistent);
            return;
        }

        if (_state.fault != PumpFault::None)
        {
            _log.Log(LogLevel::Info, kTag, "Fault cleared");
            _state.fault = PumpFault::None;
        }

        const int64_t now = _clock.NowS();

        if (_state.isOnCooldown && now - _state.timeStampCooldown >= static_cast<int64_t>(_state.cooldownS))
        {
            _log.Log(LogLevel::Info, kTag, "Cooldown finished");
            _state.isOnCooldown = false;
            Persist();
        }

        if (_state.isOn)
        {
            if (highWet.has_value() && *highWet)
            {
                _log.Log(LogLevel::Info, kTag, "High level reached, stopping");
                Stop(now);
            }
            else if (now - _state.timeStampOn >= static_cast<int64_t>(_config.maxOnTimeS))
            {
                _log.Log(LogLevel::Warn, kTag, "Max on-time reached, stopping and cooling down");
                Stop(now);                  // a run of the maximum time earns the whole rest
            }
        }
        else if (autoStart == AutoStart::Allow && lowWet.has_value() && highWet.has_value() && !_state.isOnCooldown && !*lowWet)
        {
            (void)Request(true); // may be refused (e.g. too soon); retried on the next Update
        }
    }

    PumpResult PumpController::Request(const bool on)
    {
        IFloatSwitch* const low = Low();
        IFloatSwitch* const high = High();

        if (!on)
        {
            if (!_state.isOn) return PumpResult::Ok;

            const int64_t now = _clock.NowS();
            if (now - _state.timeStampOn < static_cast<int64_t>(_config.minRunTimeS)) return PumpResult::TooSoon;

            Stop(now);
            return PumpResult::Ok;
        }

        if (_state.fault != PumpFault::None || !_clock.IsSynced()) return PumpResult::Fault;
        if ((low != nullptr && !low->IsKnown()) || (high != nullptr && !high->IsKnown())) return PumpResult::Fault;   // sensors not confirmed yet
        if (_state.isOnCooldown && _clock.NowS() - _state.timeStampCooldown < static_cast<int64_t>(_state.cooldownS)) return PumpResult::Cooldown;
        if (high != nullptr && high->IsDetectingWater()) return PumpResult::HighLevel;
        if (_state.isOn) return PumpResult::Ok;

        const int64_t now = _clock.NowS();
        if (_state.timeStampOff != 0 && now - _state.timeStampOff < static_cast<int64_t>(_config.minRestartIntervalS))
            return PumpResult::TooSoon;

        Start(now);
        return PumpResult::Ok;
    }

    void PumpController::ProofFailed()
    {
        if (!_state.isOn) return;

        const int64_t now = _clock.IsSynced() ? _clock.NowS() : 0;
        ++_dryFails;
        Stop(now);                          // a safety stop: not held back by the minimum run time

        if (_dryFails >= kDryAttemptsBeforeLatch)
        {
            _dryLatched = true;
            _state.fault = PumpFault::PumpDry;
            _log.Log(LogLevel::Error, kTag, "Fault: the water did not rise three times in a row (PUMP_DRY): the pump stays off until a person clears it");
        }
        else
        {
            // This rest is the one for a pump that did not move water, not the one the run earned: a minute, then the whole cooldown.
            _state.isOnCooldown = true;
            _state.timeStampCooldown = now;
            _state.cooldownS = _dryFails == 1 ? kDryRetryWaitS : _config.cooldownS;
            _log.Log(LogLevel::Warn, kTag, _dryFails == 1 ? "The water did not rise: stopped, trying again in a minute"
                                                          : "The water did not rise again: stopped, resting for the whole cooldown");
        }
        Persist();
    }

    void PumpController::ProofPassed()
    {
        if (_dryFails == 0) return;
        _dryFails = 0;
        Persist();
    }

    bool PumpController::ClearDryFault()
    {
        if (!_dryLatched) return false;

        _dryLatched = false;
        _dryFails = 0;
        _state.fault = PumpFault::None;
        _log.Log(LogLevel::Info, kTag, "Fault PUMP_DRY cleared by a person");
        Persist();
        return true;
    }

    void PumpController::Lockout(const uint32_t seconds)
    {
        const int64_t now = _clock.IsSynced() ? _clock.NowS() : 0;
        _log.Log(LogLevel::Warn, kTag, "Pump locked out");

        if (_state.isOn) Stop(now);
        else _relay.Set(false);

        _state.isOnCooldown = true;                 // this rest is the given time, not the one the run earned
        _state.timeStampCooldown = now;
        _state.cooldownS = seconds;
        Persist();
    }

    void PumpController::Start(const int64_t now)
    {
        _relay.Set(true);
        _state.lastRestS = _state.timeStampOff != 0 && now > _state.timeStampOff ? static_cast<uint32_t>(now - _state.timeStampOff) : 0;
        _state.isOn = true;
        _state.timeStampOn = now;
        _log.Log(LogLevel::Info, kTag, "Pump ON");
        Persist();
    }

    void PumpController::Stop(const int64_t now)
    {
        _relay.Set(false);
        _state.isOn = false;
        _state.timeStampOff = now;
        _state.lastRunS = now > _state.timeStampOn ? static_cast<uint32_t>(now - _state.timeStampOn) : 0;
        const uint32_t rest = RestAfterRunS(_state.lastRunS, _config.maxOnTimeS, _config.cooldownS);
        if (rest > 0)
        {
            _state.isOnCooldown = true;
            _state.timeStampCooldown = now;
            _state.cooldownS = rest;
        }
        _log.Log(LogLevel::Info, kTag, "Pump OFF");
        Persist();
    }

    void PumpController::Fail(const PumpFault reason)
    {
        _relay.Set(false);

        const bool wasOn = _state.isOn;
        if (wasOn)
        {
            _state.isOn = false;
            if (_clock.IsSynced()) _state.timeStampOff = _clock.NowS();
        }

        if (_state.fault != reason)
        {
            _state.fault = reason;
            _log.Log(LogLevel::Error, kTag, reason == PumpFault::NoTime ? "Fault: clock not synced"
                                          : reason == PumpFault::NoLevel ? "Fault: no water level for too long"
                                          : reason == PumpFault::PumpDry ? "Fault: PUMP_DRY, the water did not rise (latched)"
                                                                         : "Fault: inconsistent level sensors");
        }

        if (wasOn) Persist();
    }

    void PumpController::Persist()
    {
        const bool ok = _store.SetI64(kKeyIsOn, _state.isOn ? 1 : 0) &&
                        _store.SetI64(kKeyCooldown, _state.isOnCooldown ? 1 : 0) &&
                        _store.SetI64(kKeyOn, _state.timeStampOn) &&
                        _store.SetI64(kKeyOff, _state.timeStampOff) &&
                        _store.SetI64(kKeyCdAt, _state.timeStampCooldown) &&
                        _store.SetI64(kKeyCdLen, _state.cooldownS) &&
                        _store.SetI64(kKeyLastRun, _state.lastRunS) &&
                        _store.SetI64(kKeyLastRest, _state.lastRestS) &&
                        _store.SetI64(kKeyDryFails, _dryFails) &&
                        _store.SetI64(kKeyDryLatch, _dryLatched ? 1 : 0) &&
                        _store.Commit();

        if (!ok) _log.Log(LogLevel::Error, kTag, "Failed to persist state");
    }
}
