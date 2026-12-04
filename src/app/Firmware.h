#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <cstdint>
#include <optional>

#include "adapters/actuators/RelaySwitch.h"
#include "adapters/net/CommandQueue.h"
#include "adapters/net/HttpServer.h"
#include "adapters/actuators/RgbLed.h"
#include "adapters/net/OtaApi.h"
#include "adapters/net/RemoteClient.h"
#include "core/ConfirmedFloatSwitch.h"
#include "core/RemoteConfig.h"
#include "core/RemoteFloatSwitch.h"
#include "core/RemoteSensors.h"
#include "core/RemoteSettings.h"
#include "core/UpdateHealth.h"
#include "core/WifiConfig.h"
#include "adapters/net/RestApi.h"
#include "adapters/net/WebUi.h"
#include "adapters/net/SnapshotCache.h"
#include "adapters/net/WebSocketServer.h"
#include "adapters/platform/EspLog.h"
#include "adapters/platform/EspPasswordHasher.h"
#include "core/Auth.h"
#include "adapters/platform/LogCapture.h"
#include "adapters/platform/EspRestarter.h"
#include "adapters/platform/SntpClock.h"
#include "adapters/platform/WifiNetwork.h"
#include "adapters/sensors/A02YYUW_PWM.h"
#include "adapters/sensors/A02YYUW_UART.h"
#include "adapters/sensors/AdcBattery.h"
#include "adapters/sensors/DHTDevice.h"
#include "adapters/sensors/XKC_Y23.h"
#include "adapters/storage/NvsStore.h"
#include "core/HostnameConfig.h"
#include "core/Pace.h"
#include "app/Controller.h"
#include "app/Profile.h"
#include "core/NetworkWatchdog.h"

namespace CE::App
{
    /// Composition root: builds the adapters, hands them to the Controller and runs three tasks.
    ///
    ///  - control task:  owns every core object (pump, tank, settings). Drains the sensor and command
    ///                   queues, runs the logic, publishes events.
    ///  - sensor task:   measures the distance (blocking) and passes samples through a queue.
    ///  - network task:  pings the gateway (blocking) and reconnects / restarts when needed.
    /// The tasks share nothing except the queues and a few atomics.
    class Firmware
    {
    public:
        explicit Firmware(const Profile& profile);

        Firmware(const Firmware&) = delete;
        Firmware& operator=(const Firmware&) = delete;

        /// Initializes hardware and starts the tasks. Returns false if something essential failed.
        [[nodiscard]] bool Begin();

    private:
        static void ControlTask(void* self);
        static void SensorTask(void* self);
        static void NetworkTask(void* self);

        void ControlLoop();
        void SensorLoop();
        void NetworkLoop();

        void ShareSettings();
        void UpdateSnapshot();
        Core::DeviceInfo ReadDeviceInfo();
        bool PrepareForUpdate();
        bool BeginNetwork();
        uint32_t StartupGraceMs();

        // The sensor node's address, changed from the web page: the HTTP task hands it over, the control task switches to it.
        Core::ErrorCode RequestRestart();
        Core::ErrorCode ApplyRemote(const std::string& address);
        Core::ErrorCode ApplyHostname(const std::string& hostname);
        void ApplyCpuSpeed();
        Core::RemoteStatus ReadRemoteStatus();
        void UpdatePace();
        void StepRemote();

        // WiFi changed from the web page: the HTTP task hands it over, the control task tries it.
        Core::ErrorCode ApplyWifi(const Core::WifiCredentials& credentials);
        Core::WifiStatus ReadWifiStatus();
        void StepWifi();
        void HandleIncoming(const Adapters::Incoming& incoming);

        static constexpr const char* kTag = "Firmware";

        const Profile _profile;       // what this device has (copied: it only holds numbers and string literals)

        Core::LogBuffer _logBuffer;   // declared before _log, which fills it
        Adapters::EspLog _log;
        Adapters::NvsStore _store;
        Adapters::EspPasswordHasher _hasher;
        Core::Auth _auth;             // the login of the web page

        // Every device is optional: it is built only when the profile has it.
        std::optional<Adapters::RelaySwitch> _relay;
        std::optional<Adapters::XKC_Y23> _xkcLow;
        std::optional<Adapters::XKC_Y23> _xkcHigh;
        std::optional<Core::ConfirmedFloatSwitch> _lowConfirmed;     // what the controller sees: a reading counts after xkcConfirmS
        std::optional<Core::ConfirmedFloatSwitch> _highConfirmed;
        std::optional<Adapters::A02YYUW_PWM> _distancePwm;           // at most one of the two distance drivers
        std::optional<Adapters::A02YYUW_UART> _distanceUart;
        Core::IDistanceSensor* _distanceSensor = nullptr;            // whichever exists; nullptr = no distance sensor
        std::optional<Adapters::RgbLed> _led;
        std::optional<Adapters::DHTDevice> _dht;
        std::optional<Adapters::AdcBattery> _battery;      // only when the profile has a battery pin
        std::atomic<uint32_t> _batteryDelayMs{10000};

