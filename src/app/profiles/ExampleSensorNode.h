#pragma once

#include "app/Profile.h"
#include "secrets.h"  // WIFI_SSID, WIFI_PASS (copy include/secrets.h.template to include/secrets.h)

namespace CE::App
{
    // EXAMPLE / PLACEHOLDER, not for production: it shows a board that only reads sensors and serves their data (no
    // relay, no pump): the two XKC sensors, the A02YYUW distance sensor and the DHT. It uses the pins and the board of the
    // ESP-32U board so that it builds and can be tried on it. A real sensor-only board gets its own profile and environment
    // (for the ESP32-C3 SuperMini, see progress.md). The web page and the REST API show the sensors; there is no pump.
    inline constexpr Profile kExampleSensorNode{
        /* name           */ "example-sensor-node",

        /* pumpRelayPin   */ kNoPin,
        /* xkcLowPin      */ 26,
        /* xkcHighPin     */ 27,

        /* distanceSensor */ DistanceSensorType::A02YYUW_PWM,
        /* distanceRxPin  */ 19,
        /* distanceTxPin  */ 18,
        /* distanceSerial */ 2,

        /* weatherSensor  */ WeatherSensorType::Dht11,
        /* weatherPin     */ 21,

        /* ledRedPin      */ 32,
        /* ledGreenPin    */ 33,
        /* ledBluePin     */ 22,
        /* ledCommonAnode */ false,
        /* ledYellowGreen */ 110,

        /* network        */ true,
        /* remoteSensors  */ false,
        /* wifiSsid       */ WIFI_SSID,
        /* wifiPassword   */ WIFI_PASS,
        /* ntpServer      */ "pool.ntp.org",
        /* httpPort       */ 80,
        /* hostname       */ "Sensores",     // reachable as Sensores.local (mDNS)
        /* batteryPin    */ kNoPin,                // no battery on this device
        /* batteryDividerRatio */ 1.0f,
        /* wifiModemSleep */ false,               // mains powered: the radio listens all the time (it answers fastest)
        /* cpuMhz         */ 0,                   // the core's default
    };
}
