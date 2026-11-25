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

#pragma once

// Scans the same input with several scans in a row over every kind of source,
// and checks that the values, the errors, and what is left of the input are the
// same. A range source continues from `result->range()` between the scans,
// while a stream or a file is scanned again.
//
// The suite is instantiated in `differential_source_test.cpp`. A source is a
// type that is constructed from the input, and has:
//  - `name`,
//  - `single_pass`: whether the source is an input-only range,
//  - `contiguous`: whether the source is contiguous,
//  - `ok()`: whether the source could be created (a temporary file or a pipe
//    can fail to open),
//  - `scan<Ts...>(format)`: scans from where the last scan stopped, and
//    returns the values or the error, and
//  - `rest()`: the input that hasn't been scanned.
//
// A failed scan of an input-only range consumes what it read. A test that
// continues after a failing scan therefore ends there for such a source.

#include <scn/scan.h>

#include "../test_common.h"

#if !SCN_DISABLE_CHRONO
#include <scn/chrono.h>
#endif

#if !SCN_DISABLE_REGEX
#include <scn/regex.h>
#endif

#include <ctime>
#include <stdexcept>
#include <string>
#include <tuple>

namespace scn::test {

// Scans an int by calling `scn::scan` with the format "{}" on the context
// range, like the example in the guide. This makes a scan nested in a scan.
struct nested_int {
    int value{};

    friend bool operator==(const nested_int& lhs, const nested_int& rhs)
    {
        return lhs.value == rhs.value;
    }
};

// Scans a word from the context range, and then throws an exception
struct throwing_word {};

}  // namespace scn::test

template <>
struct scn::scanner<scn::test::nested_int, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(scn::test::nested_int& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        auto result = scn::scan<int>(ctx.range(), "{}");
        if (!result) {
            return scn::unexpected(result.error());
        }
        val.value = result->value();
        return result->begin();
    }
};

#if SCN_HAS_EXCEPTIONS
template <>
struct scn::scanner<scn::test::throwing_word, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(scn::test::throwing_word&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        static_cast<void>(scn::scan<std::string>(ctx.range(), "{}"));
        throw std::runtime_error{"from scanner"};
    }
};
#endif  // SCN_HAS_EXCEPTIONS

template <typename Source>
class DifferentialSourceTest : public testing::Test {
protected:
    template <typename... Ts>
    static testing::AssertionResult check_values(
        Source& source,
        std::string_view format,
        const std::tuple<Ts...>& expected)
    {
        const auto result = source.template scan<Ts...>(format);
        if (result && *result == expected) {
            return testing::AssertionSuccess();
        }
        return testing::AssertionFailure()
               << "Scanned " << testing::PrintToString(result) << ", expected "
               << testing::PrintToString(expected);
    }

    template <typename T>
    static testing::AssertionResult check_scan(Source& source,
                                               std::string_view format,
                                               const T& expected)
    {
        return check_values(source, format, std::make_tuple(expected));
    }

    static testing::AssertionResult check_word(Source& source,
                                               std::string_view format,
                                               const std::string& expected)
    {
        return check_scan(source, format, expected);
    }

#if !SCN_DISABLE_CHRONO
    // Unlike in `std::tm`, the year is the full year, and the month is 1-12
    static testing::AssertionResult check_date_time(Source& source,
                                                    std::string_view format,
                                                    int year,
                                                    int month,
                                                    int day,
                                                    int hour,
                                                    int minute,
                                                    int second)
    {
        const auto result = source.template scan<std::tm>(format);
        if (!result) {
            return testing::AssertionFailure()
                   << "Scanned " << testing::PrintToString(result);
        }
        const auto& tm = std::get<0>(*result);
        if (tm.tm_year != year - 1900 || tm.tm_mon != month - 1 ||
            tm.tm_mday != day || tm.tm_hour != hour || tm.tm_min != minute ||
            tm.tm_sec != second) {
            return testing::AssertionFailure()
                   << "Scanned tm_year " << tm.tm_year << ", tm_mon "
                   << tm.tm_mon << ", tm_mday " << tm.tm_mday << ", time "
                   << tm.tm_hour << ":" << tm.tm_min << ":" << tm.tm_sec;
        }
        return testing::AssertionSuccess();
    }
#endif  // !SCN_DISABLE_CHRONO