        // The sensor node (another device that has the sensors): only built when the profile can use one.
        std::optional<Core::RemoteSensors> _remoteSensors;
        std::optional<Core::RemoteSettings> _nodeSettings;   // the sensor node's settings, as this board holds them
        std::optional<Core::RemoteFloatSwitch> _remoteLow;
        std::optional<Core::RemoteFloatSwitch> _remoteHigh;
        std::optional<Adapters::RemoteClient> _remoteClient;
        bool _networkWasUp = false;                     // control task only
        std::mutex _remoteMutex;                        // guards the two below
        std::string _remoteAddress;                     // the address in use
        std::optional<std::string> _remotePending;      // a new one, waiting for the control task to switch to it
        Core::IWeatherSensor* _weatherSensor = nullptr;
        uint32_t _weatherRetryMs = 1000;   // how often to read the weather sensor while it fails (set from the sensor type)
        Adapters::SntpClock _clock;
        Adapters::WifiNetwork _wifi;
        Adapters::EspRestarter _restarter;
        Adapters::HttpServer _http;           // one server (ESP-IDF esp_http_server): WebSocket and REST share it
        Adapters::CommandQueue _commands;     // network tasks -> control task
        Adapters::SnapshotCache _snapshot;    // control task -> REST reads
        Adapters::WebSocketServer _server;
        Adapters::RestApi _rest;
        Adapters::WebUi _web;
        std::atomic<bool> _systemFault{false};   // storage / sensor start failed, or memory corruption
        Adapters::OtaApi _ota;

        std::optional<Controller> _controller;   // built once the devices exist
        Core::NetworkWatchdog _watchdog;

        QueueHandle_t _samples = nullptr;
        QueueHandle_t _weatherSamples = nullptr;
        uint32_t _snapshotRevision = UINT32_MAX;  // revision the snapshot was built from

        // Copies of settings other tasks need; written by the control task only.
        std::atomic<uint32_t> _sensorDelayMs{1000};
        std::atomic<uint32_t> _xkcReadMs{2000};
        std::string _hostname;                         // the name in use: the one chosen, or the profile's (set once at start)
        std::atomic<bool> _active{false};              // the pump is on, or a pump board that has it asked this device to read at that pace
        std::atomic<bool> _pumpOn{false};              // this device's own pump is on
        std::atomic<uint32_t> _answersAtActive{0};     // how many answers the sensor node had given when the pump went on
        std::atomic<uint32_t> _remoteTimeoutS{40};     // the timeout in use now (idle or pump-on)
        Core::ActivityHold _activity;                  // the asks of a pump board (sensor node only)
        std::atomic<uint32_t> _weatherDelayMs{30000};
        std::atomic<uint32_t> _networkDelayMs{60000};
        std::atomic<uint16_t> _maxReconnects{10};
        std::atomic<uint32_t> _latencyAskedAtMs{0};    // when a page last asked for the WiFi status (0 = never): the router is pinged only while one does
        std::atomic<int32_t> _gatewayLatencyMs{-1};   // round trip to the router, measured by the network task

        // Firmware update: the HTTP task asks, the control task (which owns the pump) does.
        std::atomic<bool> _lockoutRequested{false};
        std::atomic<bool> _lockoutDone{false};
        std::atomic<uint32_t> _restartAtMs{0};   // 0 = no restart planned

        // The test a freshly installed firmware takes before it is kept.
        void HealthLoop();
        static void HealthTask(void* self);
        Core::UpdateStatus ReadUpdateStatus();
        std::mutex _wifiMutex;                           // guards the four below
        std::optional<Core::WifiCredentials> _wifiPending;
        std::string _wifiLastChange = "none";
        bool _wifiSaved = false;                         // using credentials saved from the page
        Core::WifiTrial _wifiTrial;                      // control task only
        Core::WifiCredentials _wifiCandidate;            // control task only
        Core::WifiCredentials _wifiPrevious;             // control task only
        std::atomic<uint32_t> _loopBeatMs{0};          // when the control task last ran
        std::atomic<int32_t> _testSecondsLeft{-1};     // -1 = no test running
        bool _testing = false;
    };
}
