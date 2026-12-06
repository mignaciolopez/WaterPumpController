#include "core/PumpProof.h"

namespace CE::Core
{
    void PumpProof::PumpStarted()
    {
        _active = _readings > 0 && _haveBaseline;
        _seen = 0;
    }

    PumpProof::Verdict PumpProof::OnLevel(const float cm)
    {
        if (!_active)
        {
            _baselineTenths = Tenth(cm);
            _haveBaseline = true;
            return Verdict::Waiting;
        }

        ++_seen;
        if (Tenth(cm) > _baselineTenths)
        {
            _active = false;
            return Verdict::Passed;
        }
        if (_seen >= _readings)
        {
            _active = false;
            return Verdict::Failed;
        }
        return Verdict::Waiting;
    }
}
