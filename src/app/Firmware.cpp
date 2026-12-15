#include "app/Firmware.h"

#include "core/Schedule.h"

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "adapters/codec/RestCodec.h"
#include "adapters/platform/EspFirmware.h"
#include "app/ProfileCheck.h"
#include "core/LedBrightness.h"

namespace CE::App
{
    namespace
    {
        constexpr uint32_t kUpdateLockoutS = 5 * 60;      // the pump rests this long after an update starts
        constexpr uint32_t kStartupGraceBaseMs = 30 * 1000;   // plus the time the first readings take (see StartupGraceMs)
        constexpr int kLockoutWaitMs = 3000;              // how long the upload waits for the control task to switch the pump off
        constexpr uint32_t kRestartAfterUpdateMs = 1500;  // lets the answer reach the browser before restarting
        // Stack sizes in bytes, priorities: the control task must win over the others.
        constexpr uint32_t kControlStack = 8192;
        constexpr uint32_t kSensorStack  = 4096;
        constexpr uint32_t kNetworkStack = 6144;
        constexpr UBaseType_t kControlPriority = 3;
        constexpr UBaseType_t kSensorPriority  = 2;
        constexpr UBaseType_t kNetworkPriority = 1;

        constexpr uint32_t kControlPeriodMs = 250;
        constexpr uint32_t kCleanupEveryLoops = 40;  // every 10 s

        // Debug aid: walk the whole heap this often and log as soon as it is damaged, so the damage can be
        // matched with the REST/WS lines just before it. 0 turns it off.
        constexpr uint32_t kHeapCheckEveryLoops = 8;  // every 2 s
        constexpr size_t kSampleQueueLength = 8;
        constexpr size_t kWeatherQueueLength = 2;
        constexpr uint32_t kFirstWeatherReadDelayMs = 2000;  // a DHT needs a moment after power-up
        constexpr uint32_t kWeatherRetryDht11Ms = 1000;      // while the weather sensor fails: try again this often (DHT11: 1 s)
        constexpr uint32_t kWeatherRetryDht22Ms = 2000;      // (DHT22 cannot be read more often than every 2 s)
        constexpr uint32_t kLatencyEveryMs = 5000;           // how often the router is pinged for the latency shown on the page...
        constexpr uint32_t kLatencyWatchMs = 15000;          // ... while a page has asked for it in the last this long (a ping is a radio transmission)
        constexpr uint32_t kSensorPollMs = 100;              // how often the sensor task checks whether a reading is due

        // Serial 0 is the console, so anything but 1 selects UART2 (a chip with only two UARTs, like the ESP32-C3, has just Serial1).
        HardwareSerial& SerialFor(const uint8_t number)
        {
#if SOC_UART_NUM > 2
            return number == 1 ? Serial1 : Serial2;
#else
            (void)number;
            return Serial1;
#endif
        }
    }

    Firmware::Firmware(const Profile& profile)
        : _profile(profile),
          _clock(profile.ntpServer),
          _auth(_hasher, _store, [] { return static_cast<uint32_t>(millis() / 1000); }),
          _wifi(profile.wifiSsid, profile.wifiPassword),
          _http(profile.httpPort, _log),
          _server(_http, _commands, _log),
          _rest(_http, _commands, _snapshot),
          _web(_http),
          _ota(_http),
          _watchdog(_wifi, _restarter, _log)
    {
        // Only what this profile has is built; the controller is told which parts exist.
        if (HasPump(profile)) _relay.emplace(profile.pumpRelayPin);

        if (HasXkcLow(profile))
        {
            _xkcLow.emplace(profile.xkcLowPin, "Low", _log);
            _lowConfirmed.emplace(*_xkcLow, _log);
        }
        if (HasXkcHigh(profile))
        {
            _xkcHigh.emplace(profile.xkcHighPin, "High", _log);
            _highConfirmed.emplace(*_xkcHigh, _log);
        }

        if (profile.distanceSensor == DistanceSensorType::A02YYUW_UART)
        {
            _distanceUart.emplace(profile.distanceRxPin, profile.distanceTxPin, SerialFor(profile.distanceSerial), _log);
            _distanceSensor = &*_distanceUart;
        }
        else if (profile.distanceSensor == DistanceSensorType::A02YYUW_PWM)
        {
            _distancePwm.emplace(profile.distanceRxPin, profile.distanceTxPin);
            _distanceSensor = &*_distancePwm;
        }

        if (HasWeather(profile))
        {
            _dht.emplace(profile.weatherPin, profile.weatherSensor == WeatherSensorType::Dht22 ? DHT22 : DHT11);
            _weatherSensor = &*_dht;
            _weatherRetryMs = profile.weatherSensor == WeatherSensorType::Dht22 ? kWeatherRetryDht22Ms : kWeatherRetryDht11Ms;
        }

        if (HasBattery(profile)) _battery.emplace(profile.batteryPin, profile.batteryDividerRatio);

        if (HasLed(profile))
            _led.emplace(profile.ledRedPin, profile.ledGreenPin, profile.ledBluePin, profile.ledCommonAnode, profile.ledYellowGreen);

        _controller.emplace(_relay ? static_cast<Core::ISwitch*>(&*_relay) : nullptr,
                            _lowConfirmed ? static_cast<Core::IFloatSwitch*>(&*_lowConfirmed) : nullptr,
                            _highConfirmed ? static_cast<Core::IFloatSwitch*>(&*_highConfirmed) : nullptr, _clock, _store, _log, _server);

        if (profile.remoteSensors)
        {
            _remoteSensors.emplace([] { return static_cast<uint32_t>(millis()); });
            _remoteLow.emplace(*_remoteSensors, Core::RemoteFloatSwitch::Which::Low, "XKC_Y23 Low (sensor node)");
            _remoteHigh.emplace(*_remoteSensors, Core::RemoteFloatSwitch::Which::High, "XKC_Y23 High (sensor node)");
            _nodeSettings.emplace([] { return static_cast<uint32_t>(millis()); });
            _remoteClient.emplace(*_remoteSensors, *_nodeSettings, _log);
            _remoteClient->SetBusyCheck([this] { return _ota.Busy(); });   // no polling of the node while a firmware arrives
            _controller->SetRemoteSensors(&*_remoteSensors, &*_remoteLow, &*_remoteHigh);
        }
    }