    template <typename T>
    static testing::AssertionResult check_failure(
        Source& source,
        std::string_view format,
        scn::scan_error::code_t expected)
    {
        const auto result = source.template scan<T>(format);
        if (!result && result.error().code() == expected) {
            return testing::AssertionSuccess();
        }
        return testing::AssertionFailure()
               << "Scanned " << testing::PrintToString(result)
               << ", expected an error with code " << expected;
    }
};

TYPED_TEST_SUITE_P(DifferentialSourceTest);

TYPED_TEST_P(DifferentialSourceTest, TwoIntegersAndWord)
{
    TypeParam source{"1 23ab"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 1));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 23));
    EXPECT_TRUE(TestFixture::check_word(source, "{}", "ab"));
    EXPECT_EQ(source.rest(), "");
}

TYPED_TEST_P(DifferentialSourceTest, ContinueAfterFailure)
{
    TypeParam source{"12 abc 34"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 12));
    EXPECT_TRUE(TestFixture::template check_failure<int>(
        source, " {}", scn::scan_error::invalid_scanned_value));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "abc"));
    EXPECT_TRUE(TestFixture::check_scan(source, " {}", 34));
    EXPECT_EQ(source.rest(), "");
}

TYPED_TEST_P(DifferentialSourceTest, EmptyInput)
{
    TypeParam source{""};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::template check_failure<int>(
        source, "{}", scn::scan_error::end_of_input));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::template check_failure<std::string>(
        source, "{}", scn::scan_error::end_of_input));
    EXPECT_EQ(source.rest(), "");
}

// Whitespace after the last value isn't consumed
TYPED_TEST_P(DifferentialSourceTest, TrailingWhitespace)
{
    TypeParam source{"5   \n\t"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 5));
    EXPECT_TRUE(TestFixture::template check_failure<int>(
        source, "{}", scn::scan_error::end_of_input));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_EQ(source.rest(), "   \n\t");
}

TYPED_TEST_P(DifferentialSourceTest, Utf8Words)
{
    TypeParam source{"äö 日本 😀 x"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_word(source, "{}", "äö"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "日本"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "😀"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "x"));
    EXPECT_TRUE(TestFixture::template check_failure<std::string>(
        source, " {}", scn::scan_error::end_of_input));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_EQ(source.rest(), "");
}

// A `char32_t` reads a whole code point, also next to a digit
TYPED_TEST_P(DifferentialSourceTest, Utf8CodePoints)
{
    TypeParam source{"é5ü 日😀"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", U'é'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 5));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", U'ü'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", U' '));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", U'日'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", U'😀'));
    EXPECT_EQ(source.rest(), "");
}

// The scan of the double has to read past the "e+" to see that no exponent
// follows, and give it back
TYPED_TEST_P(DifferentialSourceTest, FloatExponentLookahead)
{
    TypeParam source{"1e+q a02"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 1.0));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "e+q"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "a02"));
    EXPECT_EQ(source.rest(), "");
}

// The base prefixes ("0x", "0b", and "0") are read ahead to find the base
TYPED_TEST_P(DifferentialSourceTest, IntegerBases)
{
    TypeParam source{"0x1F 0b11 077 12"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{:i}", 31));
    EXPECT_TRUE(TestFixture::check_scan(source, " {:i}", 3));
    EXPECT_TRUE(TestFixture::check_scan(source, " {:i}", 63));
    EXPECT_TRUE(TestFixture::check_scan(source, " {}", 12));
    EXPECT_EQ(source.rest(), "");
}

// A failed scan of "tru", a prefix of "true", leaves it in the source
TYPED_TEST_P(DifferentialSourceTest, Bool)
{
    TypeParam source{"true false truex tru"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{:s}", true));
    EXPECT_TRUE(TestFixture::check_scan(source, " {:s}", false));
    EXPECT_TRUE(TestFixture::check_scan(source, " {:s}", true));
    EXPECT_TRUE(TestFixture::template check_failure<bool>(
        source, " {:s}", scn::scan_error::invalid_scanned_value));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "x"));
    EXPECT_TRUE(TestFixture::template check_failure<bool>(
        source, " {:s}", scn::scan_error::invalid_scanned_value));
    EXPECT_EQ(source.rest(), " tru");
}

