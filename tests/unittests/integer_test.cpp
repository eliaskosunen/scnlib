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

#include <array>
#include <deque>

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

TEST(IntegerTest, SkipPrecedingWhitespaceByDefault)
{
    auto [result, val] = do_test<int>(" \n42", "{}");
    EXPECT_TRUE(result);
    EXPECT_EQ(val, 42);
}
TEST(IntegerTest, SkipWhitespaceBetweenValuesByForce)
{
    auto [result, a, b] = do_test<int, int>("123 456", "{} {}");
    EXPECT_TRUE(result);
    EXPECT_EQ(a, 123);
    EXPECT_EQ(b, 456);
}

TEST(IntegerTest, UnsignedWithUnsignedFormat)
{
    auto [result, val] = do_test<unsigned>("42", "{:u}");
    EXPECT_TRUE(result);
    EXPECT_EQ(val, 42);
}

TEST(IntegerTest, LeadingZeroesInDecimal)
{
    auto [result, val] = do_test<short>("0000000000000000100", "{:d}");
    ASSERT_TRUE(result);
    EXPECT_EQ(val, 100);
}
TEST(IntegerTest, LeadingZeroesInHexadecimalWithoutPrefix)
{
    auto [result, val] = do_test<short>("0000000000000000100", "{:x}");
    ASSERT_TRUE(result);
    EXPECT_EQ(val, 0x100);
}
TEST(IntegerTest, LeadingZeroesInHexadecimalWithPrefix)
{
    auto [result, val] = do_test<short>("0x0000000000000000100", "{:x}");
    ASSERT_TRUE(result);
    EXPECT_EQ(val, 0x100);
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

std::string_view get_long_input()
{
    return "1452555457 -184798174 -1652546625 -2047874506 328160201 "
           "-1742626756 -2104166651 -361330339 -1064849314 -1140256799 "
           "-77457874 1035003058 -1608973386 -364576541 924414610 "
           "-565032411 2113656804 66526789 -520585648 1079228960 "
           "-1012538263 -791727985 -858355297 -852074158 969974399 "
           "1642644672 -1952912297 880585823 873842844 -473822935 "
           "-1816376564 -1005862253 -661864658 -1307402335 1630039865 "
           "840811653 -1586244752 1109303204 1328768838 1848854057 "
           "1406603349 -1204313777 -1703869320 -1019691744 2042313234 "
           "-810580417 -101344325 -1122229352 -104477533 -419004291 "
           "-1160309244 -1186534409 1427634555 -226701969 423863886 "
           "1406499283 -1729619223 -463219595 -1522636674 1694345924 "
           "1419806805 115071386 -445258046 -993164105 854616875 "
           "1000331309 -1311414169 1691697359 -193402913 -1427871577 "
           "1878558562 -1033215863 -325223198 -1299704348 -324671872 "
           "1752548020 -790926043 -1304924709 -851161885 29627141 "
           "-1291891913 -1965349957 677096279 -728279334 -1696288799 "
           "-1870884715 1350724467 -880882936 871236574 -767014908 "
           "-1997582959 -1568170814 -230983998 1512649082 2016579559 "
           "600570696 -1052567846 1967307875 -512726237 -1957472780 "
           "-1656353216 2108184007 1236084848 1610008127 1710656200 "
           "126598604 -148883527 -1161501624 -1090318495 -34680478 "
           "1316194429 -1705032293 1575287842 -1177882817 1065014342 "
           "416929349 -1917198405 852065756 -1412594178 -1605733035 "
           "-1956303950 610686248 713602964 1417685924 -718145659 "
           "1361788393 524810647 -756671677 496364848 2011161096 "
           "-864257237 -197094037 1330741570 -816189669 -235680849 "
           "-1523110578 1882201631 -2126884251 609616291 -1335875805 "
           "-854354418 -410917675 -236519164 -447207753 1202334876 "
           "803903497 -605856953 907537779 -365278899 2146027685 "
           "1760175337 -502436335 417469866 1214405189 554749409 "
           "1479834401 1538757135 538313906 72685284 -909183582 "
           "1439501153 ";
}

TEST(IntegerTest, LongInput)
{
    std::string_view input = get_long_input();
    auto result = scn::scan<int>(input, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_NE(result->begin(), input.end());
    EXPECT_EQ(std::get<0>(result->values()), 1452555457);
}

#if !SCN_DISABLE_LOCALE
TEST(IntegerTest, WonkyInputWithThsep)
{
    std::string_view input = "-0x,)27614,)24t14741";
    auto result = scn::scan<int>(input, "{:L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->begin(), input.begin() + 2);
    EXPECT_EQ(result->value(), 0);
}
TEST(IntegerTest, WonkyInputWithThsep2)
{
    std::string_view input = "-0b,28";
    auto result = scn::scan<int>(input, "{:L}");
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
TEST(IntegerTest, TrailingThsepIsNotConsumedWhenRepeated)
{
    const auto loc = make_grouping_locale<char>();

    auto result = scn::scan<int>(loc, "1,,", "{:L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 1);
    EXPECT_STREQ(result->begin(), ",,");
}
#endif

testing::AssertionResult check_prefix_scan(std::string_view input,
                                           std::string_view format,
                                           std::ptrdiff_t consumed,
                                           int value)
{
    auto result = scn::scan<int>(input, scn::runtime_format(format));
    if (!result) {
        return testing::AssertionFailure()
               << "Scanning \"" << input << "\" with \"" << format
               << "\" failed";
    }
    if (result->begin() != input.begin() + consumed) {
        return testing::AssertionFailure()
               << "Scanning \"" << input << "\" with \"" << format
               << "\" consumed " << (result->begin() - input.begin())
               << " characters, expected " << consumed;
    }
    if (result->value() != value) {
        return testing::AssertionFailure()
               << "Scanning \"" << input << "\" with \"" << format << "\" gave "
               << result->value() << ", expected " << value;
    }
    return testing::AssertionSuccess();
}

TEST(IntegerTest, BinaryFollowedByDec)
{
    EXPECT_TRUE(check_prefix_scan("0b12", "{}", 1, 0));
    EXPECT_TRUE(check_prefix_scan("0b12", "{:d}", 1, 0));
    EXPECT_TRUE(check_prefix_scan("0b12", "{:i}", 3, 1));
    EXPECT_TRUE(check_prefix_scan("0b12", "{:b}", 3, 1));
}
TEST(IntegerTest, BinaryNoPrefixFollowedByDec)
{
    EXPECT_TRUE(check_prefix_scan("12", "{}", 2, 12));
    EXPECT_TRUE(check_prefix_scan("12", "{:d}", 2, 12));
    EXPECT_TRUE(check_prefix_scan("12", "{:i}", 2, 12));
    EXPECT_TRUE(check_prefix_scan("12", "{:b}", 1, 1));
}

TEST(IntegerTest, OctalFollowedByDec)
{
    EXPECT_TRUE(check_prefix_scan("078", "{}", 3, 78));
    EXPECT_TRUE(check_prefix_scan("078", "{:d}", 3, 78));
    EXPECT_TRUE(check_prefix_scan("078", "{:i}", 2, 7));
    EXPECT_TRUE(check_prefix_scan("078", "{:o}", 2, 7));
}
TEST(IntegerTest, OctalNoPrefixFollowedByDec)
{
    EXPECT_TRUE(check_prefix_scan("78", "{}", 2, 78));
    EXPECT_TRUE(check_prefix_scan("78", "{:d}", 2, 78));
    EXPECT_TRUE(check_prefix_scan("78", "{:i}", 2, 78));
    EXPECT_TRUE(check_prefix_scan("78", "{:o}", 1, 7));
}
TEST(IntegerTest, OctalLongPrefixFollowedByDec)
{
    EXPECT_TRUE(check_prefix_scan("0o78", "{}", 1, 0));
    EXPECT_TRUE(check_prefix_scan("0o78", "{:d}", 1, 0));
    EXPECT_TRUE(check_prefix_scan("0o78", "{:i}", 3, 7));
    EXPECT_TRUE(check_prefix_scan("0o78", "{:o}", 3, 7));
}

TEST(IntegerTest, HexFollowedByNonDigit)
{
    EXPECT_TRUE(check_prefix_scan("0xfg", "{}", 1, 0));
    EXPECT_TRUE(check_prefix_scan("0xfg", "{:d}", 1, 0));
    EXPECT_TRUE(check_prefix_scan("0xfg", "{:i}", 3, 0xf));
    EXPECT_TRUE(check_prefix_scan("0xfg", "{:x}", 3, 0xf));
}
testing::AssertionResult check_scan_fails(std::string_view input,
                                          std::string_view format)
{
    if (scn::scan<int>(input, scn::runtime_format(format))) {
        return testing::AssertionFailure()
               << "Scanning \"" << input << "\" with \"" << format
               << "\" succeeded, expected failure";
    }
    return testing::AssertionSuccess();
}
TEST(IntegerTest, HexNoPrefixFollowedByNonDigit)
{
    EXPECT_TRUE(check_prefix_scan("fg", "{:x}", 1, 0xf));
    EXPECT_TRUE(check_scan_fails("fg", "{}"));
    EXPECT_TRUE(check_scan_fails("fg", "{:d}"));
    EXPECT_TRUE(check_scan_fails("fg", "{:i}"));
}

TEST(IntegerTest, UppercasePrefix)
{
    EXPECT_TRUE(check_prefix_scan("0X1F", "{:i}", 4, 0x1f));
}

// Only letters match case-insensitively in a base prefix.
// 0x10 is '0' (0x30) with the case bit (0x20) flipped, but isn't a letter,
// so it doesn't match the '0' of the prefix.
TEST(IntegerTest, PrefixDigitIsNotCaseFolded)
{
    EXPECT_THAT(scn::scan<int>("\x10x1f", "{:i}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    const auto input = make_non_contiguous("\x10x1f");
    EXPECT_THAT(scn::scan<int>(input, "{:i}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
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
TEST(IntegerTest, Int128_Zero)
{
    std::string_view input = "0";
    auto result = scn::scan<scn::int128>(input, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->begin(), input.end());
    EXPECT_EQ(result->value(), 0);
}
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

TEST(IntegerTest, Fuzz_Repeated)
{
    auto input = make_non_contiguous("0\n0");

    auto it = input.begin();
    auto result =
        scn::scan<signed char>(scn::ranges::subrange{it, input.end()}, "{:i}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 0);
    ASSERT_NE(result->begin(), input.end());
    EXPECT_EQ(*result->begin(), '\n');
    it = result->begin();

    result =
        scn::scan<signed char>(scn::ranges::subrange{it, input.end()}, "{:i}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 0);
    EXPECT_THAT(result->range(), IsEmptyRange());
    it = result->begin();

    result =
        scn::scan<signed char>(scn::ranges::subrange{it, input.end()}, "{:i}");
    EXPECT_THAT(result, Failed());
}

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
