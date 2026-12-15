#include <gtest/gtest.h>

#include "../support/Fakes.h"
#include "core/Messages.h"
#include "core/Settings.h"

using namespace CE;
using namespace CE::Core;

TEST(SettingsTest, DefaultsAreConsistent)
{
    EXPECT_TRUE(IsConsistent(Settings{}));
}

TEST(SettingsTest, EveryFieldInTheTableIsFindableAndWithinItsOwnRange)
{
    const Settings defaults;
    for (size_t i = 0; i < SettingFieldCount(); ++i)
    {
        const auto& field = SettingFieldAt(i);
        EXPECT_EQ(FindSettingField(field.name), &field);
        EXPECT_GE(defaults.*(field.member), field.min) << field.name;
        EXPECT_LE(defaults.*(field.member), field.max) << field.name;
    }
}

TEST(SettingsTest, AllSettingsFitInOneCommand)
{
    // A client may read all settings and send them back in one settings.set.
    EXPECT_LE(SettingFieldCount(), Command::kMaxSettingValues);
}

TEST(SettingsTest, SetAndGetAField)
{
    Settings s;

    EXPECT_EQ(SetSetting(s, "pumpMaxTimeOnM", 30), SettingResult::Ok);

    int64_t value = 0;
    EXPECT_TRUE(GetSetting(s, "pumpMaxTimeOnM", value));
    EXPECT_EQ(value, 30);
}

TEST(SettingsTest, NegativeValuesAreAllowedWhereTheRangeAllowsThem)
{
    Settings s;

    EXPECT_EQ(SetSetting(s, "utcOffsetHours", -5), SettingResult::Ok);
    EXPECT_EQ(s.utcOffsetHours, -5);
    EXPECT_EQ(SetSetting(s, "utcOffsetHours", -13), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "utcOffsetHours", 15), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "medianWindow", -1), SettingResult::OutOfRange);
}

TEST(SettingsTest, EverySettingSurvivesARestartTheRgbAndBatteryOnesToo)
{
    // What the owner saved is read back after a reboot or a power cut: every field of the table goes to the store and comes back.
    Fakes::FakeStore store;
    Settings saved;
    ASSERT_EQ(SetSetting(saved, "ledDayPercent", 55), SettingResult::Ok);
    ASSERT_EQ(SetSetting(saved, "ledNightPercent", 0), SettingResult::Ok);
    ASSERT_EQ(SetSetting(saved, "batteryType", 1), SettingResult::Ok);
    ASSERT_EQ(SetSetting(saved, "batterySamples", 40), SettingResult::Ok);
    ASSERT_TRUE(SaveSettings(store, saved));

    Settings loaded;
    LoadSettings(store, loaded);
    EXPECT_EQ(loaded.ledDayPercent, 55);
    EXPECT_EQ(loaded.ledNightPercent, 0);
    EXPECT_EQ(loaded.batteryType, 1);
    EXPECT_EQ(loaded.batterySamples, 40);

    for (size_t i = 0; i < SettingFieldCount(); ++i)                    // and nothing else was lost on the way
        EXPECT_EQ(loaded.*(SettingFieldAt(i).member), saved.*(SettingFieldAt(i).member)) << SettingFieldAt(i).name;
}

TEST(SettingsTest, NegativeValuesRoundTripThroughTheStore)
{
    Fakes::FakeStore store;
    Settings saved;
    ASSERT_EQ(SetSetting(saved, "utcOffsetHours", -4), SettingResult::Ok);
    ASSERT_TRUE(SaveSettings(store, saved));

    Settings loaded;
    LoadSettings(store, loaded);

    EXPECT_EQ(loaded.utcOffsetHours, -4);
}

