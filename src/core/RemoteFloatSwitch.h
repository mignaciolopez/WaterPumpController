#pragma once

#include <string>

#include "core/RemoteSensors.h"
#include "core/ports/IFloatSwitch.h"

namespace CE::Core
{
    /// An XKC level sensor that lives on the sensor node. Its state is the one the node reported last, and it counts as
    /// unknown whenever that answer is missing, too old, or says the sensor is not confirmed there: so the pump never
    /// acts on a state it cannot trust. IsDetectingWater() is only meaningful while IsKnown() is true.
    class RemoteFloatSwitch final : public IFloatSwitch
    {
    public:
        enum class Which : uint8_t { Low, High };

        RemoteFloatSwitch(const RemoteSensors& remote, const Which which, std::string name)
            : _remote(remote), _which(which), _name(std::move(name))
        {
        }

        [[nodiscard]] const char* Name() const override { return _name.c_str(); }

        [[nodiscard]] bool IsKnown() const override
        {
            if (!_remote.Fresh()) return false;
            const RemoteXkcState state = StateOf(_remote.Get());
            return state.present && state.known;
        }

        [[nodiscard]] bool IsWaterApproaching() const override
        {
            if (!IsKnown()) return false;
            return StateOf(_remote.Get()).approaching;
        }

        [[nodiscard]] bool IsWaterLeaving() const override
        {
            if (!IsKnown()) return false;
            return StateOf(_remote.Get()).leaving;
        }

        [[nodiscard]] bool IsDetectingWater() const override { return StateOf(_remote.Get()).detecting; }

    private:
        [[nodiscard]] RemoteXkcState StateOf(const RemoteSnapshot& snapshot) const { return _which == Which::Low ? snapshot.low : snapshot.high; }

        const RemoteSensors& _remote;
        Which _which;
        std::string _name;
    };
}
