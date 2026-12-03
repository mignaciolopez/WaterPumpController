#pragma once

#include "app/Profile.h"
#include "secrets.h"  // WIFI_SSID, WIFI_PASS (copy include/secrets.h.template to include/secrets.h)

namespace CE::App
{
    // ESP32-C3 SuperMini (board marked HW-466AB): a sensor node. It reads the two XKC_Y23 sensors, the A02YYUW distance
    // sensor (pulse / PWM mode) and the DHT11, and serves their data; it has no relay and no pump. Everything runs on 3.3 V.
    //
    // The chip: single-core RISC-V ESP32-C3, 4 MB flash, native USB (the console is the USB serial port), WiFi 2.4 GHz.
    // Pins broken out: GPIO 0 to 10, 20 and 21. Do not use:
    //   GPIO 2, 8, 9    strapping pins (GPIO 9 is the BOOT button, GPIO 8 the on-board blue LED, active low)
    //   GPIO 18, 19     the USB data lines
    // To flash it the first time: hold BOOT while plugging in the USB cable.
    //
    // Pin plan:
    //   GPIO 3   XKC_Y23 low         GPIO 4   XKC_Y23 high      (inputs with pull-up, LOW = water)
    //   GPIO 5   DHT11 data
    //   GPIO 6   A02YYUW trigger     GPIO 7   A02YYUW echo
    //   GPIO 0, 1, 10  RESERVED for a future RGB status LED (red, green, blue). Nothing is wired and the LED is left out below;
    //                  to add it, set ledRedPin = 0, ledGreenPin = 1, ledBluePin = 10 and wire it with the resistors in the README.
    inline constexpr Profile kEsp32C3SuperMini{
        /* name           */ "esp32-c3-supermini",

        /* pumpRelayPin   */ kNoPin,
        /* xkcLowPin      */ 3,
        /* xkcHighPin     */ 4,

        /* distanceSensor */ DistanceSensorType::A02YYUW_PWM,
        /* distanceRxPin  */ 7,   // echo: ESP RX <- A02YYUW TX
        /* distanceTxPin  */ 6,   // trigger: ESP TX -> A02YYUW RX
        /* distanceSerial */ 1,   // used by A02YYUW_UART only (the C3 has UART0 for the console and UART1)

        /* weatherSensor  */ WeatherSensorType::Dht11,
        /* weatherPin     */ 5,

        /* ledRedPin      */ kNoPin,   // no LED for now (GPIO 0, 1 and 10 are reserved for it, see above)
        /* ledGreenPin    */ kNoPin,
        /* ledBluePin     */ kNoPin,
        /* ledCommonAnode */ false,
        /* ledYellowGreen */ 110,

        /* network        */ true,
        /* remoteSensors  */ false,
        /* wifiSsid       */ WIFI_SSID,
        /* wifiPassword   */ WIFI_PASS,
        /* ntpServer      */ "pool.ntp.org",
        /* httpPort       */ 80,
        /* hostname       */ "Tanque",     // reachable as Tanque.local (mDNS)
        /* batteryPin    */ 2,                     // GPIO 2 (ADC1): the battery through two 100 kOhm resistors (R1 to the battery +, R2 to GND)
        /* batteryDividerRatio */ 2.0f,           // (100k + 100k) / 100k
        /* wifiModemSleep */ true,                // battery and solar powered: the radio sleeps between beacons
        /* cpuMhz         */ 80,                  // the C3 runs WiFi at 80 MHz: about 10 mA less than at 160
    };
}