    bool Firmware::Begin()
    {
        Serial.begin(115200);
        _logBuffer.SetTimeSource([this]() -> int64_t { return _clock.IsSynced() ? _clock.NowS() : 0; });   // the log lines carry the time of day once it is set
        Adapters::LogCapture::Install(&_logBuffer);   // from the start: the web page's log gets every line the serial monitor shows

        // An impossible profile (two devices on one pin, a pump without a network...) is refused before anything is touched.
        const ProfileReport report = CheckProfile(_profile);
        for (const std::string& warning : report.warnings) _log.Log(Core::LogLevel::Warn, kTag, warning.c_str());
        for (const std::string& error : report.errors) _log.Log(Core::LogLevel::Error, kTag, error.c_str());
        if (!report.errors.empty())
        {
            _log.Log(Core::LogLevel::Error, kTag, "The profile is not valid: the firmware does not start");
            return false;
        }

        char summary[200];
        snprintf(summary, sizeof summary, "Profile %s: pump %s, XKC low %s, XKC high %s, distance %s, weather %s, LED %s, network %s",
                 _profile.name, HasPump(_profile) ? "yes" : "no", HasXkcLow(_profile) ? "yes" : "no", HasXkcHigh(_profile) ? "yes" : "no",
                 HasDistance(_profile) ? "yes" : "no", HasWeather(_profile) ? "yes" : "no", HasLed(_profile) ? "yes" : "no",
                 _profile.network ? "yes" : "no");
        _log.Log(Core::LogLevel::Info, kTag, summary);

        // Pins first: the relay must be off before anything else can go wrong.
        if (_relay) _relay->Begin();
        if (_led) _led->Begin();   // yellow: starting
        if (_xkcLow) _xkcLow->Begin();
        if (_xkcHigh) _xkcHigh->Begin();

        // The distance sensor is optional: the XKC_Y23 sensors are the primary control, so a sensor
        // that cannot start is reported and the level just stays unknown.
        if (_distanceSensor != nullptr)
        {
            const bool distanceReady = _distanceUart ? _distanceUart->Begin() : _distancePwm->Begin();
            if (!distanceReady)
                _log.Log(Core::LogLevel::Error, kTag, "Distance sensor failed to start; level will be unknown");
        }

        if (_dht) _dht->Begin();

        if (!_store.Begin())
        {
            _systemFault = true;
            _log.Log(Core::LogLevel::Error, kTag, "Storage unavailable: settings and pump state will not persist");
        }

        _controller->Begin();
        ApplyCpuSpeed();     // the saved setting, or the profile's: before WiFi starts and anything times itself
        _controller->SetWeatherSensorPresent(_weatherSensor != nullptr);
        _controller->SetBatteryPresent(_battery.has_value());
        if (_battery) _battery->Begin();
        _controller->SetLevelSensorPresent(_distanceSensor != nullptr);
        if (_distanceSensor != nullptr) _controller->SetSensorRange({_distanceSensor->MinDistanceCm(), _distanceSensor->MaxDistanceCm()});
        ShareSettings();
        if (_remoteSensors)
        {
            _controller->SetRemoteSettings(&*_nodeSettings);   // the copy kept in flash from the last run, until the node has been asked
            std::string address;
            Core::LoadRemoteAddress(_store, address);
            _remoteAddress = address;
            _remoteClient->SetAddress(address);
            _controller->SetRemoteActive(!address.empty());
            if (!address.empty()) _log.Log(Core::LogLevel::Info, kTag, ("Sensor node: " + address).c_str());
        }
        if (_lowConfirmed) _lowConfirmed->Update(millis());     // the confirmation time starts now, at boot
        if (_highConfirmed) _highConfirmed->Update(millis());

        // The network (WiFi, the clock, the web page, WebSocket, REST, updates) is all or nothing.
        if (_profile.network && !BeginNetwork()) return false;

        if (_distanceSensor != nullptr) _samples = xQueueCreate(kSampleQueueLength, sizeof(DistanceSample));
        if (_weatherSensor != nullptr) _weatherSamples = xQueueCreate(kWeatherQueueLength, sizeof(Core::WeatherSample));
        if ((_distanceSensor != nullptr && _samples == nullptr) || (_weatherSensor != nullptr && _weatherSamples == nullptr))
        {
            _log.Log(Core::LogLevel::Error, kTag, "Cannot create sample queue");
            return false;
        }

        // The control task always runs; the others only when there is something for them to do.
        bool started = xTaskCreate(ControlTask, "control", kControlStack, this, kControlPriority, nullptr) == pdPASS;
        if (started && (_distanceSensor != nullptr || _weatherSensor != nullptr))
            started = xTaskCreate(SensorTask, "sensor", kSensorStack, this, kSensorPriority, nullptr) == pdPASS;
        if (started && _profile.network)
            started = xTaskCreate(NetworkTask, "network", kNetworkStack, this, kNetworkPriority, nullptr) == pdPASS;
        if (started && _profile.network && _remoteClient) started = _remoteClient->Begin();

        _loopBeatMs = millis();
        if (started && _profile.network && Adapters::EspFirmware::Read().state == Core::ImageState::Testing)
        {
            _testing = true;
            _testSecondsLeft = 120;
            if (xTaskCreate(HealthTask, "health", 4096, this, 2, nullptr) != pdPASS)
                _log.Log(Core::LogLevel::Error, kTag, "Cannot start the update test: the new firmware is kept as it is");
        }

        if (!started) _log.Log(Core::LogLevel::Error, kTag, "Cannot start tasks");
        return started;
    }