TYPED_TEST_P(DifferentialSourceTest, Char)
{
    TypeParam source{"ab \n\tz"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 'a'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 'b'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", ' '));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", '\n'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", '\t'));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 'z'));
    EXPECT_TRUE(TestFixture::template check_failure<char>(
        source, "{}", scn::scan_error::end_of_input));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_EQ(source.rest(), "");
}

// The set and the input have 1-, 2-, 3-, and 4-byte code points
TYPED_TEST_P(DifferentialSourceTest, Charset)
{
    TypeParam source{"äöx ä日ö 日y 😀ä😀 z"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_word(source, "{:[äö]}", "äö"));
    EXPECT_TRUE(TestFixture::check_word(source, "{:[^äö ]}", "x"));
    EXPECT_TRUE(TestFixture::check_word(source, " {:[ä日ö]}", "ä日ö"));
    EXPECT_TRUE(TestFixture::check_word(source, " {:[日]}", "日"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "y"));
    EXPECT_TRUE(TestFixture::check_word(source, " {:[ä😀]}", "😀ä😀"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "z"));
    EXPECT_EQ(source.rest(), "");
}

// 0xFF is never valid in UTF-8
TYPED_TEST_P(DifferentialSourceTest, CharsetInvalidInput)
{
    TypeParam source{
        "ab\xFF"
        "cd ef"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_word(source, "{:[a-z]}", "ab"));
    EXPECT_TRUE(TestFixture::template check_failure<std::string>(
        source, "{:[a-z]}", scn::scan_error::invalid_scanned_value));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::template check_failure<std::string>(
        source, " {:[a-z]}", scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(TestFixture::template check_failure<std::string>(
        source, " {}", scn::scan_error::invalid_scanned_value));
    EXPECT_EQ(source.rest(),
              "\xFF"
              "cd ef");
}

// Width and precision count code points, not bytes
TYPED_TEST_P(DifferentialSourceTest, WidthAndPrecision)
{
    TypeParam source{"12345678 abcdefgh äöüä 日本 😀😀😀 42"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{:5}", 12345));
    EXPECT_TRUE(TestFixture::check_scan(source, "{:2}", 67));
    EXPECT_TRUE(TestFixture::check_scan(source, "{:1}", 8));

    EXPECT_TRUE(TestFixture::check_word(source, " {:5}", "abcde"));
    EXPECT_TRUE(TestFixture::check_word(source, "{:.3}", "fgh"));

    EXPECT_TRUE(TestFixture::check_word(source, " {:3}", "äöü"));
    EXPECT_TRUE(TestFixture::check_word(source, "{:.1}", "ä"));
    EXPECT_TRUE(TestFixture::check_word(source, " {:2}", "日本"));
    EXPECT_TRUE(TestFixture::check_word(source, " {:2}", "😀😀"));
    EXPECT_TRUE(TestFixture::check_word(source, "{:.1}", "😀"));

    EXPECT_TRUE(TestFixture::template check_failure<int>(
        source, " {:5}", scn::scan_error::length_too_short));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_EQ(source.rest(), " 42");
}

// The word is longer than a stdio or streambuf buffer
TYPED_TEST_P(DifferentialSourceTest, LongWord)
{
    const std::string word(6000, 'a');
    TypeParam source{"12 " + word + " 34 tail"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 12));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", word));
    EXPECT_TRUE(TestFixture::check_scan(source, " {}", 34));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "tail"));
    EXPECT_EQ(source.rest(), "");
}

// More integers than a stdio buffer holds
TYPED_TEST_P(DifferentialSourceTest, ManyIntegers)
{
    constexpr int count = 1500;
    std::string input = "0";
    for (int i = 1; i < count; ++i) {
        input += " " + std::to_string(i);
    }
    TypeParam source{input};
    ASSERT_TRUE(source.ok());

    ASSERT_TRUE(TestFixture::check_scan(source, "{}", 0));
    for (int i = 1; i < count; ++i) {
        ASSERT_TRUE(TestFixture::check_scan(source, " {}", i));
    }
    EXPECT_TRUE(TestFixture::template check_failure<int>(
        source, " {}", scn::scan_error::end_of_input));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_EQ(source.rest(), "");
}

