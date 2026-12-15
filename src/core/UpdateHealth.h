#pragma once

#include <cstdint>

namespace CE::Core
{
    /// Why a freshly installed firmware was judged unhealthy. The number is stored, so do not renumber.
    enum class HealthFailure : uint8_t
    {
        None = 0,
        NoWifi = 1,         // WiFi never connected
        NoClock = 2,        // the clock never synchronized
        WifiLost = 3,       // WiFi connected, then stayed down
        LoopStalled = 4,    // the control task stopped running
        LowMemory = 5,      // free memory fell too low
        Crashed = 6         // it restarted before it passed (decided by the bootloader, not by UpdateHealth)
    };

    const char* HealthFailureText(HealthFailure failure);

    struct HealthConfig
    {
        uint32_t testSeconds = 120;          // a new firmware must run this long, healthy, to be kept
        uint32_t connectDeadlineS = 60;      // WiFi and the clock must be up by then
        uint32_t wifiLostLimitS = 30;        // longest WiFi outage tolerated after it first connected
        uint32_t loopStallLimitS = 10;       // longest time the control task may go without running
        uint32_t minFreeHeap = 30000;        // bytes
    };

    struct HealthInputs
    {
        bool wifiUp = false;
        bool clockSynced = false;
        uint32_t loopStalledS = 0;           // seconds since the control task last ran
        uint32_t freeHeap = 0;
    };

    enum class HealthResult : uint8_t { Testing, Healthy, Failed };

    struct HealthVerdict
    {
        HealthResult result = HealthResult::Testing;
        HealthFailure failure = HealthFailure::None;
    };

    /// The test a new firmware takes after an over-the-air update: call Tick() once a second.
    /// Healthy means it kept running for testSeconds with WiFi, the clock and the control task all fine.
    class UpdateHealth
    {
    public:
        explicit UpdateHealth(HealthConfig config = {}) : _config(config) {}

        HealthVerdict Tick(const HealthInputs& inputs);

        /// Seconds until the test would pass if nothing goes wrong (0 when it is over).
        [[nodiscard]] uint32_t SecondsLeft() const { return _elapsed >= _config.testSeconds ? 0 : _config.testSeconds - _elapsed; }

    private:
        HealthConfig _config;
        uint32_t _elapsed = 0;
        uint32_t _wifiDownS = 0;
        bool _wifiWasUp = false;
        bool _clockWasSynced = false;
    };
}
