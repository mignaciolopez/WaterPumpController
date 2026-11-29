#pragma once

namespace CE::Core
{
    /// A controllable on/off output (relay, valve...).
    class ISwitch
    {
    public:
        virtual ~ISwitch() = default;

        /// The device's own name, used in its log lines.
        virtual const char* Name() const = 0;

        virtual void Set(bool on) = 0;
        virtual bool IsOn() const = 0;
    };
}
