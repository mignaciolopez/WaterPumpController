#pragma once

#include <cstdint>
#include <optional>

#include "core/ports/IClock.h"
#include "core/ports/IFloatSwitch.h"
#include "core/ports/ILog.h"
#include "core/ports/IStore.h"
#include "core/ports/ISwitch.h"

namespace CE::Core
{
    enum class PumpMode : uint8_t
    {
        Idle,
        Running,
        Cooldown,
        Fault
    };

    enum class PumpFault : uint8_t
    {
        None,
        NoTime,             // clock is not synced
        SensorInconsistent, // high sensor wet while low sensor dry
        NoLevel,            // the level mode has had no water level for levelLostStopS
        PumpDry             // the pump ran three times in a row and the water did not rise: stays until a person clears it (ClearDryFault)
    };

    enum class PumpResult : uint8_t
    {
        Ok,
        Fault,
        Cooldown,
        HighLevel,
        TooSoon
    };

    struct PumpConfig
    {
        uint32_t minRunTimeS         = 10;       // minimum time ON before a manual/level stop is accepted
        uint32_t minRestartIntervalS = 10;       // minimum time between OFF and the next ON
        uint32_t maxOnTimeS          = 20 * 60;  // longest continuous run before forced OFF + cooldown
        uint32_t cooldownS           = 60 * 60;  // the longest rest: after a run of maxOnTimeS (shorter runs rest less, see RestAfterRunS)
    };

    struct PumpState
    {
        bool      isOn              = false;
        bool      isOnCooldown      = false;
        PumpFault fault             = PumpFault::None;
        int64_t   timeStampOn       = 0;
        int64_t   timeStampOff      = 0;
        int64_t   timeStampCooldown = 0;
        uint32_t  cooldownS         = 0;   // how long the current rest lasts, from timeStampCooldown
        uint32_t  lastRunS          = 0;   // how long the pump ran the last time it was on
        uint32_t  lastRestS         = 0;   // how long it was off before that run (0 = unknown)
    };

    /// The rest the pump gets after a run: 0 for no run, the whole `cooldownS` for a run of `maxOnTimeS` or more, and a smooth
    /// curve between them (smoothstep: gentle for short runs, steepest around half of the maximum).
    inline uint32_t RestAfterRunS(const uint32_t runS, const uint32_t maxOnTimeS, const uint32_t cooldownS)
    {
        if (maxOnTimeS == 0 || cooldownS == 0 || runS == 0) return 0;
        if (runS >= maxOnTimeS) return cooldownS;
        const double x = static_cast<double>(runS) / static_cast<double>(maxOnTimeS);
        return static_cast<uint32_t>(static_cast<double>(cooldownS) * x * x * (3.0 - 2.0 * x));      // whole seconds, rounded down
    }

    /// Mode derived from a state snapshot (faults take priority, then running, then cooldown).
    inline PumpMode PumpModeOf(const PumpState& state)
    {
        if (state.fault != PumpFault::None) return PumpMode::Fault;
        if (state.isOn) return PumpMode::Running;
        if (state.isOnCooldown) return PumpMode::Cooldown;
        return PumpMode::Idle;
    }

    /// Owns all pump safety rules. Call Begin() once, then Update() periodically.
    ///
    /// Rules:
    ///  - No rapid cycling: a start is refused within minRestartIntervalS of the last stop,
    ///    and a normal stop request is refused within minRunTimeS of the last start.
    ///  - Starting is also refused during fault, cooldown or high water level.
    ///  - Safety stops (high level, max on-time, faults) always act immediately.
    ///  - No synced clock, or inconsistent level sensors, turn the pump off (Fault).
    ///    Faults clear on their own once the cause is gone. Cooldown survives faults.
    class PumpController
    {
    public:
        /// The level sensors are optional (nullptr = the device has none). Without both of them the pump cannot start by
        /// itself, only by request; with the high sensor alone it can still be stopped by it.
        PumpController(ISwitch& relay, IFloatSwitch* lowSensor, IFloatSwitch* highSensor,
                       IClock& clock, IStore& store, ILog& log, PumpConfig config = {});

        /// Forces the relay off and restores persisted state.
        void Begin();

        /// Whether Update() may start the pump on its own when the low sensor is dry.
        enum class AutoStart : uint8_t { Allow, Inhibit };

        /// Evaluates sensors and timers; starts/stops the pump as needed.
        /// Safety stops are applied regardless of `autoStart`.
        void Update(AutoStart autoStart = AutoStart::Allow);

        /// Manual/level command. Returns why it was refused (TooSoon, Cooldown, ...).
        PumpResult Request(bool on);

        /// Switches the pump off now (even before the minimum run time) and keeps it off for `seconds`,
        /// whatever the configured cooldown is. Used before a firmware update. The lockout survives a restart.
        void Lockout(uint32_t seconds);

        /// The test that the water rises after a start failed (see PumpProof). The pump is stopped now. The first time in a row it rests for kDryRetryWaitS,
        /// the second for the whole cooldown (`cooldownS`), and the third time the fault PumpDry is latched: it survives a restart and only
        /// ClearDryFault ends it.
        void ProofFailed();

        /// The water rose: the failures in a row start again from none.
        void ProofPassed();

        /// A person has looked at the pump: ends the latched fault PumpDry and forgets the failures. False when there was none.
        bool ClearDryFault();

        static constexpr uint32_t kDryRetryWaitS = 60;
        static constexpr uint32_t kDryAttemptsBeforeLatch = 3;

        /// Changes which level sensors the pump uses (nullptr = none). For sensors that live on another device, which
        /// can be set or cleared while running.
        void SetSensors(IFloatSwitch* lowSensor, IFloatSwitch* highSensor)
        {
            _low = lowSensor;
            _high = highSensor;
        }

        /// False = the XKC sensors are ignored altogether (the level drives the pump): they neither start nor stop it.
        void SetSensorsEnabled(const bool enabled) { _sensorsEnabled = enabled; }

        /// Both XKC sensors exist and their states are known.
        [[nodiscard]] bool SensorsReady() const { return _low != nullptr && _high != nullptr && _low->IsKnown() && _high->IsKnown(); }

        void SetConfig(const PumpConfig& config);

        /// The level mode has had no level for too long (its owner decides): until it says false again the pump is in the fault NoLevel (off, and a
        /// start is refused). It clears by itself.
        void SetLevelLost(const bool lost) { _levelLost = lost; }

        [[nodiscard]] const PumpState& State() const { return _state; }
        [[nodiscard]] PumpMode Mode() const;

    private:
        void Start(int64_t now);
        void Stop(int64_t now);
        void Fail(PumpFault reason);
        void Persist();

    private:
        static constexpr const char* kTag = "PumpController";

        ISwitch& _relay;
        IFloatSwitch* _low;     // may be nullptr
        IFloatSwitch* _high;    // may be nullptr
        bool _sensorsEnabled = true;

        [[nodiscard]] IFloatSwitch* Low() const { return _sensorsEnabled ? _low : nullptr; }
        [[nodiscard]] IFloatSwitch* High() const { return _sensorsEnabled ? _high : nullptr; }
        IClock& _clock;
        IStore& _store;
        ILog& _log;

        PumpConfig _config;
        PumpState _state;
        bool _levelLost = false;
        uint32_t _dryFails = 0;        // failed tests in a row (kept in flash)
        bool _dryLatched = false;      // PumpDry, until a person clears it (kept in flash)
    };
}
