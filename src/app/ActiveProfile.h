#pragma once

// The profile this firmware is built for. Each PlatformIO environment defines one PROFILE_* flag (see platformio.ini).

#if defined(PROFILE_SENSOR_NODE)
#include "app/profiles/SensorNode.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kSensorNode; }
#else
#include "app/profiles/EspWroverKit.h"
namespace CE::App { inline constexpr const Profile& kActiveProfile = kEspWroverKit; }
#endif
