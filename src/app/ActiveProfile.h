#pragma once

// The profile this firmware is built for. Each PlatformIO environment defines one PROFILE_* flag (see platformio.ini).

#if defined(PROFILE_ESP32_C3_SUPERMINI)
#include "app/profiles/Esp32C3SuperMini.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kEsp32C3SuperMini; }
#elif defined(PROFILE_ESP32_DEVKIT_V1)
#include "app/profiles/Esp32DevKitV1.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kEsp32DevKitV1; }
#elif defined(PROFILE_EXAMPLE_SENSOR_NODE)
#include "app/profiles/ExampleSensorNode.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kExampleSensorNode; }
#else
#include "app/profiles/Esp32UDevKit.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kEsp32UDevKit; }
#endif