    bool Firmware::BeginNetwork()
    {
        // Network and time do not block: the pump stays in a "no time" fault until the clock syncs.
        _clock.Begin();
        Core::WifiCredentials savedWifi;
        if (Core::LoadWifi(_store, savedWifi))
        {
            _wifi.SetCredentials(savedWifi);
            _wifiSaved = true;
        }
        _hostname = Core::LoadHostname(_store);                      // the name the owner chose, or the profile's
        if (_hostname.empty()) _hostname = _profile.hostname != nullptr ? _profile.hostname : "";
        _wifi.SetHostname(_hostname);
        _wifi.SetModemSleep(_profile.wifiModemSleep);
        _log.Log(Core::LogLevel::Info, kTag, (std::string("Power: CPU ") + std::to_string(getCpuFrequencyMhz()) + " MHz, WiFi radio " + (_profile.wifiModemSleep ? "sleeps between beacons" : "always listening")).c_str());
        _wifi.Begin();

        if (!_commands.Begin())
        {
            _log.Log(Core::LogLevel::Error, kTag, "Cannot create command queue");
            return false;
        }

        _rest.SetWifi([this] { return ReadWifiStatus(); },
                      [this](const Core::WifiCredentials& credentials) { return ApplyWifi(credentials); });
        _ota.SetPrepare([this] { return PrepareForUpdate(); });
        _rest.SetRestart([this] { return RequestRestart(); });
        _rest.SetHostnameApply([this](const std::string& hostname) { return ApplyHostname(hostname); });
        _rest.SetActivityAsk([this](const uint32_t holdS) { _activity.Ask(millis(), holdS * 1000); });   // a pump board says its pump is on (or off)
        _ota.SetOnInstalled([this] { _restartAtMs = std::max<uint32_t>(1, millis() + kRestartAfterUpdateMs); });
        if (_remoteSensors)
        {
            _rest.SetRemote([this] { return ReadRemoteStatus(); }, [this](const std::string& address) { return ApplyRemote(address); });
            _rest.SetRemoteSettings([this](const bool refresh) {
                if (refresh) _nodeSettings->RequestSync();      // the Settings page opened: read them again now
                return _nodeSettings->Get();
            });
        }
        _rest.SetLogSource(&_logBuffer);
        _rest.SetInfoProvider([this] { return ReadDeviceInfo(); });

        UpdateSnapshot();  // so a REST read before the first control loop already has data
        _auth.Load();
        _http.SetAuth(&_auth);
        _server.SetAuth(&_auth);
        if (!_http.Begin() || !_server.Begin() || !_rest.Begin() || !_web.Begin() || !_ota.Begin())  // start, then register /ws/v1 and /api/v1/...
        {
            _log.Log(Core::LogLevel::Error, kTag, "HTTP server failed to start");
            return false;
        }
        _log.Log(Core::LogLevel::Info, kTag, "HTTP server started: WebSocket /ws/v1, REST /api/v1");
        return true;
    }

    void Firmware::ControlTask(void* self)
    {
        static_cast<Firmware*>(self)->ControlLoop();
    }

    void Firmware::SensorTask(void* self)
    {
        static_cast<Firmware*>(self)->SensorLoop();
    }

    void Firmware::NetworkTask(void* self)
    {
        static_cast<Firmware*>(self)->NetworkLoop();
    }

