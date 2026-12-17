// Copyright 2017 Elias Kosunen
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// This file is a part of scnlib:
//     https://github.com/eliaskosunen/scnlib

#include "test_common.h"
#include "test_locale.h"

#include <scn/scan.h>
#include <scn/xchar.h>

namespace {

using namespace scn::test;

template <typename... Args>
std::tuple<testing::AssertionResult, Args...> do_test(
    std::string_view src,
    scn::scan_format_string<std::string_view, Args...> fmt)
{
    auto result = scn::scan<Args...>(src, fmt);
    if (!result) {
        return {testing::AssertionFailure()
                    << "scan failed with " << result.error().code() << ": "
                    << result.error().msg(),
                Args{}...};
    }
    if (result->begin() != src.end()) {
        return {testing::AssertionFailure() << "result iterator not at end",
                Args{}...};
    }
    return std::tuple_cat(std::tuple{testing::AssertionSuccess()},
                          result->values());
}

TEST(IntegerTest, SkipWhitespaceBeforeAndBetweenValues)
{
    auto [result, a, b] = do_test<int, unsigned>(" \n123 456", "{} {:u}");
    EXPECT_TRUE(result);
    EXPECT_EQ(a, 123);
    EXPECT_EQ(b, 456u);
}

TEST(IntegerTest, Pointer)
{
    char source_buf[64]{};
    int value{42};
    std::snprintf(source_buf, 64, "%p", static_cast<const void*>(&value));
    std::string_view source{source_buf};

    auto [result, val] = do_test<void*>(source, "{}");
    ASSERT_TRUE(result);
    ASSERT_NE(val, nullptr);
    EXPECT_EQ(val, &value);
    EXPECT_EQ(*static_cast<const int*>(val), value);
}

#if !SCN_DISABLE_LOCALE
TEST(IntegerTest, WonkyInputWithThsep)
{
    std::string_view input = "-0x,)27614,)24t14741";
    auto result = scn::scan<int>(input, "{:L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->begin(), input.begin() + 2);
    EXPECT_EQ(result->value(), 0);

    input = "-0b,28";
    result = scn::scan<int>(input, "{:L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->begin(), input.begin() + 2);
    EXPECT_EQ(result->value(), 0);
}

TEST(IntegerTest, TrailingThsepIsNotConsumedBeforeComma)
{
    const auto loc = make_grouping_locale<char>();

    auto result = scn::scan<int, int>(loc, "1, 2", "{:L}, {}");
    ASSERT_THAT(result, Succeeded());
    auto [first, second] = result->values();
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 2);
    EXPECT_THAT(result->range(), IsEmptyRange());
}
TEST(IntegerTest, TrailingThsepIsNotConsumedAfterGroups)
{
    const auto loc = make_grouping_locale<char>();

    std::string_view input = "12,345, x";
    auto result = scn::scan<int>(loc, input, "{:L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 12345);
    EXPECT_EQ(result->begin(), input.begin() + 6);
}
#endif

TEST(IntegerTest, BinaryFollowedByDec)
{
    EXPECT_TRUE(check_value<int>("0b12", "{}", 0, "b12"));
    EXPECT_TRUE(check_value<int>("0b12", "{:d}", 0, "b12"));
    EXPECT_TRUE(check_value<int>("0b12", "{:i}", 1, "2"));
    EXPECT_TRUE(check_value<int>("0b12", "{:b}", 1, "2"));
}
TEST(IntegerTest, BinaryNoPrefixFollowedByDec)
{
    EXPECT_TRUE(check_value<int>("12", "{}", 12, ""));
    EXPECT_TRUE(check_value<int>("12", "{:d}", 12, ""));
    EXPECT_TRUE(check_value<int>("12", "{:i}", 12, ""));
    EXPECT_TRUE(check_value<int>("12", "{:b}", 1, "2"));
}

TEST(IntegerTest, OctalFollowedByDec)
{
    EXPECT_TRUE(check_value<int>("078", "{}", 78, ""));
    EXPECT_TRUE(check_value<int>("078", "{:d}", 78, ""));
    EXPECT_TRUE(check_value<int>("078", "{:i}", 7, "8"));
    EXPECT_TRUE(check_value<int>("078", "{:o}", 7, "8"));
}
TEST(IntegerTest, OctalNoPrefixFollowedByDec)
{
    EXPECT_TRUE(check_value<int>("78", "{}", 78, ""));
    EXPECT_TRUE(check_value<int>("78", "{:d}", 78, ""));
    EXPECT_TRUE(check_value<int>("78", "{:i}", 78, ""));
    EXPECT_TRUE(check_value<int>("78", "{:o}", 7, "8"));
}
TEST(IntegerTest, OctalLongPrefixFollowedByDec)
{
    EXPECT_TRUE(check_value<int>("0o78", "{}", 0, "o78"));
    EXPECT_TRUE(check_value<int>("0o78", "{:d}", 0, "o78"));
    EXPECT_TRUE(check_value<int>("0o78", "{:i}", 7, "8"));
    EXPECT_TRUE(check_value<int>("0o78", "{:o}", 7, "8"));
}

TEST(IntegerTest, HexFollowedByNonDigit)
{
    EXPECT_TRUE(check_value<int>("0xfg", "{}", 0, "xfg"));
    EXPECT_TRUE(check_value<int>("0xfg", "{:d}", 0, "xfg"));
    EXPECT_TRUE(check_value<int>("0xfg", "{:i}", 0xf, "g"));
    EXPECT_TRUE(check_value<int>("0xfg", "{:x}", 0xf, "g"));
}
TEST(IntegerTest, HexNoPrefixFollowedByNonDigit)
{
    EXPECT_TRUE(check_value<int>("fg", "{:x}", 0xf, "g"));
    constexpr auto invalid_value = scn::scan_error::invalid_scanned_value;
    EXPECT_TRUE(check_error<int>("fg", "{}", invalid_value));
    EXPECT_TRUE(check_error<int>("fg", "{:d}", invalid_value));
    EXPECT_TRUE(check_error<int>("fg", "{:i}", invalid_value));
}

TEST(IntegerTest, UppercasePrefix)
{
    EXPECT_TRUE(check_value<int>("0X1F", "{:i}", 0x1f, ""));
}

// Only letters match case-insensitively in a base prefix.
// 0x10 is '0' (0x30) with the case bit (0x20) flipped, but isn't a letter,
// so it doesn't match the '0' of the prefix.
TEST(IntegerTest, PrefixDigitIsNotCaseFolded)
{
    EXPECT_TRUE(check_error<int>("\x10x1f", "{:i}",
                                 scn::scan_error::invalid_scanned_value));
}

// A wide character isn't matched to a prefix letter by its low byte alone.
// U+0158 has 'X' (0x58) as its low byte, but it isn't the prefix letter,
// so "0" is read as the value, and the character is left unread.
TEST(IntegerTest, WidePrefixLetterIsNotMatchedByLowByte)
{
    const std::wstring contiguous{L'0', L'Ř'};
    const auto non_contiguous = make_non_contiguous(contiguous);

    auto from_contiguous = scn::scan<int>(contiguous, L"{:i}");
    ASSERT_THAT(from_contiguous, Succeeded());
    EXPECT_EQ(from_contiguous->value(), 0);
    EXPECT_EQ(*from_contiguous->begin(), L'Ř');

    auto from_deque = scn::scan<int>(non_contiguous, L"{:i}");
    ASSERT_THAT(from_deque, Succeeded());
    EXPECT_EQ(from_deque->value(), 0);
    EXPECT_EQ(*from_deque->begin(), L'Ř');
}

#if SCN_HAS_INT128
TEST(IntegerTest, Int128_Large)
{
    std::string_view input = "99999999999999999999999999";
    ASSERT_LT(input.size(), std::numeric_limits<scn::int128>::digits10);
    ASSERT_GT(input.size(), std::numeric_limits<std::int64_t>::digits10);
    auto result = scn::scan<scn::int128>(input, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->begin(), input.end());
    EXPECT_NE(result->value(), 0);
    EXPECT_NE(result->value(), std::numeric_limits<std::int64_t>::max());
}

TEST(IntegerTest, UInt128)
{
    std::string_view input = "123456789";
    auto result = scn::scan<scn::uint128>(input, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->begin(), input.end());
    EXPECT_EQ(result->value(), 123456789);
}
#endif

TEST(IntegerTest, Fuzz_RepeatedDeque2)
{
    auto input = make_non_contiguous("\n0");

    auto it = input.begin();
    auto result =
        scn::scan<signed char>(scn::ranges::subrange{it, input.end()}, "{:i}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 0);
    EXPECT_EQ(result->begin(), input.end());
    it = result->begin();

    result =
        scn::scan<signed char>(scn::ranges::subrange{it, input.end()}, "{:i}");
    EXPECT_THAT(result, Failed());
}
}  // namespace
