#include "core/Tank.h"

#include <algorithm>

namespace CE::Core
{
    Tank::Tank(PumpController* pump, IClock& clock, const Settings& settings)
        : _pump(pump), _clock(clock), _settings(settings), _filter(settings.medianWindow)
    {
    }

    bool Tank::AddRule(const IRule& rule)
    {
        if (_ruleCount >= kMaxRules) return false;

        _rules[_ruleCount++] = &rule;
        return true;
    }

    void Tank::OnDistanceSample(const float distanceCm)
    {
        _filter.SetWindow(_settings.medianWindow);
        _filter.Add(distanceCm);
    }

    void Tank::OnDistanceFailure()
    {
        _filter.Reset();
    }

    float Tank::LevelCm() const
    {
        if (!HasLevel()) return 0.0f;
        if (_external.present) return std::clamp(_external.cm, 0.0f, MaxLevelCm());
        return LevelFromDistanceCm(_filter.Median(), _settings, _range);
    }

    void Tank::Update()
    {
        _filter.SetWindow(_settings.medianWindow);
        if (_pump == nullptr) return;   // no pump: only the level is kept

        _pump->SetConfig(PumpConfigFrom(_settings));
        // The Water level mode runs on the level alone: with none for too long the pump is in a fault. (In XKC and Level the XKC sensors still
        // work, and the level missing is only shown by the light.)
        _pump->SetLevelLost(_settings.pumpMode == PumpDrive::Level && LevelLost());

        const bool timeValid = _clock.IsSynced();
        const RuleContext context{_settings, HasLevel(), LevelCm(), _pump->State().isOn, timeValid,
                                  timeValid ? _clock.LocalHour() : 0, MaxLevelCm()};

        bool veto = false, wantOn = false, wantOff = false;
        for (size_t i = 0; i < _ruleCount; ++i)
        {
            switch (_rules[i]->Evaluate(context))
            {
                case RuleAction::VetoOn:  veto = true;    break;
                case RuleAction::WantOn:  wantOn = true;  break;
                case RuleAction::WantOff: wantOff = true; break;
                case RuleAction::NoOpinion: break;
            }
        }

        // What drives the pump (the setting pumpMode). The XKC sensors drive it in the XKC mode and in XKC and Level; in the
        // Level mode they are ignored altogether; by hand they only stop it (the high sensor).
        const int32_t drive = _settings.pumpMode;
        const bool xkcDrives = drive == PumpDrive::Xkc || drive == PumpDrive::XkcAndLevel;
        const bool levelModes = drive == PumpDrive::Level || drive == PumpDrive::XkcAndLevel;
        const bool sensorsReady = _pump->SensorsReady();
        const bool useSensors = drive == PumpDrive::Level ? false : drive == PumpDrive::XkcAndLevel ? sensorsReady : true;
        _pump->SetSensorsEnabled(useSensors);

        const bool night = timeValid && IsNightHour(_clock.LocalHour(), _settings.nightStartHour, _settings.nightEndHour);
        const bool nightBlocked = night && _settings.pumpAtNight == 0;
        // In XKC and Level the level and the XKC sensors work together: either one stops the pump, either one starts it by day, and
        // at night the XKC low sensor only starts it when the level is also at or below the critical level.
        const bool together = drive == PumpDrive::XkcAndLevel;
        const bool nightNeedsLevel = together && night && (!HasLevel() || LevelCm() > CriticalLevelCm());
        const bool xkcMayStart = xkcDrives && useSensors && !nightBlocked && !nightNeedsLevel;
        _pump->Update(veto || !xkcMayStart ? PumpController::AutoStart::Inhibit : PumpController::AutoStart::Allow);

        if (levelModes)
        {
            LevelLimits limits{MaxLevelCm() * StopPercent() / 100.0f, MinLevelCm(), true};
            if (together)
            {
                // The heights of the XKC sensors (cm from the bottom) are the stop and the day start levels; the setting rules
                // keep them set in this mode (0 only before they are: the percent and the minimum level are used then).
                if (_settings.xkcHighCm > 0) limits.stopAt = static_cast<float>(_settings.xkcHighCm);
                if (_settings.xkcLowCm > 0) limits.dayStartAt = static_cast<float>(_settings.xkcLowCm);
                limits.levelStartsAtNight = !useSensors;        // with the XKC sensors there, the night start needs both
            }
            DriveByLevel(limits, night, timeValid ? _clock.NowS() : 0);
        }
        else ResetLevelTimers();

        // Refusals (too soon, cooldown, ...) are fine: the rules ask again on the next Update.
        if (wantOff) (void)_pump->Request(false);
        else if (_rulesMayStart && wantOn && !veto) (void)_pump->Request(true);
    }

    void Tank::DriveByLevel(const LevelLimits& limits, const bool night, const int64_t now)
    {
        const bool pumpOn = _pump->State().isOn;

        if (!HasLevel())
        {
            // A level that stays missing stops a running pump after levelLostStopS: it is not a reason to stop at once (a
            // glitch, a sensor node answering late), but the pump must not run blind for long.
            _startHeldSince = _stopHeldSince = 0;                // a missing reading breaks "held"
            if (!pumpOn) { _levelLostSince = 0; return; }
            if (_levelLostSince == 0) _levelLostSince = std::max<int64_t>(1, now);
            else if (now - _levelLostSince >= _settings.levelLostStopS) (void)_pump->Request(false);
            return;
        }

        _levelLostSince = 0;

        // A level reading starts or stops the pump only after it has held, without a break, for levelConfirmS seconds: a
        // wave or a single odd reading must not switch it.
        const auto held = [&](int64_t& since, const bool condition) {
            if (!condition) { since = 0; return false; }
            if (since == 0) since = std::max<int64_t>(1, now);
            return now - since >= _settings.levelConfirmS;
        };

        const float level = LevelCm();
        if (pumpOn)
        {
            _startHeldSince = 0;
            if (held(_stopHeldSince, level >= limits.stopAt)) (void)_pump->Request(false);
            return;
        }

        _stopHeldSince = 0;
        const float startAt = night ? CriticalLevelCm() : limits.dayStartAt;
        const bool mayStart = !(night && (_settings.pumpAtNight == 0 || !limits.levelStartsAtNight));
        if (held(_startHeldSince, mayStart && level <= startAt)) (void)_pump->Request(true);
    }
}
