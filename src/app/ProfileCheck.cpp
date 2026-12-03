#include "app/ProfileCheck.h"

#include <map>

#include "core/RemoteConfig.h"

namespace CE::App
{
    namespace
    {
        struct PinUse
        {
            uint8_t pin;
            const char* what;
        };
    }

    ProfileReport CheckProfile(const Profile& p)
    {
        ProfileReport report;

        // A pump needs the clock for its limits (maximum run, rest times), and the clock comes from the internet.
        if (HasPump(p) && !p.network)
            report.errors.push_back("a pump needs the network: its limits use the clock, which comes from the internet");

        if (HasDistance(p) && (p.distanceRxPin == kNoPin || p.distanceTxPin == kNoPin))
            report.errors.push_back("the distance sensor needs both its RX and its TX pin");

        if (HasWeather(p) && p.weatherPin == kNoPin)
            report.errors.push_back("the weather sensor needs its data pin");

        if (p.remoteSensors && !p.network)
            report.errors.push_back("taking data from a sensor node needs the network");

        if (p.network && p.httpPort == 0)
            report.errors.push_back("the network needs an HTTP port");

        if (p.hostname != nullptr && p.hostname[0] != '\0' && !Core::IsValidHostname(p.hostname))
            report.errors.push_back("the hostname must be 1 to 63 letters, digits or hyphens (not starting or ending with a hyphen)");

        if (HasBattery(p) && !(p.batteryDividerRatio >= 1.0f))
            report.errors.push_back("the battery divider ratio must be 1 or more ((R1 + R2) / R2)");

        if (p.cpuMhz != 0 && p.cpuMhz != 80 && p.cpuMhz != 160 && p.cpuMhz != 240)
            report.errors.push_back("the CPU speed must be 0 (the default), 80, 160 or 240 MHz");

        // One pin, one job.
        std::vector<PinUse> uses;
        const auto add = [&uses](const uint8_t pin, const char* what) {
            if (pin != kNoPin) uses.push_back({pin, what});
        };
        add(p.pumpRelayPin, "the pump relay");
        add(p.xkcLowPin, "the low XKC sensor");
        add(p.xkcHighPin, "the high XKC sensor");
        add(p.batteryPin, "the battery");
        if (HasDistance(p))
        {
            add(p.distanceRxPin, "the distance sensor RX");
            add(p.distanceTxPin, "the distance sensor TX");
        }
        if (HasWeather(p)) add(p.weatherPin, "the weather sensor");
        add(p.ledRedPin, "the red LED");
        add(p.ledGreenPin, "the green LED");
        add(p.ledBluePin, "the blue LED");

        std::map<uint8_t, const char*> seen;
        for (const PinUse& use : uses)
        {
            const auto found = seen.find(use.pin);
            if (found != seen.end())
                report.errors.push_back("GPIO " + std::to_string(use.pin) + " is used by " + found->second + " and by " + use.what);
            else
                seen[use.pin] = use.what;
        }

        // Allowed, but worth saying.
        if (HasXkcLow(p) != HasXkcHigh(p))
            report.warnings.push_back(HasPump(p) ? "only one XKC sensor: the pump cannot run by itself, only by hand (the high sensor alone still stops it)"
                                                 : "only one XKC sensor");
        if (HasPump(p) && !HasXkcLow(p) && !HasXkcHigh(p))
            report.warnings.push_back("a pump without level sensors can only be started and stopped by hand");
        if (!p.network && !HasPump(p))
            report.warnings.push_back("no network and no pump: nothing can be read or controlled, only the LED shows something");

        return report;
    }
}
