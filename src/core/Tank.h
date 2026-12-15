#pragma once

#include <cstddef>

#include "core/LevelFilter.h"
#include "core/PumpController.h"
#include "core/Settings.h"
#include "core/ports/IClock.h"
#include "core/rules/Rules.h"

namespace CE::Core
{
    /// One tank: a distance sensor (via its samples), a pump and the rules deciding when to pump.
    /// Call OnDistanceSample/OnDistanceFailure as readings arrive, and Update() periodically.
    class Tank
    {
    public:
        static constexpr size_t kMaxRules = 8;

        /// `pump` may be nullptr: a device without a pump still measures the level.
        Tank(PumpController* pump, IClock& clock, const Settings& settings);

        /// Adds a rule. Returns false if the rule list is full. The rule must outlive the Tank.
        [[nodiscard]] bool AddRule(const IRule& rule);

        /// A valid distance reading (cm from the sensor down to the water).
        void OnDistanceSample(float distanceCm);

        /// A failed reading: the level becomes unknown until the window refills.
        void OnDistanceFailure();

        void Update();

        /// Float switches are the primary control: by default rules can veto starts and request
        /// stops, but a rule's WantOn is ignored. Enable to let rules start the pump too.
        void SetRulesMayStart(const bool enabled) { _rulesMayStart = enabled; }

        [[nodiscard]] bool HasLevel() const { return _external.present ? _external.valid : _filter.Ready(); }
        [[nodiscard]] float LevelCm() const;

        /// What the distance sensor can measure (its hardware limits); the level and its maximum depend on them.
        void SetSensorRange(const SensorRange& range) { _range = range; }
        [[nodiscard]] float MaxLevelCm() const { return _external.present && _external.maxCm > 0.0f ? _external.maxCm : CE::Core::MaxLevelCm(_settings, _range); }

        /// A level taken from another device (the sensor node) when this one has no distance sensor. `present` false = none.
        /// `valid` false = the node does not answer: the level is unknown.
        /// `minCm`, `criticalCm` and `stopPercent` (0 = the node did not say) are the node's levels for this tank: used instead of
        /// the settings of this device, whose levels are for a tank it has no sensor in.
        void SetExternalLevel(const bool present, const bool valid, const float cm, const float maxCm, const float minCm = 0.0f,
                              const float criticalCm = 0.0f, const float stopPercent = 0.0f)
        {
            _external = {present, valid, cm, maxCm, minCm, criticalCm, stopPercent};
        }

        /// The levels the level modes work with: the sensor node's when the level comes from one, else this device's settings.
        [[nodiscard]] float MinLevelCm() const { return _external.present && _external.stopPercent > 0.0f ? _external.minCm : static_cast<float>(_settings.minLevelCm); }
        [[nodiscard]] float CriticalLevelCm() const { return _external.present && _external.stopPercent > 0.0f ? _external.criticalCm : static_cast<float>(_settings.criticalLevelCm); }
        [[nodiscard]] float StopPercent() const { return _external.present && _external.stopPercent > 0.0f ? _external.stopPercent : static_cast<float>(_settings.levelStopPercent); }

        /// For how long (seconds) the level has been missing while this device expects one (it has the sensor, or its sensor node has): the
        /// composition root counts it on a clock that does not need the time of day, and says it here. 0 when there is a level.
        void SetLevelMissingS(const uint32_t seconds) { _levelMissingS = seconds; }

        /// The level has been missing for levelLostStopS seconds or more: in the Water level mode a fault, in every mode a sensor with no data.
        [[nodiscard]] bool LevelLost() const { return _levelMissingS >= static_cast<uint32_t>(_settings.levelLostStopS); }

        /// Median of the distance readings (cm). Only valid when HasLevel().
        [[nodiscard]] float MedianDistanceCm() const { return _filter.Median(); }

    private:
        struct ExternalLevel
        {
            bool present = false;
            bool valid = false;
            float cm = 0.0f;
            float maxCm = 0.0f;
            float minCm = 0.0f;
            float criticalCm = 0.0f;
            float stopPercent = 0.0f;
        };

        /// Where the level stops the pump, where it starts it by day, and whether it may start it at night (at the critical level).
        struct LevelLimits
        {
            float stopAt;
            float dayStartAt;
            bool levelStartsAtNight;
        };

        /// The level modes: starts and stops the pump by the level, and stops it when the level has been lost for too long.
        void DriveByLevel(const LevelLimits& limits, bool night, int64_t now);

        PumpController* _pump;
        ExternalLevel _external;
        uint32_t _levelMissingS = 0;
        int64_t _levelLostSince = 0;   // when the level went missing while the pump was running; 0 = not missing
        int64_t _startHeldSince = 0;   // since when the level has been low enough to start (0 = not holding)
        int64_t _stopHeldSince = 0;    // since when the level has been high enough to stop (0 = not holding)

        void ResetLevelTimers() { _levelLostSince = _startHeldSince = _stopHeldSince = 0; }
        IClock& _clock;
        const Settings& _settings;
        LevelFilter _filter;
        SensorRange _range;
        const IRule* _rules[kMaxRules] = {};
        size_t _ruleCount = 0;
        bool _rulesMayStart = false;
    };
}
