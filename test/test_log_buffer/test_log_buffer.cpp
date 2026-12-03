#include <gtest/gtest.h>

#include "core/LogBuffer.h"

using namespace CE::Core;

TEST(LogBufferTest, RemembersWhichLinesComeFromALibrary)
{
    LogBuffer log;
    log.Add(1, LogLevel::Info, "A", "ours");
    log.Add(2, LogLevel::Info, "wifi", "theirs", true);

    const auto lines = log.Since(0, 10);
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_FALSE(lines[0].system);
    EXPECT_TRUE(lines[1].system);
}

TEST(LogBufferTest, KeepsLinesInOrderWithGrowingNumbers)
{
    LogBuffer log;
    log.Add(10, LogLevel::Info, "A", "one");
    log.Add(20, LogLevel::Warn, "B", "two");

    const auto lines = log.Since(0, 10);
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[0].seq, 1u);
    EXPECT_EQ(lines[1].message, "two");
    EXPECT_EQ(lines[1].level, LogLevel::Warn);
    EXPECT_EQ(log.LastSeq(), 2u);
}

TEST(LogBufferTest, SinceReturnsOnlyNewerLines)
{
    LogBuffer log;
    for (int i = 0; i < 5; ++i) log.Add(i, LogLevel::Info, "T", "x");
    EXPECT_EQ(log.Since(3, 10).size(), 2u);
    EXPECT_TRUE(log.Since(5, 10).empty());
}

TEST(LogBufferTest, SinceHonoursTheLimitKeepingTheOldestFirst)
{
    LogBuffer log;
    for (int i = 0; i < 5; ++i) log.Add(i, LogLevel::Info, "T", "x");
    const auto lines = log.Since(0, 2);
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[0].seq, 1u);
}

TEST(LogBufferTest, DropsTheOldestWhenFullButKeepsNumbering)
{
    LogBuffer log;
    for (size_t i = 0; i < LogBuffer::kMaxLines + 10; ++i) log.Add(0, LogLevel::Info, "T", "x");
    const auto lines = log.Since(0, 1000);
    ASSERT_EQ(lines.size(), LogBuffer::kMaxLines);
    EXPECT_EQ(lines.front().seq, 11u);
    EXPECT_EQ(lines.back().seq, LogBuffer::kMaxLines + 10);
}

TEST(LogBufferTest, TruncatesLongMessagesAndToleratesNull)
{
    LogBuffer log;
    log.Add(0, LogLevel::Info, nullptr, std::string(1000, 'a').c_str());
    log.Add(0, LogLevel::Info, "T", nullptr);
    const auto lines = log.Since(0, 10);
    EXPECT_EQ(lines[0].message.size(), LogBuffer::kMaxMessage);
    EXPECT_EQ(lines[0].tag, "");
    EXPECT_EQ(lines[1].message, "");
}

TEST(LogBufferTest, LinesCarryTheTimeOfDayOnceTheClockIsSet)
{
    LogBuffer log;
    log.Add(1, LogLevel::Info, "A", "no time source yet");

    int64_t now = 0;                                           // the clock is not set
    log.SetTimeSource([&now] { return now; });
    log.Add(2, LogLevel::Info, "A", "clock not set");
    now = 1795875075;
    log.Add(3, LogLevel::Info, "A", "clock set");

    const auto lines = log.Since(0, 10);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0].epochS, 0);
    EXPECT_EQ(lines[1].epochS, 0);
    EXPECT_EQ(lines[2].epochS, 1795875075);
}

TEST(LogBufferTest, AnAnswerCanBeBoundedInBytes)
{
    LogBuffer log;
    const std::string text(150, 'x');
    for (int i = 0; i < 40; ++i) log.Add(i, LogLevel::Info, "REST", text.c_str());

    const auto lines = log.Since(0, 100, 1000);                 // about 214 bytes a line: four of them fit
    EXPECT_EQ(lines.size(), 4u);
    EXPECT_EQ(lines.front().seq, 1u);
    EXPECT_EQ(lines.back().seq, 4u);                            // the rest comes with the next ask, from line 4 on

    const auto next = log.Since(lines.back().seq, 100, 1000);
    EXPECT_EQ(next.front().seq, 5u);                            // nothing lost, nothing repeated
}

TEST(LogBufferTest, ABoundedAnswerAlwaysHasAtLeastOneLine)
{
    LogBuffer log;
    log.Add(1, LogLevel::Info, "A", std::string(180, 'y').c_str());
    log.Add(2, LogLevel::Info, "A", "short");

    EXPECT_EQ(log.Since(0, 100, 10).size(), 1u);                // bigger than the budget, but never an empty answer that would never end
}

#include "../support/Main.h"