    void Firmware::ShareSettings()
    {
        const Core::Settings& settings = _controller->GetSettings();

        _clock.SetUtcOffsetHours(settings.utcOffsetHours);
        _http.SetLogRoutineRequests(settings.logRoutineRequests != 0);
        Adapters::LogCapture::SetShowLibraryLines(settings.logLibraryLines != 0);
        const bool active = _active.load();           // the pump is on (or a pump board says it is): the faster pace of each reading
        _sensorDelayMs = Core::PaceMs(active, settings.radarDelayIdleS, settings.radarDelayActiveS);
        _xkcReadMs = Core::PaceMs(active, settings.xkcReadIdleS, settings.xkcReadActiveS);
        _weatherDelayMs = static_cast<uint32_t>(settings.weatherDelayS) * 1000;
        _batteryDelayMs = static_cast<uint32_t>(settings.batteryReadS) * 1000;
        if (_battery) _battery->SetSamples(settings.batterySamples);
        _networkDelayMs = static_cast<uint32_t>(settings.watchdogDelayS) * 1000;
        if (_remoteSensors)
        {
            const bool answered = _remoteSensors->AnswerCount() != _answersAtActive.load();
            const uint32_t timeoutMs = Core::RemoteTimeoutMs(active, answered, settings.remoteTimeoutIdleS, settings.remoteTimeoutActiveS);
            _remoteSensors->SetTimeoutMs(timeoutMs);
            _remoteTimeoutS = timeoutMs / 1000;
        }
        if (_remoteClient)
        {
            _remoteClient->SetPace(Core::PaceMs(false, settings.remotePollIdleS, 0), Core::PaceMs(true, 0, settings.remotePollActiveS));
            _remoteClient->SetPumpOn(_pumpOn.load());
        }
        if (_lowConfirmed) _lowConfirmed->SetConfirmMs(static_cast<uint32_t>(settings.xkcConfirmS) * 1000);
        if (_highConfirmed) _highConfirmed->SetConfirmMs(static_cast<uint32_t>(settings.xkcConfirmS) * 1000);
        _maxReconnects = static_cast<uint16_t>(settings.maxReconnects);
    }

    // Stored in the settings file: 1 = the last update was kept, 2 = it was rolled back (and why).
    namespace
    {
        constexpr const char* kKeyUpdateResult = "ota.res";
        constexpr const char* kKeyUpdateFailure = "ota.why";
    }

    Core::UpdateStatus Firmware::ReadUpdateStatus()
    {
        Core::UpdateStatus status;
        status.testSecondsLeft = _testSecondsLeft.load();

        int64_t result = 0, why = 0;
        _store.GetI64(kKeyUpdateResult, result);
        _store.GetI64(kKeyUpdateFailure, why);

        if (result == 1) status.last = Core::UpdateResult::Succeeded;
        else if (result == 2)
        {
            status.last = Core::UpdateResult::RolledBack;
            status.reason = Core::HealthFailureText(static_cast<Core::HealthFailure>(why));
        }
        else if (Adapters::EspFirmware::PreviousUpdateWasAbandoned())
        {
            // The new firmware never got to say anything: the bootloader went back on its own.
            status.last = Core::UpdateResult::RolledBack;
            status.reason = Core::HealthFailureText(Core::HealthFailure::Crashed);
        }
        return status;
    }

    void Firmware::HealthTask(void* self)
    {
        static_cast<Firmware*>(self)->HealthLoop();
    }

    void Firmware::HealthLoop()
    {
        Core::UpdateHealth health;
        _log.Log(Core::LogLevel::Info, kTag, "New firmware: testing it before keeping it (WiFi, clock, no crashes)");

        for (;;)
        {
            vTaskDelay(pdMS_TO_TICKS(1000));

            Core::HealthInputs inputs;
            inputs.wifiUp = _wifi.IsConnected();
            inputs.clockSynced = _clock.IsSynced();
            inputs.loopStalledS = (millis() - _loopBeatMs.load()) / 1000;
            inputs.freeHeap = ESP.getFreeHeap();

            const Core::HealthVerdict verdict = health.Tick(inputs);
            _testSecondsLeft = static_cast<int32_t>(health.SecondsLeft());

            if (verdict.result == Core::HealthResult::Healthy)
            {
                Adapters::EspFirmware::MarkValid();
                _store.SetI64(kKeyUpdateResult, 1);
                _store.SetI64(kKeyUpdateFailure, 0);
                _store.Commit();
                _testSecondsLeft = -1;
                _log.Log(Core::LogLevel::Info, kTag, "New firmware passed its tests: kept");
                vTaskDelete(nullptr);
            }

            if (verdict.result == Core::HealthResult::Failed)
            {
                char message[120];
                snprintf(message, sizeof message, "New firmware failed its tests (%s): going back to the previous one",
                         Core::HealthFailureText(verdict.failure));
                _log.Log(Core::LogLevel::Error, kTag, message);

                _store.SetI64(kKeyUpdateResult, 2);
                _store.SetI64(kKeyUpdateFailure, static_cast<int64_t>(verdict.failure));
                _store.Commit();
                vTaskDelay(pdMS_TO_TICKS(500));   // lets the lines above leave
                Adapters::EspFirmware::RollBack();
            }
        }
    }

