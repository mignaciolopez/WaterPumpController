#include <gtest/gtest.h>

#include "core/Schedule.h"

using CE::Core::PeriodElapsed;

namespace
{
    TEST(ScheduleTest, NotElapsedBeforeThePeriod)
    {
        EXPECT_FALSE(PeriodElapsed(10999, 1000, 10000));
    }

    TEST(ScheduleTest, ElapsedAtAndAfterThePeriod)
    {
        EXPECT_TRUE(PeriodElapsed(11000, 1000, 10000));
        EXPECT_TRUE(PeriodElapsed(50000, 1000, 10000));
    }

    TEST(ScheduleTest, ASmallerPeriodTakesEffectAtOnce)
    {
        // 20 s since the last reading: with a 30 s period it is not due, after changing it to 10 s it is.
        EXPECT_FALSE(PeriodElapsed(21000, 1000, 30000));
        EXPECT_TRUE(PeriodElapsed(21000, 1000, 10000));
    }

    TEST(ScheduleTest, ALargerPeriodPostponesTheNextOne)
    {
        EXPECT_TRUE(PeriodElapsed(31000, 1000, 30000));
        EXPECT_FALSE(PeriodElapsed(31000, 1000, 120000));
    }

    TEST(ScheduleTest, WorksAcrossTheCounterWrappingAround)
    {
        const uint32_t last = 0xFFFFFF00u;   // 256 ms before the wrap
        EXPECT_FALSE(PeriodElapsed(1000, last, 2000));    // 1256 ms later
        EXPECT_TRUE(PeriodElapsed(1800, last, 2000));     // 2056 ms later
    }
}

#include "../support/Main.h"
