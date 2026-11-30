#pragma once

// The profile this firmware is built for. Each PlatformIO environment defines one PROFILE_* flag (see platformio.ini).

#if defined(PROFILE_EXAMPLE_SENSOR_NODE)
#include "app/profiles/ExampleSensorNode.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kExampleSensorNode; }
#else
#include "app/profiles/EspWroverKit.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kEspWroverKit; }
#endif
