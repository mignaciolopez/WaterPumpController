#pragma once

#include <string>
#include <vector>

#include "app/Profile.h"

namespace CE::App
{
    struct ProfileReport
    {
        std::vector<std::string> errors;     // the firmware refuses to start
        std::vector<std::string> warnings;   // allowed, but probably not what was meant
    };

    /// Looks for impossible or doubtful combinations in a profile. No hardware needed.
    ProfileReport CheckProfile(const Profile& profile);
}
