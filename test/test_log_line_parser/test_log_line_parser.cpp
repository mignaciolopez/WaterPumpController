#include <gtest/gtest.h>

#include "core/LogLineParser.h"

using namespace CE::Core;

TEST(LogLineParserTest, AFirmwareLineKeepsItsOwnTagAndIsNotASystemLine)
{
    const auto line = ParseLogLine("[ 60448][I][EspLog.cpp:14] Log(): [REST] GET /api/v1/log?after=47 -> 200\r\n");

    EXPECT_EQ(line.level, LogLevel::Info);
    EXPECT_EQ(line.tag, "REST");
    EXPECT_EQ(line.message, "GET /api/v1/log?after=47 -> 200");
    EXPECT_FALSE(line.system);
}

TEST(LogLineParserTest, ATagWithSpacesAndEveryLevelAreRead)
{
    EXPECT_EQ(ParseLogLine("[    1][E][EspLog.cpp:14] Log(): [XKC_Y23 Low] broken").level, LogLevel::Error);
    EXPECT_EQ(ParseLogLine("[    1][W][EspLog.cpp:14] Log(): [XKC_Y23 Low] hmm").level, LogLevel::Warn);
    EXPECT_EQ(ParseLogLine("[    1][D][EspLog.cpp:14] Log(): [X] d").level, LogLevel::Debug);
    EXPECT_EQ(ParseLogLine("[    1][V][EspLog.cpp:14] Log(): [X] v").level, LogLevel::Debug);

    const auto line = ParseLogLine("[    1][I][EspLog.cpp:14] Log(): [XKC_Y23 Low] Setup on GPIO 26: true");
    EXPECT_EQ(line.tag, "XKC_Y23 Low");
    EXPECT_EQ(line.message, "Setup on GPIO 26: true");
}

TEST(LogLineParserTest, ALibraryLineIsASystemLineTaggedWithItsFile)
{
    const auto line = ParseLogLine("[118471][E][HTTPClient.cpp:1234] connect(): connection refused");

    EXPECT_EQ(line.level, LogLevel::Error);
    EXPECT_EQ(line.tag, "HTTPClient.cpp");
    EXPECT_EQ(line.message, "connect(): connection refused");
    EXPECT_TRUE(line.system);
}

TEST(LogLineParserTest, AnEspIdfLineIsASystemLineTaggedWithItsComponent)
{
    const auto line = ParseLogLine("W (12345) wifi: bcn_timeout,ap_probe_send_start\n");

    EXPECT_EQ(line.level, LogLevel::Warn);
    EXPECT_EQ(line.tag, "wifi");
    EXPECT_EQ(line.message, "bcn_timeout,ap_probe_send_start");
    EXPECT_TRUE(line.system);
}

TEST(LogLineParserTest, ColourCodesAreIgnored)
{
    const auto arduino = ParseLogLine("\033[0;32m[ 1000][I][EspLog.cpp:14] Log(): [Pump] ON\033[0m\r\n");
    EXPECT_EQ(arduino.level, LogLevel::Info);
    EXPECT_EQ(arduino.tag, "Pump");
    EXPECT_EQ(arduino.message, "ON");

    const auto idf = ParseLogLine("\033[0;31mE (5) esp_netif: failed\033[0m\n");
    EXPECT_EQ(idf.level, LogLevel::Error);
    EXPECT_EQ(idf.tag, "esp_netif");
    EXPECT_EQ(idf.message, "failed");
}

TEST(LogLineParserTest, AFirmwareLineWithoutATagKeepsItsText)
{
    const auto line = ParseLogLine("[ 1000][I][EspLog.cpp:14] Log(): plain text");

    EXPECT_EQ(line.tag, "");
    EXPECT_EQ(line.message, "plain text");
    EXPECT_FALSE(line.system);
}

TEST(LogLineParserTest, AnythingElseIsAnInfoSystemLineWithoutATag)
{
    const auto line = ParseLogLine("ets Jun  8 2016 00:22:57\r\n");

    EXPECT_EQ(line.level, LogLevel::Info);
    EXPECT_EQ(line.tag, "");
    EXPECT_EQ(line.message, "ets Jun  8 2016 00:22:57");
    EXPECT_TRUE(line.system);

    EXPECT_EQ(ParseLogLine(nullptr).message, "");
    EXPECT_EQ(ParseLogLine("").message, "");
    EXPECT_EQ(ParseLogLine("[abc][I][x] y").message, "[abc][I][x] y");      // not a timestamp
    EXPECT_EQ(ParseLogLine("I (12x) tag: m").message, "I (12x) tag: m");    // not a time
}

#include "../support/Main.h"