TEST(SettingsTest, ThePumpModeDefaultsToTheXkcSensorsAndTheNewSettingsHaveSensibleRanges)
{
    Settings s;
    EXPECT_EQ(s.pumpMode, PumpDrive::Xkc);
    EXPECT_EQ(s.pumpAtNight, 1);
    EXPECT_EQ(s.levelStopPercent, 95);
    EXPECT_EQ(s.levelLostStopS, 60);
    EXPECT_EQ(s.levelConfirmS, 10);
    EXPECT_EQ(s.logLibraryLines, 1);
    EXPECT_EQ(SetSetting(s, "logLibraryLines", 2), SettingResult::OutOfRange);

    EXPECT_EQ(SetSetting(s, "pumpMode", 3), SettingResult::Inconsistent);      // the XKC heights are not set
    EXPECT_EQ(SetSetting(s, "pumpMode", 4), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "pumpAtNight", 2), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "levelStopPercent", 0), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "levelStopPercent", 100), SettingResult::Ok);
    EXPECT_EQ(SetSetting(s, "levelLostStopS", 4), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "levelConfirmS", 0), SettingResult::Ok);
    EXPECT_EQ(SetSetting(s, "levelConfirmS", 601), SettingResult::OutOfRange);
}

TEST(SettingsTest, AnOldSavedAutomaticSettingBecomesThePumpMode)
{
    Fakes::FakeStore store;
    store.values["set.pumpAutomatic"] = 0;
    Settings manual;
    LoadSettings(store, manual);
    EXPECT_EQ(manual.pumpMode, PumpDrive::Manual);

    store.values["set.pumpAutomatic"] = 1;
    Settings automatic;
    LoadSettings(store, automatic);
    EXPECT_EQ(automatic.pumpMode, PumpDrive::Xkc);

    store.values["set.pumpMode"] = 2;                    // a saved mode wins over the old setting
    Settings level;
    LoadSettings(store, level);
    EXPECT_EQ(level.pumpMode, PumpDrive::Level);
}

TEST(SettingsTest, TheXkcAndLevelModeNeedsBothXkcHeightsWithTheLowOneBelowTheHighOne)
{
    Settings s;
    EXPECT_EQ(s.xkcLowCm, 0);
    EXPECT_EQ(s.xkcHighCm, 0);

    const SettingUpdate together[] = {{"pumpMode", 3}, {"xkcLowCm", 40}, {"xkcHighCm", 120}};
    EXPECT_EQ(SetSettings(s, together, 3), SettingResult::Ok);          // the heights and the mode in one update

    EXPECT_EQ(SetSetting(s, "xkcHighCm", 40), SettingResult::Inconsistent);     // not above the low one
    EXPECT_EQ(SetSetting(s, "xkcLowCm", 0), SettingResult::Inconsistent);       // not set
    EXPECT_EQ(SetSetting(s, "xkcHighCm", 451), SettingResult::OutOfRange);
    EXPECT_EQ(s.xkcLowCm, 40);
    EXPECT_EQ(s.xkcHighCm, 120);

    EXPECT_EQ(SetSetting(s, "pumpMode", 1), SettingResult::Ok);         // in the other modes they may be anything
    EXPECT_EQ(SetSetting(s, "xkcLowCm", 0), SettingResult::Ok);
}

TEST(SettingsTest, ADeviceThatSavedTheXkcAndLevelModeWithoutTheHeightsGoesBackToTheXkcMode)
{
    Fakes::FakeStore store;
    store.values["set.pumpMode"] = 3;
    store.values["set.pumpAtNight"] = 0;                  // the rest of what it saved is kept
    Settings loaded;
    LoadSettings(store, loaded);
    EXPECT_EQ(loaded.pumpMode, PumpDrive::Xkc);
    EXPECT_EQ(loaded.pumpAtNight, 0);

    store.values["set.xkcLowCm"] = 40;
    store.values["set.xkcHighCm"] = 120;
    Settings withHeights;
    LoadSettings(store, withHeights);
    EXPECT_EQ(withHeights.pumpMode, PumpDrive::XkcAndLevel);
}