    Core::ErrorCode Firmware::RequestRestart()
    {
        if (_restartAtMs.load() != 0) return Core::ErrorCode::None;   // already on its way
        _log.Log(Core::LogLevel::Info, kTag, "Restart requested from the web page");
        _restartAtMs = std::max<uint32_t>(1, millis() + kRestartAfterUpdateMs);   // the control task restarts it, after the answer is sent
        return Core::ErrorCode::None;
    }

    // The CPU speed: the setting cpuMhz when it is not 0 (it takes effect at the next restart: this runs once, at start), else the profile's.
    void Firmware::ApplyCpuSpeed()
    {
        const int32_t saved = _controller->GetSettings().cpuMhz;
        const uint32_t wanted = saved != 0 ? static_cast<uint32_t>(saved) : _profile.cpuMhz;
        if (wanted == 0 || wanted == getCpuFrequencyMhz()) return;

        if (!setCpuFrequencyMhz(wanted))
            _log.Log(Core::LogLevel::Warn, kTag, ("This chip cannot run at " + std::to_string(wanted) + " MHz: staying at " + std::to_string(getCpuFrequencyMhz()) + " MHz").c_str());
    }

    // The name is kept now and used after the next restart: the name is announced when WiFi starts.
    Core::ErrorCode Firmware::ApplyHostname(const std::string& hostname)
    {
        if (!_profile.network) return Core::ErrorCode::NotAvailable;
        if (!hostname.empty() && !Core::IsValidHostname(hostname)) return Core::ErrorCode::InvalidValue;
        return Core::SaveHostname(_store, hostname) ? Core::ErrorCode::None : Core::ErrorCode::Internal;
    }

    Core::ErrorCode Firmware::ApplyRemote(const std::string& address)
    {
        if (!_remoteSensors) return Core::ErrorCode::NotAvailable;
        if (!Core::IsValidRemoteAddress(address)) return Core::ErrorCode::InvalidValue;
        if (!Core::SaveRemoteAddress(_store, address)) return Core::ErrorCode::Internal;

        {
            std::lock_guard<std::mutex> lock(_remoteMutex);
            _remotePending = address;
        }
        _remoteClient->SetAddress(address);   // the client starts fetching from it at once
        return Core::ErrorCode::None;
    }

    Core::RemoteStatus Firmware::ReadRemoteStatus()
    {
        Core::RemoteStatus status;
        {
            std::lock_guard<std::mutex> lock(_remoteMutex);
            status.address = _remotePending.has_value() ? *_remotePending : _remoteAddress;
        }
        status.linked = _remoteSensors->Fresh();
        status.everLinked = _remoteSensors->EverReceived();
        status.lastContactS = _remoteSensors->AgeMs() / 1000;
        status.timeoutS = _remoteTimeoutS.load();
        status.error = _remoteClient->LastError();
        return status;
    }

    // Control task: the pace of the readings. The pump on (or a pump board saying so) is the active pace; it starts counting the sensor node's
    // answers from here, so the short timeout applies only to answers that came in after.
    void Firmware::UpdatePace()
    {
        const bool pumpOn = _controller->HasPump() && _controller->GetPumpState().isOn;
        const bool active = pumpOn || _activity.Active(millis());
        if (active && !_active.load() && _remoteSensors) _answersAtActive = _remoteSensors->AnswerCount();
        _active = active;
        _pumpOn = pumpOn;
    }

    // Control task: switches to the address that was set (or clears it). Everything of the old node is forgotten.
    void Firmware::StepRemote()
    {
        std::optional<std::string> pending;
        {
            std::lock_guard<std::mutex> lock(_remoteMutex);
            if (!_remotePending.has_value()) return;
            pending = std::move(_remotePending);
            _remotePending.reset();
            _remoteAddress = *pending;
        }

        _remoteSensors->Reset();
        _controller->SetRemoteActive(!pending->empty());
        _log.Log(Core::LogLevel::Info, kTag, pending->empty() ? "Sensor node: none" : ("Sensor node: " + *pending).c_str());
    }

    Core::ErrorCode Firmware::ApplyWifi(const Core::WifiCredentials& credentials)
    {
        std::lock_guard<std::mutex> lock(_wifiMutex);
        if (_wifiPending.has_value() || _wifiTrial.Active()) return Core::ErrorCode::Internal;   // one change at a time

        _wifiPending = credentials;
        return Core::ErrorCode::None;
    }

    Core::WifiStatus Firmware::ReadWifiStatus()
    {
        Core::WifiStatus status;
        status.ssid = _wifi.Credentials().ssid;
        status.connected = _wifi.IsConnected();
        status.ip = _wifi.Ip();
        status.rssiDbm = _wifi.RssiDbm();
        status.gateway = _wifi.Gateway();
        _latencyAskedAtMs = std::max<uint32_t>(1, millis());       // a page is watching: the router is pinged for the next while
        status.latencyMs = status.connected ? _gatewayLatencyMs.load() : -1;

        std::lock_guard<std::mutex> lock(_wifiMutex);
        status.saved = _wifiSaved;
        status.trying = _wifiPending.has_value() || _wifiTrial.Active();
        status.lastChange = _wifiLastChange;
        return status;
    }

