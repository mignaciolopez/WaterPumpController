#pragma once

#include "app/Profile.h"
#include "secrets.h"  // WIFI_SSID, WIFI_PASS (copy include/secrets.h.template to include/secrets.h)

namespace CE::App
{
    // ESP32 DevKit V1 (silkscreen on the back: "ESP32 DEVKIT V1"): the 30-pin ESP32 development board with the ESP-32 module (PCB
    // antenna, WIFI+BT SoC), micro-USB, EN and BOOT buttons.
    //   header, left side:    EN VP VN 34 35 32 33 25 26 27 14 12 13 GND VIN
    //   header, right side:   23 22 TX0 RX0 21 19 18 5 TX2 RX2 4 2 15 GND 3V3
    //   (GPIO 6 to 11 are the flash pins and are not on the header; 34, 35, VP and VN are input only.)
    // PlatformIO board: esp32dev.
    //
    // The same wiring as the ESP-32U pump board (every pin used there exists on this one too), so it can take its place or
    // be a second pump controller. Change the pins here when the wiring differs.
    inline constexpr Profile kEsp32DevKitV1{
        /* name           */ "esp32-devkit-v1",

        /* pumpRelayPin   */ 25,
        /* xkcLowPin      */ kNoPin,//26,  // XKC_Y23 Low
        /* xkcHighPin     */ kNoPin, //27,  // XKC_Y23 High

        /* distanceSensor */ DistanceSensorType::None,    // was A02YYUW_PWM (the sealed module answers the trigger pulse); the sensors are now on the esp32-c3-supermini
        /* distanceRxPin  */ kNoPin,//19,  // ESP RX <- A02YYUW TX
        /* distanceTxPin  */ kNoPin,//18,  // ESP TX -> A02YYUW RX
        /* distanceSerial */ kNoPin,//2,   // used by A02YYUW_UART only

        /* weatherSensor  */ WeatherSensorType::None,    // was Dht11 (pin 21); now on the esp32-c3-supermini
        /* weatherPin     */ kNoPin,//21,  // DHT11 data (not 12: GPIO 12 is a strapping pin and stopped the board booting)

        /* ledRedPin      */ 32,
        /* ledGreenPin    */ 33,
        /* ledBluePin     */ 22,
        /* ledCommonAnode */ false,  // common cathode: common pin to GND
        /* ledYellowGreen */ 110,    // yellow = full red + this much green; adjust to your LED

        /* network        */ true,   // WiFi, clock, web page, WebSocket, REST, OTA: all or none
        /* remoteSensors  */ true,    // takes the level, weather and XKC states of the sensor node (address set from the web page)
        /* wifiSsid       */ WIFI_SSID,
        /* wifiPassword   */ WIFI_PASS,
        /* ntpServer      */ "pool.ntp.org",
        /* httpPort       */ 80,
        /* hostname       */ "Esp32",     // reachable as Esp32.local (mDNS)
        /* batteryPin     */ 34,                // GPIO 34 (ADC1, input only): the battery through two 100 kOhm resistors
        /* batteryDividerRatio */ 2.0f,           // (100k + 100k) / 100k
        /* wifiModemSleep */ false,               // mains powered: the radio listens all the time (it answers fastest)
        /* cpuMhz         */ 0,                   // the core's default
    };
}
