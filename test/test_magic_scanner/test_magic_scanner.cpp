#include <gtest/gtest.h>

#include <string>

#include "core/MagicScanner.h"

using CE::Core::MagicScanner;

namespace
{
    void Feed(MagicScanner& scanner, const std::string& text)
    {
        scanner.Feed(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    }

    TEST(MagicScannerTest, FindsTheTextInOneChunk)
    {
        MagicScanner scanner("WPC-IMAGE");
        Feed(scanner, "xxxxWPC-IMAGEyyyy");
        EXPECT_TRUE(scanner.Found());
    }

    TEST(MagicScannerTest, FindsTheTextSplitBetweenChunks)
    {
        MagicScanner scanner("WPC-IMAGE");
        Feed(scanner, "data WPC-IM");
        EXPECT_FALSE(scanner.Found());
        Feed(scanner, "AGE more");
        EXPECT_TRUE(scanner.Found());
    }

    TEST(MagicScannerTest, FindsTheTextSplitOneByteAtATime)
    {
        MagicScanner scanner("WPC-IMAGE");
        for (const char c : std::string("..WPC-IMAGE.."))
            Feed(scanner, std::string(1, c));
        EXPECT_TRUE(scanner.Found());
    }

    TEST(MagicScannerTest, DoesNotFindItWhenItIsNotThere)
    {
        MagicScanner scanner("WPC-IMAGE");
        Feed(scanner, "WPC-IMAG");
        Feed(scanner, "X and some other WPC-IMA");
        EXPECT_FALSE(scanner.Found());
    }

    TEST(MagicScannerTest, StaysFoundOnceFound)
    {
        MagicScanner scanner("AB");
        Feed(scanner, "AB");
        Feed(scanner, "zzzz");
        EXPECT_TRUE(scanner.Found());
    }
}

#include "../support/Main.h"