    void Firmware::StepWifi()
    {
        std::optional<Core::WifiCredentials> pending;
        {
            std::lock_guard<std::mutex> lock(_wifiMutex);
            if (_wifiPending.has_value() && !_wifiTrial.Active())
            {
                pending = std::move(_wifiPending);
                _wifiPending.reset();
            }
        }

        if (pending.has_value())
        {
            _wifiPrevious = _wifi.Credentials();
            _wifiCandidate = *pending;
            _log.Log(Core::LogLevel::Info, kTag, ("WiFi: trying the network \"" + _wifiCandidate.ssid + "\"").c_str());
            _wifi.Connect(_wifiCandidate);
            _wifiTrial.Start(millis());
            return;
        }

        if (!_wifiTrial.Active()) return;

        const bool onNew = _wifi.IsConnected() && _wifi.ConnectedSsid() == _wifiCandidate.ssid;
        const Core::WifiTrial::Result result = _wifiTrial.Tick(millis(), onNew);

        if (result == Core::WifiTrial::Result::Succeeded)
        {
            const bool stored = Core::SaveWifi(_store, _wifiCandidate);
            _log.Log(stored ? Core::LogLevel::Info : Core::LogLevel::Error, kTag,
                     stored ? "WiFi: connected to the new network and saved it"
                            : "WiFi: connected to the new network, but saving it failed (it will not survive a restart)");
            std::lock_guard<std::mutex> lock(_wifiMutex);
            _wifiSaved = stored;
            _wifiLastChange = "applied";
        }
        else if (result == Core::WifiTrial::Result::Failed)
        {
            _log.Log(Core::LogLevel::Error, kTag,
                     ("WiFi: could not connect to \"" + _wifiCandidate.ssid + "\": going back to \"" + _wifiPrevious.ssid + "\"").c_str());
            _wifi.Connect(_wifiPrevious);
            std::lock_guard<std::mutex> lock(_wifiMutex);
            _wifiLastChange = "reverted";
        }
    }

    uint32_t Firmware::StartupGraceMs()
    {
        // The first distance reading needs a full median window; the first weather reading one weather period.
        const uint32_t distanceMs = static_cast<uint32_t>(_controller->GetSettings().medianWindow) * _sensorDelayMs.load();
        return kStartupGraceBaseMs + std::max(distanceMs, _weatherDelayMs.load());
    }

