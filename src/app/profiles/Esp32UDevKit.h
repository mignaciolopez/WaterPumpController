#pragma once

#include "app/Profile.h"
#include "secrets.h"  // WIFI_SSID, WIFI_PASS (copy include/secrets.h.template to include/secrets.h)

namespace CE::App
{
    // ESP-32U development board: a generic 38-pin ESP32 DevKit carrying the ESP-32U module (the pump controller).
    // It is NOT an ESP32-WROVER-KIT: no PSRAM, no camera / LCD / JTAG connectors and no on-board RGB LED; GPIO 16 and 17 are
    // ordinary pins here.
    //
    // What is printed on it (read from the picture Pictures/ESP32 U.jpg):
    //   module:               ESP-32U, "WIFI+BT+BLE MCU", ISM 2.4G 802.11b/g/n, external antenna on a U.FL (IPEX) connector
    //   FCC ID:               2A54N-ESP32U
    //   Certificate Number:   240827ESP32U
    //   USB-UART chip:        Silicon Labs CP2102, micro-USB, EN and Boot buttons
    //   header, left side:    3V3 EN VP VN 34 35 32 33 25 26 27 14 12 GND 13 D2 D3 CMD 5V
    //   header, right side:   GND 23 22 TX RX 21 GND 19 18 5 17 16 4 0 2 15 D1 D0 CLK
    //   GPIO 6 to 11 (D0, D1, D2, D3, CMD, CLK) are the flash pins: never use them.
    // PlatformIO board: esp32dev.
    //
    // The old firmware swapped the two XKC_Y23 pins in the pump constructor, and the pump was
    // disabled in App::Setup(), so this wiring was never really exercised. The pins below follow the
    // names in the old Pins.hpp. If your sensors are wired the other way around, the pump will report
    // a sensor fault and stay off.
    inline constexpr Profile kEsp32UDevKit{
        /* name           */ "esp32u-devkit",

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
        /* hostname       */ "Pump",      // reachable as Pump.local (mDNS); the owner can choose another name in Settings, Network
        /* batteryPin    */ kNoPin,                // no battery on this device
        /* batteryDividerRatio */ 1.0f,
        /* wifiModemSleep */ false,               // mains powered: the radio listens all the time (it answers fastest)
        /* cpuMhz         */ 0,                   // the core's default
    };
}