TYPED_TEST_P(DifferentialSourceTest, Regex)
{
#if SCN_DISABLE_REGEX
    GTEST_SKIP() << "Regex disabled";
#else   // SCN_DISABLE_REGEX
    if (!TypeParam::contiguous && !SCN_REGEX_SUPPORTS_NON_CONTIGUOUS_SOURCES) {
        GTEST_SKIP() << "The regex backend needs a contiguous source";
    }
    TypeParam source{"abc def12 Ghi"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_word(source, "{:/[a-z]+/}", "abc"));
    EXPECT_TRUE(TestFixture::check_word(source, " {:/[a-z]+/}", "def"));
    EXPECT_TRUE(TestFixture::check_scan(source, "{}", 12));
    EXPECT_TRUE(TestFixture::template check_failure<std::string>(
        source, " {:/[a-z]+/}", scn::scan_error::invalid_scanned_value));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::check_word(source, " {:/[A-Z][a-z]+/}", "Ghi"));
    EXPECT_EQ(source.rest(), "");
#endif  // SCN_DISABLE_REGEX
}

TYPED_TEST_P(DifferentialSourceTest, DateAndTime)
{
#if SCN_DISABLE_CHRONO
    GTEST_SKIP() << "Chrono disabled";
#else   // SCN_DISABLE_CHRONO
    TypeParam source{"2024-08-21T12:34:56 2024-02-29T01:02:03 x"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(TestFixture::check_date_time(source, "{:%Y-%m-%dT%H:%M:%S}",
                                             2024, 8, 21, 12, 34, 56));
    EXPECT_TRUE(TestFixture::check_date_time(source, " {:%Y-%m-%dT%H:%M:%S}",
                                             2024, 2, 29, 1, 2, 3));
    EXPECT_TRUE(TestFixture::template check_failure<std::tm>(
        source, " {:%Y-%m-%dT%H:%M:%S}",
        scn::scan_error::invalid_scanned_value));
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "x"));
    EXPECT_EQ(source.rest(), "");
#endif  // SCN_DISABLE_CHRONO
}

TYPED_TEST_P(DifferentialSourceTest, NestedScan)
{
    TypeParam source{"1 2 3 4 5 6"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(
        TestFixture::check_scan(source, "{}", scn::test::nested_int{1}));
    EXPECT_TRUE(TestFixture::check_values(
        source, "{} {} {}", std::make_tuple(2, scn::test::nested_int{3}, 4)));
    EXPECT_TRUE(TestFixture::check_scan(source, " {}", 5));
    EXPECT_EQ(source.rest(), " 6");
}

TYPED_TEST_P(DifferentialSourceTest, ThrowingScanner)
{
#if !SCN_HAS_EXCEPTIONS
    GTEST_SKIP() << "Exceptions disabled";
#else
    TypeParam source{"abcdef ghi jkl"};
    ASSERT_TRUE(source.ok());

    EXPECT_THROW(source.template scan<scn::test::throwing_word>("{}"),
                 std::runtime_error);
    if (TypeParam::single_pass) {
        return;
    }
    EXPECT_TRUE(TestFixture::check_word(source, "{}", "abcdef"));
    EXPECT_TRUE(TestFixture::check_word(source, " {}", "ghi"));
    EXPECT_EQ(source.rest(), " jkl");
#endif  // !SCN_HAS_EXCEPTIONS
}

REGISTER_TYPED_TEST_SUITE_P(DifferentialSourceTest,
                            TwoIntegersAndWord,
                            ContinueAfterFailure,
                            EmptyInput,
                            TrailingWhitespace,
                            Utf8Words,
                            Utf8CodePoints,
                            FloatExponentLookahead,
                            IntegerBases,
                            Bool,
                            Char,
                            Charset,
                            CharsetInvalidInput,
                            WidthAndPrecision,
                            LongWord,
                            ManyIntegers,
                            Regex,
                            DateAndTime,
                            NestedScan,
                            ThrowingScanner);