    bool Firmware::PrepareForUpdate()
    {
        _lockoutDone = false;
        _lockoutRequested = true;
        for (int waited = 0; waited < kLockoutWaitMs; waited += 20)
        {
            if (_lockoutDone) return true;
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        _lockoutRequested = false;
        return false;
    }

    Core::DeviceInfo Firmware::ReadDeviceInfo()
    {
        Core::DeviceInfo info;
        info.firmware = Adapters::EspFirmware::Read();
        Adapters::EspFirmware::FillRuntime(info);
        info.hostname = _hostname;
        info.hostnameDefault = _profile.hostname != nullptr ? _profile.hostname : "";
        info.hostnameNext = Core::LoadHostname(_store);
        if (info.hostnameNext.empty()) info.hostnameNext = info.hostnameDefault;
        info.update = ReadUpdateStatus();
        const Core::XkcState xkc = _controller->Xkc();
        info.features.pump = _controller->HasPump();
        info.features.pumpSensors = _controller->PumpSensorsPresent();
        info.features.level = _controller->HasLevelSensor();
        {
            const int32_t drive = _controller->GetSettings().pumpMode;
            const bool byXkc = info.features.pumpSensors, byLevel = info.features.level;
            info.features.pumpAutomatic = info.features.pump &&
                ((drive == Core::PumpDrive::Xkc && byXkc) || (drive == Core::PumpDrive::Level && byLevel) ||
                 (drive == Core::PumpDrive::XkcAndLevel && (byXkc || byLevel)));
        }
        info.features.weather = _controller->HasWeatherSensor();
        info.features.xkc = xkc.low.has_value() || xkc.high.has_value();
        info.features.xkcLocal = _controller->HasLocalXkc();
        info.features.levelLocal = _controller->HasLocalLevelSensor();
        info.features.weatherLocal = _controller->HasLocalWeatherSensor();
        info.features.battery = _controller->HasBattery();
        info.features.led = _led.has_value();
        info.features.remote = _remoteSensors.has_value();
        info.timeSynced = _clock.IsSynced();
        info.timeUnix = _clock.NowS();
        return info;
    }

    void Firmware::UpdateSnapshot()
    {
        if (_controller->Revision() == _snapshotRevision) return;

        _snapshotRevision = _controller->Revision();
        const Core::LevelState level = _controller->Level();
        const Core::XkcState xkc = _controller->Xkc();
        const Core::BatteryState battery = _controller->Battery();
        _snapshot.Set(
            Adapters::RestCodec::EncodeState(_controller->HasPump() ? &_controller->GetPumpState() : nullptr,
                                             _controller->HasLevelSensor() ? &level : nullptr, _controller->GetSensorRange(),
                                             _controller->WeatherOrNull(), xkc.low || xkc.high ? &xkc : nullptr,
                                             _controller->HasBattery() ? &battery : nullptr, Core::SettingsRevision(_controller->GetSettings())),
            Adapters::RestCodec::EncodeSettings(_controller->GetSettings()));
    }

    void Firmware::HandleIncoming(const Adapters::Incoming& incoming)
    {
        if (incoming.ticket == nullptr)
        {
            _controller->OnCommand(incoming.clientId, incoming.command);  // WebSocket: answered by the controller
            return;
        }

        // REST: run it, refresh the cache, and only then wake the HTTP handler, so a GET right after
        // the reply already sees the result.
        const Core::CommandOutcome outcome = _controller->Execute(incoming.command);
        UpdateSnapshot();
        incoming.ticket->Complete(outcome.error);
        incoming.ticket->Release();
    }

    void Firmware::ControlLoop()
    {
        uint32_t loops = 0;
        bool heapDamaged = false;
        uint32_t lastBatteryAt = 0;
        bool batteryRead = false;
        uint32_t levelMissingSince = 0;   // since when the level has been missing (0 = it is not)
        uint32_t lastXkcAt = 0;       // the XKC sensors are read every xkcReadIdleS or xkcReadActiveS seconds, not on every pass
        bool xkcRead = false;

        for (;;)
        {
            DistanceSample sample;
            while (_samples != nullptr && xQueueReceive(_samples, &sample, 0) == pdTRUE) _controller->OnDistance(sample);

            if (_battery && (!batteryRead || Core::PeriodElapsed(millis(), lastBatteryAt, _batteryDelayMs.load())))
            {
                int32_t mv = 0;
                if (_battery->ReadMv(mv)) _controller->OnBattery(mv);
                batteryRead = true;
                lastBatteryAt = millis();
            }

            Core::WeatherSample weather;
            while (_weatherSamples != nullptr && xQueueReceive(_weatherSamples, &weather, 0) == pdTRUE)
                _controller->OnWeather(weather);

            // Waiting for a command is also this task's sleep: commands are handled right away,
            // and the logic still runs every kControlPeriodMs when nothing arrives.
            if (_profile.network)
            {
                Adapters::Incoming incoming;
                bool received = _commands.Poll(incoming, kControlPeriodMs);
                while (received)
                {
                    HandleIncoming(incoming);
                    received = _commands.Poll(incoming, 0);
                }
            }
            else
            {
                vTaskDelay(pdMS_TO_TICKS(kControlPeriodMs));
            }

            _loopBeatMs = millis();
            if (_profile.network) StepWifi();

            Core::StatusInputs light;
            light.hasNetwork = _profile.network;
            light.wifiUp = _profile.network && _wifi.IsConnected();
            light.clockSynced = _profile.network && _clock.IsSynced();
            light.uploading = _ota.Busy();
            light.restarting = _restartAtMs.load() != 0;
            light.testingFirmware = _testSecondsLeft.load() >= 0;
            light.pumpFault = _controller->HasPump() ? _controller->GetPumpState().fault : Core::PumpFault::None;
            light.systemFault = _systemFault.load();
            light.pumpOn = _controller->HasPump() && _controller->GetPumpState().isOn;
            // The device's own sensors (the sensor node's values are judged on their own below).
            light.distanceMissing = _controller->LevelLost();        // the level, the sensor's or the node's, missing for levelLostStopS
            light.weatherMissing = _controller->HasLocalWeatherSensor() && !_controller->GetWeather().valid;
            const Core::XkcState xkc = _controller->Xkc();
            light.xkcMissing = _controller->HasLocalXkc() && ((xkc.low && !xkc.low->known) || (xkc.high && !xkc.high->known));
            if (_remoteSensors)
            {
                const bool networkNow = _profile.network && _wifi.IsConnected();
                if (networkNow && !_networkWasUp) _remoteSensors->NoteNetworkUp();   // the wait for the node's first answer counts from here
                _networkWasUp = networkNow;

                light.linkLost = _controller->RemoteActive() && _remoteSensors->LinkLost();            // the fault
                light.nodeDataMissing = !light.linkLost && _controller->RemoteDataMissing();           // polled, but no data
            }
            light.startupGrace = millis() < StartupGraceMs();
            if (_led)
            {
                const Core::LedLevels levels = Core::LedLevelsFor(_controller->GetSettings(), _clock.IsSynced(), _clock.LocalHour());
                _led->SetBrightness(levels.percent, levels.alertPercent);
                _led->Show(Core::DecideLed(light));
            }

            if (_lockoutRequested.exchange(false))
            {
                _controller->LockoutPump(kUpdateLockoutS);

                // A new update begins: what the last one said no longer applies. Without this, "the last update succeeded" from an
                // earlier update hid a rollback the bootloader made when this one crashed before it could report anything.
                _store.SetI64(kKeyUpdateResult, 0);
                _store.SetI64(kKeyUpdateFailure, 0);
                _store.Commit();
                _lockoutDone = true;
            }

            const uint32_t restartAt = _restartAtMs.load();
            if (restartAt != 0 && static_cast<int32_t>(millis() - restartAt) >= 0) _restarter.Restart();

            UpdatePace();
            ShareSettings();
            // How long the level has been missing, on the timer (the time of day may not be known): the fault and the light wait for levelLostStopS.
            if (_controller->LevelExpected() && !_controller->HasLevel())
            {
                if (levelMissingSince == 0) levelMissingSince = std::max<uint32_t>(1, millis());
                _controller->SetLevelMissingS((millis() - levelMissingSince) / 1000);
            }
            else
            {
                levelMissingSince = 0;
                _controller->SetLevelMissingS(0);
            }
            if (_remoteSensors) StepRemote();
            if ((_lowConfirmed || _highConfirmed) && (!xkcRead || Core::PeriodElapsed(millis(), lastXkcAt, _xkcReadMs.load())))
            {
                if (_lowConfirmed) _lowConfirmed->Update(millis());     // reads each XKC sensor and decides whether its state counts yet
                if (_highConfirmed) _highConfirmed->Update(millis());
                xkcRead = true;
                lastXkcAt = millis();
            }
            _controller->Update();
            UpdateSnapshot();

            if (kHeapCheckEveryLoops != 0 && loops % kHeapCheckEveryLoops == 0 && !heapDamaged &&
                !heap_caps_check_integrity_all(true))
            {
                heapDamaged = true;  // the details were printed above; log the rest only once
                _systemFault = true;
                _log.Log(Core::LogLevel::Error, kTag,
                         "HEAP CORRUPTION DETECTED: something wrote outside its memory. See the REST/WS lines before this one.");
            }

            if (++loops % kCleanupEveryLoops == 0)
            {
                ESP_LOGD(kTag, "control task stack free (min): %u bytes; heap free %u, lowest %u", uxTaskGetStackHighWaterMark(nullptr),
                         static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMinFreeHeap()));
            }
        }
    }