TEST(SettingsTest, TheTestThatTheWaterRisesLooksAtThreeReadingsAndCanBeTurnedOff)
{
    Settings s;
    EXPECT_EQ(s.pumpProveReadings, 3);

    const SettingUpdate off[] = {{"pumpProveReadings", 0}};
    EXPECT_EQ(SetSettings(s, off, 1), SettingResult::Ok);
    EXPECT_EQ(s.pumpProveReadings, 0);

    const SettingUpdate many[] = {{"pumpProveReadings", 20}};
    EXPECT_EQ(SetSettings(s, many, 1), SettingResult::Ok);

    const SettingUpdate tooMany[] = {{"pumpProveReadings", 21}};
    EXPECT_NE(SetSettings(s, tooMany, 1), SettingResult::Ok);
    const SettingUpdate negative[] = {{"pumpProveReadings", -1}};
    EXPECT_NE(SetSettings(s, negative, 1), SettingResult::Ok);
    EXPECT_EQ(s.pumpProveReadings, 20);
}

TEST(SettingsTest, TheLedBrightnessIsAPercentByDayAndByNight)
{
    Settings s;
    const SettingUpdate dim[] = {{"ledDayPercent", 60}, {"ledNightPercent", 0}};
    EXPECT_EQ(SetSettings(s, dim, 2), SettingResult::Ok);
    EXPECT_EQ(s.ledDayPercent, 60);
    EXPECT_EQ(s.ledNightPercent, 0);

    const SettingUpdate over[] = {{"ledNightPercent", 101}};
    EXPECT_NE(SetSettings(s, over, 1), SettingResult::Ok);
    const SettingUpdate under[] = {{"ledDayPercent", -1}};
    EXPECT_NE(SetSettings(s, under, 1), SettingResult::Ok);
    EXPECT_EQ(s.ledDayPercent, 60);
}

TEST(SettingsTest, UnknownFieldIsRejected)
{
    Settings s;

    EXPECT_EQ(SetSetting(s, "nope", 1), SettingResult::UnknownField);
    int64_t value = 0;
    EXPECT_FALSE(GetSetting(s, "nope", value));
}

TEST(SettingsTest, OutOfRangeIsRejectedAndSettingsUnchanged)
{
    Settings s;

    EXPECT_EQ(SetSetting(s, "medianWindow", 16), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "medianWindow", 0), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "medianWindow", -1), SettingResult::OutOfRange);
    EXPECT_EQ(s.medianWindow, 5);
}

TEST(SettingsTest, InconsistentLevelsAreRejected)
{
    Settings s;

    EXPECT_EQ(SetSetting(s, "minLevelCm", 140), SettingResult::Inconsistent); // min == height
    EXPECT_EQ(SetSetting(s, "criticalLevelCm", 50), SettingResult::Inconsistent); // critical == min
    EXPECT_EQ(s.minLevelCm, 50);
}

TEST(SettingsTest, BatchIsAtomicAndAllowsMovingRelatedFieldsTogether)
{
    Settings s;
    const SettingUpdate good[] = {{"minLevelCm", 90}, {"distanceMarginCm", 4}, {"criticalLevelCm", 80}};
    EXPECT_EQ(SetSettings(s, good, 3), SettingResult::Ok);
    EXPECT_EQ(s.minLevelCm, 90);

    const SettingUpdate bad[] = {{"pumpMaxTimeOnM", 5}, {"medianWindow", 99}};
    EXPECT_EQ(SetSettings(s, bad, 2), SettingResult::OutOfRange);
    EXPECT_EQ(s.pumpMaxTimeOnM, 20); // first update of the failed batch was not applied
}

TEST(SettingsTest, SaveThenLoadRoundTrips)
{
    Fakes::FakeStore store;
    Settings saved;
    ASSERT_EQ(SetSetting(saved, "pumpCooldownTimeM", 45), SettingResult::Ok);
    ASSERT_TRUE(SaveSettings(store, saved));

    Settings loaded;
    LoadSettings(store, loaded);

    EXPECT_EQ(loaded.pumpCooldownTimeM, 45);
}

TEST(SettingsTest, LoadKeepsDefaultsForMissingAndInvalidValues)
{
    Fakes::FakeStore store;
    store.values["set.medianWindow"] = 999; // out of range
    store.values["set.pumpMaxTimeOnM"] = 30;

    Settings s;
    LoadSettings(store, s);

    EXPECT_EQ(s.medianWindow, 5);
    EXPECT_EQ(s.pumpMaxTimeOnM, 30);
    EXPECT_EQ(s.heightCm, 140);
}

