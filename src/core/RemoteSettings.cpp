#include "core/RemoteSettings.h"

#include <cstdio>
#include <cstring>

namespace CE::Core
{
    namespace
    {
        constexpr const char* kSensorSettings[] = {
            "heightCm", "minLevelCm", "criticalLevelCm", "levelStopPercent", "distanceMarginCm", "filteredDistanceOffsetCm",
            "radarDelayIdleS", "radarDelayActiveS", "medianWindow", "weatherDelayS", "xkcConfirmS", "xkcReadIdleS", "xkcReadActiveS"};

        bool Key(char* buffer, const size_t size, const char* name)
        {
            const int written = std::snprintf(buffer, size, "node.%s", name);
            return written > 0 && static_cast<size_t>(written) < size;
        }
    }

    bool IsSensorSetting(const char* name)
    {
        for (const char* sensor : kSensorSettings)
            if (std::strcmp(sensor, name) == 0) return true;
        return false;
    }

    bool SaveRemoteSettings(IStore& store, const Settings& values, const uint32_t nodeRevision)
    {
        char key[48];
        bool ok = true;
        for (const char* name : kSensorSettings)
        {
            int64_t value = 0;
            if (!GetSetting(values, name, value) || !Key(key, sizeof key, name) || !store.SetI64(key, value)) ok = false;
        }
        ok = ok && store.SetI64("node.rev", static_cast<int64_t>(nodeRevision));
        return ok && store.Commit();
    }

    bool LoadRemoteSettings(const IStore& store, Settings& values, uint32_t& nodeRevision)
    {
        char key[48];
        Settings loaded = values;
        size_t found = 0;
        for (const char* name : kSensorSettings)
        {
            int64_t value = 0;
            if (!Key(key, sizeof key, name) || !store.GetI64(key, value)) continue;
            if (AssignSetting(loaded, name, value)) ++found;
        }
        if (found != sizeof(kSensorSettings) / sizeof(kSensorSettings[0])) return false;   // a copy is all or nothing

        int64_t revision = 0;
        store.GetI64("node.rev", revision);
        values = loaded;
        nodeRevision = static_cast<uint32_t>(revision);
        return true;
    }
}