    void Firmware::SensorLoop()
    {
        // Each reading is due `period` after the previous one, and the period is looked at on every pass, so a new
        // value from the settings applies within kSensorPollMs instead of after the reading that was already planned.
        const uint32_t startedAt = millis();
        uint32_t lastDistanceAt = 0;
        bool distanceRead = false;
        uint32_t lastWeatherAt = 0;
        bool weatherRead = false;
        bool weatherOk = true;     // whether the last weather reading was valid

        for (;;)
        {
            const uint32_t now = millis();

            if (_distanceSensor != nullptr && (!distanceRead || Core::PeriodElapsed(now, lastDistanceAt, _sensorDelayMs.load())))
            {
                const DistanceSample sample = ToSample(_distanceSensor->Read(), _distanceSensor->MinDistanceCm());

                // A full queue means the control task is behind: dropping the sample is fine.
                (void)xQueueSend(_samples, &sample, 0);

                distanceRead = true;
                lastDistanceAt = millis();
            }

            // Temperature and humidity change slowly: read them every weatherDelayS (the first one a moment after
            // power-up, a DHT needs that).
            if (_weatherSensor != nullptr)
            {
                const uint32_t afterStart = millis() - startedAt;
                // While the sensor fails it is read again every second or two, so the fault clears as soon as it works;
                // then the configured period applies again (the setting itself is not touched).
                const uint32_t periodMs = Core::NextReadingPeriodMs(weatherOk, _weatherDelayMs.load(), _weatherRetryMs);
                const bool due = weatherRead ? Core::PeriodElapsed(millis(), lastWeatherAt, periodMs)
                                             : afterStart >= kFirstWeatherReadDelayMs;
                if (due)
                {
                    const Core::WeatherSample weather = _weatherSensor->Read();
                    (void)xQueueSend(_weatherSamples, &weather, 0);
                    weatherRead = true;
                    weatherOk = weather.valid;
                    lastWeatherAt = millis();
                }
            }

            vTaskDelay(pdMS_TO_TICKS(kSensorPollMs));
        }
    }

    void Firmware::NetworkLoop()
    {
        uint32_t lastWatchdogAt = millis();   // WiFi needs time to connect after boot: the first check comes one period later

        for (;;)
        {
            vTaskDelay(pdMS_TO_TICKS(kLatencyEveryMs));
            if (_ota.Busy()) continue;        // an upload keeps the HTTP task busy: do not ping or restart in the middle of it

            const uint32_t asked = _latencyAskedAtMs.load();
            if (asked != 0 && static_cast<uint32_t>(millis() - asked) < kLatencyWatchMs) _gatewayLatencyMs = _wifi.PingGatewayMs();

            if (Core::PeriodElapsed(millis(), lastWatchdogAt, _networkDelayMs.load()))
            {
                lastWatchdogAt = millis();

                Core::NetworkWatchdogConfig config;
                config.reconnectsBeforeRestart = _maxReconnects.load();
                _watchdog.SetConfig(config);
                _watchdog.Tick();
            }
        }
    }
}