TEST(SettingsTest, LoadIgnoresStoredDataThatIsInconsistent)
{
    Fakes::FakeStore store;
    store.values["set.minLevelCm"] = 200;

    Settings s;
    LoadSettings(store, s);

    EXPECT_EQ(s.minLevelCm, 50);
}

TEST(SettingsTest, SavingSettingsCommitsOnce)
{
    Fakes::FakeStore store;

    ASSERT_TRUE(SaveSettings(store, Settings{}));

    EXPECT_EQ(store.commitCount, 1);   // one flash write for all the settings, not one per setting
}

TEST(SettingsTest, SaveReportsACommitFailure)
{
    Fakes::FakeStore store;
    store.failCommits = true;

    EXPECT_FALSE(SaveSettings(store, Settings{}));
}

TEST(SettingsTest, SaveReportsStoreFailure)
{
    Fakes::FakeStore store;
    store.failWrites = true;

    EXPECT_FALSE(SaveSettings(store, Settings{}));
}

TEST(SettingsTest, PumpConfigConvertsMinutesToSeconds)
{
    Settings s;
    s.pumpMaxTimeOnM = 2;
    s.pumpCooldownTimeM = 3;
    s.pumpHoldS = 7;

    const PumpConfig c = PumpConfigFrom(s);

    EXPECT_EQ(c.maxOnTimeS, 120u);
    EXPECT_EQ(c.cooldownS, 180u);
    EXPECT_EQ(c.minRunTimeS, 7u);
    EXPECT_EQ(c.minRestartIntervalS, 7u);
}

TEST(SettingsTest, LevelIsHeightMinusDistanceAndOffsetClamped)
{
    Settings s; // height 140
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(40.0f, s), 100.0f);

    s.filteredDistanceOffsetCm = 5;
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(40.0f, s), 95.0f);

    EXPECT_FLOAT_EQ(LevelFromDistanceCm(500.0f, s), 0.0f);
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(0.0f, s), 135.0f);
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(-50.0f, s), 138.0f);   // never above the highest level (no sensor range known: only the margin)
}

TEST(SettingsTest, TheTankIsFullWhereTheSensorCanStillRead)
{
    Settings s;                       // height 140, margin 2
    const SensorRange a02yyuw{3.0f, 450.0f};

    EXPECT_FLOAT_EQ(MaxLevelCm(s, a02yyuw), 135.0f);                 // 140 - (3 + 2)
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(5.0f, s, a02yyuw), 135.0f);  // the closest it is asked to read: 100 %
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(3.0f, s, a02yyuw), 135.0f);  // inside the margin: still 100 %, never above it
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(6.0f, s, a02yyuw), 134.0f);

    s.distanceMarginCm = 0;
    EXPECT_FLOAT_EQ(MaxLevelCm(s, a02yyuw), 137.0f);

    s.heightCm = 20;                  // a tank 20 cm deep, water at 5 cm from the sensor: full
    s.distanceMarginCm = 2;
    EXPECT_FLOAT_EQ(MaxLevelCm(s, a02yyuw), 15.0f);
    EXPECT_FLOAT_EQ(LevelFromDistanceCm(5.0f, s, a02yyuw) / MaxLevelCm(s, a02yyuw), 1.0f);
}

TEST(SettingsTest, TheCpuSpeedIsTheDevicesDefaultUntilSetToOneTheChipHas)
{
    Settings s;
    EXPECT_EQ(s.cpuMhz, 0);

    for (const int64_t mhz : {80, 160, 240, 0})
        EXPECT_EQ(SetSetting(s, "cpuMhz", mhz), SettingResult::Ok) << mhz;
    EXPECT_EQ(SetSetting(s, "cpuMhz", 100), SettingResult::Inconsistent);      // not a speed the chip has
    EXPECT_EQ(SetSetting(s, "cpuMhz", 241), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "cpuMhz", -1), SettingResult::OutOfRange);
    EXPECT_EQ(s.cpuMhz, 0);
}

