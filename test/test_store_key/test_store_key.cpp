#include <gtest/gtest.h>

#include <set>
#include <string>

#include "core/Settings.h"
#include "core/StoreKey.h"

using namespace CE::Core;

namespace
{
    TEST(NvsKeyTest, AShortKeyIsKeptAsItIs)
    {
        EXPECT_EQ(NvsKey("pump.isOn"), "pump.isOn");
        EXPECT_EQ(NvsKey("remote.settings"), "remote.settings");   // exactly 15 characters
    }

    TEST(NvsKeyTest, ALongKeyBecomesAHashThatFits)
    {
        const std::string key = NvsKey("set.filteredDistanceOffsetCm");
        EXPECT_EQ(key.size(), 9u);
        EXPECT_EQ(key[0], '#');
        EXPECT_EQ(key, NvsKey("set.filteredDistanceOffsetCm"));    // always the same
        EXPECT_NE(key, NvsKey("set.filteredDistanceOffsetCn"));
    }

    TEST(NvsKeyTest, EveryKeyTheFirmwareUsesFitsAndNoTwoShareOne)
    {
        std::set<std::string> originals = {"pump.isOn", "pump.cd", "pump.tOn", "pump.tOff", "pump.tCd", "auth.user", "auth.salt", "auth.hash",
                                           "wifi.ssid", "wifi.pass", "remote.addr", "remote.settings", "node.rev", "ota.res", "ota.why",
                                           "store.v", "set.pumpAutomatic"};
        for (size_t i = 0; i < SettingFieldCount(); ++i)
        {
            originals.insert(std::string("set.") + SettingFieldAt(i).name);
            originals.insert(std::string("node.") + SettingFieldAt(i).name);
        }

        std::set<std::string> mapped;
        for (const std::string& original : originals)
        {
            const std::string key = NvsKey(original.c_str());
            EXPECT_LE(key.size(), kMaxNvsKeyLength) << original;
            EXPECT_TRUE(mapped.insert(key).second) << original << " collides";
        }
    }
}

#include "../support/Main.h"