TEST(SettingsTest, TheSensorNodeIsAskedSlowerWhileThePumpIsOff)
{
    const Settings s;
    EXPECT_EQ(s.remotePollIdleS, 30);
    EXPECT_EQ(s.remotePollActiveS, 5);
    EXPECT_LT(s.remotePollIdleS, s.remoteTimeoutIdleS);
    EXPECT_LT(s.remotePollActiveS, s.remoteTimeoutActiveS);
}

TEST(SettingsTest, EveryPaceHasAnIdleAndAnActiveValueAndTheActiveOneIsTheFasterOrEqual)
{
    Settings s;
    EXPECT_EQ(s.radarDelayIdleS, 10);
    EXPECT_EQ(s.radarDelayActiveS, 1);
    EXPECT_EQ(s.xkcReadIdleS, 2);
    EXPECT_EQ(s.xkcReadActiveS, 1);

    EXPECT_EQ(SetSetting(s, "radarDelayActiveS", 11), SettingResult::Inconsistent);    // slower than the idle one
    EXPECT_EQ(SetSetting(s, "radarDelayIdleS", 0), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "radarDelayIdleS", 1), SettingResult::Ok);
    EXPECT_EQ(SetSetting(s, "radarDelayIdleS", 3601), SettingResult::OutOfRange);

    EXPECT_EQ(SetSetting(s, "xkcReadActiveS", 3), SettingResult::Inconsistent);
    EXPECT_EQ(SetSetting(s, "xkcReadIdleS", 61), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "xkcReadIdleS", 5), SettingResult::Ok);
    EXPECT_EQ(SetSetting(s, "xkcReadActiveS", 5), SettingResult::Ok);

    EXPECT_EQ(SetSetting(s, "remotePollActiveS", 31), SettingResult::Inconsistent);
}

TEST(SettingsTest, EachPollStaysBelowItsOwnTimeout)
{
    Settings s;
    EXPECT_EQ(SetSetting(s, "remotePollIdleS", 40), SettingResult::Inconsistent);      // the idle timeout is 40: not below it
    EXPECT_EQ(SetSetting(s, "remotePollIdleS", 39), SettingResult::Ok);
    EXPECT_EQ(SetSetting(s, "remotePollIdleS", 121), SettingResult::OutOfRange);
    EXPECT_EQ(SetSetting(s, "remotePollActiveS", 10), SettingResult::Inconsistent);    // the active timeout is 10
    EXPECT_EQ(SetSetting(s, "remotePollActiveS", 9), SettingResult::Ok);

    const SettingUpdate both[] = {{"remoteTimeoutIdleS", 100}, {"remotePollIdleS", 90}};   // raising both is one change
    EXPECT_EQ(SetSettings(s, both, 2), SettingResult::Ok);
    EXPECT_EQ(SetSetting(s, "remoteTimeoutIdleS", 90), SettingResult::Inconsistent);
    EXPECT_EQ(SetSetting(s, "remoteTimeoutActiveS", 9), SettingResult::Inconsistent);
}

TEST(SettingsTest, TheOldPaceSettingsAreGoneAndASavedOneIsIgnored)
{
    Settings s;
    EXPECT_EQ(SetSetting(s, "remotePollS", 5), SettingResult::UnknownField);
    EXPECT_EQ(SetSetting(s, "remoteTimeoutS", 10), SettingResult::UnknownField);
    EXPECT_EQ(SetSetting(s, "radarDelayS", 1), SettingResult::UnknownField);

    Fakes::FakeStore store;
    store.SetI64("set.remoteTimeoutS", 3);
    store.SetI64("set.remotePollS", 2);
    store.SetI64("set.heightCm", 99);
    store.Commit();
    Settings loaded;
    LoadSettings(store, loaded);
    EXPECT_EQ(loaded.heightCm, 99);                         // the rest of what was saved is kept
    EXPECT_EQ(loaded.remoteTimeoutIdleS, 40);               // the new ones start with their defaults
}

#include "../support/Main.h"
