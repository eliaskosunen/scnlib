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

// Checks that a scan from an interactive source (stdin, a pipe, a terminal)
// doesn't wait for input it doesn't need. Each source is given only the data
// that is available, and records any read past it. The contract is the one of
// `scanf` (C11 7.21.6.2p9): a scan reads
//  - the code units it consumes,
//  - following units, while what has been read could still be extended to a
//    longer match, and
//  - the one unit that ends the match.
// Nothing is read before the format string first needs input.
// A multi-unit code point that ends the match may be read whole.
// Whitespace in the format string (reads up to the next non-whitespace),
// regex fields and custom scanners are exceptions.
//
// A known issue is marked as such in a comment. The test asserts the observed
// deviation, so that it fails once the issue is fixed.
//
// The suite is instantiated once per source in interactive_source_test.cpp
// and interactive_pipe_test.cpp. A source is a type with:
//  - `char_type`,
//  - `measures_read`: whether the source can tell how far a scan read,
//  - `detects_trips`: whether the source can tell that a scan tried to read
//    past the available data,
//  - `reads_one_unit_more`: whether a scan from it reads one unit more than
//    the contract allows (a known issue, see `check_extent`),
//  - `run(input, scan)`: calls `scan` with the source made from `input`, and
//    returns a `scan_report`. A source that fails a scan that would have
//    waited for input sets `values_reliable` to `false` on such a scan.

#include <scn/scan.h>

#include "../test_common.h"

#if !SCN_DISABLE_CHRONO
#include <scn/chrono.h>
#endif
#include <scn/xchar.h>

#include <cmath>
#include <ctime>
#include <locale>
#include <string>
#include <tuple>

// What a scan did with a source
template <typename... Ts>
struct scan_report {
    // The input the source was made from
    std::string_view input{};
    // The scanned values, or the error
    scn::scan_expected<std::tuple<Ts...>> values{};
    // The number of code units the scan consumed
    std::size_t consumed{0};
    // The number of code units the scan read from the source
    std::size_t read{0};
    // Whether the scan tried to read past the available data
    bool read_past_input{false};
    // `false` if the source reported an error where the scan would have
    // waited for input, so `values` and `consumed` say nothing about the scan
    // itself
    bool values_reliable{true};
};

template <typename Result>
auto values_of(const Result& result)
    -> scn::scan_expected<std::decay_t<decltype(result->values())>>
{
    if (!result) {
        return scn::unexpected(result.error());
    }
    return result->values();
}

#if !SCN_DISABLE_LOCALE
template <typename CharT>
class yes_no_numpunct : public std::numpunct<CharT> {
protected:
    std::basic_string<CharT> do_truename() const override
    {
        return scn::test::widen<CharT>("yes");
    }
    std::basic_string<CharT> do_falsename() const override
    {
        return scn::test::widen<CharT>("no");
    }
};
#endif  // !SCN_DISABLE_LOCALE

template <typename Source>
class InteractiveSourceTest : public testing::Test {
protected:
    using char_type = typename Source::char_type;
    static constexpr bool narrow = std::is_same_v<char_type, char>;

    template <typename... Ts>
    static scan_report<Ts...> run(std::string_view format,
                                  std::string_view input)
    {
        const auto wide_format = scn::test::widen<char_type>(format);
        auto report = Source::template run<Ts...>(input, [&](auto& source) {
            return scn::scan<Ts...>(source, scn::runtime_format(wide_format));
        });
        report.input = input;
        return report;
    }

#if !SCN_DISABLE_LOCALE
    template <typename... Ts>
    static scan_report<Ts...> run_localized(const std::locale& locale,
                                            std::string_view format,
                                            std::string_view input)
    {
        const auto wide_format = scn::test::widen<char_type>(format);
        auto report = Source::template run<Ts...>(input, [&](auto& source) {
            return scn::scan<Ts...>(locale, source,
                                    scn::runtime_format(wide_format));
        });
        report.input = input;
        return report;
    }
#endif  // !SCN_DISABLE_LOCALE

    // Checks that the scan consumed the start `consumed` of the input, read
    // the start `read` of it, and only read past the available data if
    // `reads_past_input`
    template <typename... Ts>
    static testing::AssertionResult check_extent(
        const scan_report<Ts...>& report,
        std::string_view consumed,
        std::string_view read,
        bool reads_past_input = false)
    {
        for (auto part : {consumed, read}) {
            if (report.input.substr(0, part.size()) != part) {
                return testing::AssertionFailure()
                       << testing::PrintToString(part)
                       << " isn't the start of the input "
                       << testing::PrintToString(report.input);
            }
        }
        const auto consumed_units =
            scn::test::widen<char_type>(consumed).size();
        auto read_units = scn::test::widen<char_type>(read).size();
        if (Source::reads_one_unit_more) {
            // Known issue: the input range buffer advances the source right
            // after reading a unit. If the input has no more units, that is a
            // read past it.
            if (read_units ==
                scn::test::widen<char_type>(report.input).size()) {
                reads_past_input = true;
            }
            else {
                ++read_units;
            }
        }
        if (report.values_reliable && report.values &&
            report.consumed != consumed_units) {
            return testing::AssertionFailure()
                   << "Consumed " << report.consumed << " units, expected "
                   << consumed_units << " (" << testing::PrintToString(consumed)
                   << ")";
        }
        if (Source::measures_read && report.read != read_units) {
            return testing::AssertionFailure()
                   << "Read " << report.read << " units, expected "
                   << read_units << " (" << testing::PrintToString(read) << ")";
        }
        if (Source::detects_trips &&
            report.read_past_input != reads_past_input) {
            if (reads_past_input) {
                return testing::AssertionFailure()
                       << "Expected a read past the available data";
            }
            return testing::AssertionFailure()
                   << "Read past the available data";
        }
        return testing::AssertionSuccess();
    }

    template <typename... Ts>
    static testing::AssertionResult check_values(
        const scan_report<Ts...>& report,
        const std::tuple<Ts...>& expected)
    {
        if (!report.values_reliable) {
            return testing::AssertionSuccess();
        }
        if (!report.values) {
            return testing::AssertionFailure()
                   << "Failed with "
                   << testing::PrintToString(report.values.error());
        }
        if (*report.values != expected) {
            return testing::AssertionFailure()
                   << "Scanned " << testing::PrintToString(*report.values)
                   << ", expected " << testing::PrintToString(expected);
        }
        return testing::AssertionSuccess();
    }

    template <typename T>
    static testing::AssertionResult check_success(const scan_report<T>& report,
                                                  const T& expected,
                                                  std::string_view consumed,
                                                  std::string_view read)
    {
        if (auto values = check_values(report, std::tuple<T>{expected});
            !values) {
            return values;
        }
        return check_extent(report, consumed, read);
    }

    template <typename T>
    static testing::AssertionResult check_error(
        const scan_report<T>& report,
        scn::scan_error::code_t expected,
        std::string_view read)
    {
        if (report.values_reliable) {
            if (report.values) {
                return testing::AssertionFailure()
                       << "Scanned " << testing::PrintToString(*report.values)
                       << ", expected a failure";
            }
            if (report.values.error().code() != expected) {
                return testing::AssertionFailure()
                       << "Failed with "
                       << testing::PrintToString(report.values.error())
                       << ", expected " << expected;
            }
        }
        // A failed scan has no consumed count
        return check_extent(report, {}, read);
    }

    // The scan reads the unit after the value, which ends the match
    template <typename T>
    static testing::AssertionResult test_success(std::string_view format,
                                                 std::string_view input,
                                                 const T& expected,
                                                 std::string_view consumed)
    {
        return check_success(run<T>(format, input), expected, consumed,
                             input.substr(0, consumed.size() + 1));
    }

    // The match can't be extended, so the scan reads nothing after the value
    template <typename T>
    static testing::AssertionResult test_success_at_end(
        std::string_view format,
        std::string_view input,
        const T& expected,
        std::string_view consumed)
    {
        return check_success(run<T>(format, input), expected, consumed,
                             consumed);
    }

    // The scan reads more than one unit past the value, because they could
    // still have been part of a longer match
    template <typename T>
    static testing::AssertionResult test_success_with_lookahead(
        std::string_view format,
        std::string_view input,
        const T& expected,
        std::string_view consumed,
        std::string_view read)
    {
        return check_success(run<T>(format, input), expected, consumed, read);
    }

    template <typename T>
    static testing::AssertionResult test_failure(
        std::string_view format,
        std::string_view input,
        scn::scan_error::code_t expected,
        std::string_view read)
    {
        return check_error(run<T>(format, input), expected, read);
    }
};

TYPED_TEST_SUITE_P(InteractiveSourceTest);

TYPED_TEST_P(InteractiveSourceTest, Int)
{
    EXPECT_TRUE(TestFixture::test_success("{}", "1\n", 1, "1"));
    EXPECT_TRUE(TestFixture::test_success("{}", "12\n", 12, "12"));
    EXPECT_TRUE(TestFixture::test_success("{}", "0\n", 0, "0"));
    EXPECT_TRUE(TestFixture::test_success("{}", "-7 rest", -7, "-7"));
    // Without a base, `0x` is not a prefix
    EXPECT_TRUE(TestFixture::test_success("{}", "0x1f\n", 0, "0"));
    EXPECT_TRUE(TestFixture::test_success("{:d}", "12\n", 12, "12"));
}

TYPED_TEST_P(InteractiveSourceTest, IntBases)
{
    EXPECT_TRUE(TestFixture::test_success("{:i}", "0\n", 0, "0"));
    EXPECT_TRUE(TestFixture::test_success("{:i}", "0x1f\n", 31, "0x1f"));
    EXPECT_TRUE(TestFixture::test_success("{:i}", "0b11\n", 3, "0b11"));
    EXPECT_TRUE(TestFixture::test_success("{:i}", "0o17\n", 15, "0o17"));
    EXPECT_TRUE(TestFixture::test_success("{:x}", "0x1f\n", 31, "0x1f"));
    EXPECT_TRUE(TestFixture::test_success("{:b}", "10\n", 2, "10"));
    EXPECT_TRUE(TestFixture::test_success("{:o}", "17\n", 15, "17"));
}

TYPED_TEST_P(InteractiveSourceTest, IntFailure)
{
    EXPECT_TRUE(TestFixture::template test_failure<int>(
        "{}", "x\n", scn::scan_error::invalid_scanned_value, "x"));
    EXPECT_TRUE(TestFixture::template test_failure<int>(
        "{}", "-\n", scn::scan_error::invalid_scanned_value, "-\n"));
    EXPECT_TRUE(TestFixture::template test_failure<int>(
        "{}", "2147483648\n", scn::scan_error::value_positive_overflow,
        "2147483648\n"));
}

TYPED_TEST_P(InteractiveSourceTest, IntBasePrefixWithoutDigits)
{
    // `0x` is read, but only the `0` is consumed
    EXPECT_TRUE(TestFixture::test_success_with_lookahead("{:i}", "0x\n", 0, "0",
                                                         "0x\n"));
}

TYPED_TEST_P(InteractiveSourceTest, Pointer)
{
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        const auto pointer = reinterpret_cast<void*>(0x1f);
        EXPECT_TRUE(TestFixture::test_success("{}", "0x1f\n", pointer, "0x1f"));
    }
}

TYPED_TEST_P(InteractiveSourceTest, Double)
{
    EXPECT_TRUE(TestFixture::test_success("{}", "1\n", 1.0, "1"));
    EXPECT_TRUE(TestFixture::test_success("{}", "12\n", 12.0, "12"));
    EXPECT_TRUE(TestFixture::test_success("{}", "1.5\n", 1.5, "1.5"));
    EXPECT_TRUE(TestFixture::test_success("{}", "1e5\n", 1e5, "1e5"));
    EXPECT_TRUE(TestFixture::test_success("{:a}", "0x1p3\n", 8.0, "0x1p3"));
    // After `1.5e+`, an exponent could still follow, so the scan reads on to
    // the `x` that ends the match
    EXPECT_TRUE(TestFixture::test_success_with_lookahead("{}", "1.5e+x rest",
                                                         1.5, "1.5", "1.5e+x"));
}

TYPED_TEST_P(InteractiveSourceTest, DoubleInfinityAndNan)
{
    EXPECT_TRUE(TestFixture::test_success("{}", "inf\n", HUGE_VAL, "inf"));
    EXPECT_TRUE(TestFixture::test_success_at_end("{}", "infinity\n", HUGE_VAL,
                                                 "infinity"));

    const auto report = TestFixture::template run<double>("{}", "nan\n");
    ASSERT_TRUE(report.values);
    EXPECT_TRUE(std::isnan(std::get<0>(*report.values)));
    EXPECT_TRUE(TestFixture::check_extent(report, "nan", "nan\n"));
}

// The delimiter follows the lead byte of a UTF-8 sequence, and ends the match
// by not being a continuation byte
TYPED_TEST_P(InteractiveSourceTest, DoubleAfterUtf8LeadByte)
{
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        EXPECT_TRUE(TestFixture::template test_failure<double>(
            "{}", "\xe6\n", scn::scan_error::invalid_scanned_value, "\xe6\n"));
    }
}

TYPED_TEST_P(InteractiveSourceTest, Bool)
{
    EXPECT_TRUE(TestFixture::test_success_at_end("{}", "1\n", true, "1"));
    EXPECT_TRUE(TestFixture::test_success_at_end("{}", "true\n", true, "true"));
    EXPECT_TRUE(
        TestFixture::test_success_at_end("{}", "false\n", false, "false"));
    EXPECT_TRUE(TestFixture::template test_failure<bool>(
        "{}", "no\n", scn::scan_error::invalid_scanned_value, "n"));
    EXPECT_TRUE(TestFixture::template test_failure<bool>(
        "{}", "tru\n", scn::scan_error::invalid_scanned_value, "tru\n"));
    EXPECT_TRUE(TestFixture::template test_failure<bool>(
        "{:s}", "1\n", scn::scan_error::invalid_scanned_value, "1"));
    EXPECT_TRUE(TestFixture::test_success_at_end("{:i}", "1\n", true, "1"));
    EXPECT_TRUE(TestFixture::template test_failure<bool>(
        "{:i}", "true\n", scn::scan_error::invalid_scanned_value, "t"));
}

TYPED_TEST_P(InteractiveSourceTest, Char)
{
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        EXPECT_TRUE(TestFixture::test_success_at_end("{}", "a\n", 'a', "a"));
        EXPECT_TRUE(TestFixture::test_success_at_end("{:c}", "a\n", 'a', "a"));
    }
}

TYPED_TEST_P(InteractiveSourceTest, CodePoint)
{
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        EXPECT_TRUE(TestFixture::test_success_at_end("{}", "a\n", U'a', "a"));
        EXPECT_TRUE(TestFixture::test_success_at_end("{}", "\xc3\xa4\n",
                                                     U'\xe4', "\xc3\xa4"));
        EXPECT_TRUE(TestFixture::template test_failure<char32_t>(
            "{}", "\xe6\n", scn::scan_error::invalid_scanned_value, "\xe6\n"));
    }
}

TYPED_TEST_P(InteractiveSourceTest, String)
{
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        using std::string;
        EXPECT_TRUE(
            TestFixture::test_success("{}", "abc\n", string{"abc"}, "abc"));
        EXPECT_TRUE(
            TestFixture::test_success("{:s}", "abc\n", string{"abc"}, "abc"));
        EXPECT_TRUE(TestFixture::test_success_at_end("{:3}", "abcdef\n",
                                                     string{"abc"}, "abc"));
        EXPECT_TRUE(TestFixture::test_success("{:[a-z]}", "abc1\n",
                                              string{"abc"}, "abc"));
        EXPECT_TRUE(TestFixture::test_success("{:[^\n]}", "abc\n",
                                              string{"abc"}, "abc"));
        EXPECT_TRUE(TestFixture::test_success_at_end("{:?}", "\"ab\"\n",
                                                     string{"ab"}, "\"ab\""));
        EXPECT_TRUE(TestFixture::test_success_at_end("{:3c}", "abcdef\n",
                                                     string{"abc"}, "abc"));
    }
}

TYPED_TEST_P(InteractiveSourceTest, StringUtf8)
{
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        using std::string;
        EXPECT_TRUE(TestFixture::test_success("{}", "\xc3\xa4\xc3\xb6\n",
                                              string{"\xc3\xa4\xc3\xb6"},
                                              "\xc3\xa4\xc3\xb6"));
        EXPECT_TRUE(TestFixture::test_success_at_end(
            "{:1}", "\xc3\xa4x", string{"\xc3\xa4"}, "\xc3\xa4"));
        EXPECT_TRUE(TestFixture::template test_failure<string>(
            "{:s}", "\xcf ", scn::scan_error::invalid_scanned_value, "\xcf "));
    }
}

// Whitespace at the end of the format string skips whitespace in the input,
// so the scan reads past the newline, waiting for more input
TYPED_TEST_P(InteractiveSourceTest, TrailingWhitespaceReadsPastInput)
{
    const auto report = TestFixture::template run<int>("{} ", "7\n");
    EXPECT_TRUE(TestFixture::check_values(report, {7}));
    EXPECT_TRUE(TestFixture::check_extent(report, "7\n", "7\n", true));
}

TYPED_TEST_P(InteractiveSourceTest, Literal)
{
    const auto report = TestFixture::template run<>("abc", "abc\n");
    EXPECT_TRUE(TestFixture::check_values(report, {}));
    EXPECT_TRUE(TestFixture::check_extent(report, "abc", "abc"));
}

TYPED_TEST_P(InteractiveSourceTest, TwoValues)
{
    const auto report = TestFixture::template run<int, int>("{} {}", "1 2\n");
    EXPECT_TRUE(TestFixture::check_values(report, {1, 2}));
    EXPECT_TRUE(TestFixture::check_extent(report, "1 2", "1 2\n"));
}

TYPED_TEST_P(InteractiveSourceTest, ClassicLocale)
{
#if SCN_DISABLE_LOCALE
    GTEST_SKIP() << "Locales disabled";
#else
    const auto report = TestFixture::template run_localized<int>(
        std::locale::classic(), "{:L}", "12\n");
    EXPECT_TRUE(TestFixture::check_success(report, 12, "12", "12\n"));
#endif
}

TYPED_TEST_P(InteractiveSourceTest, LocalizedBoolNames)
{
#if SCN_DISABLE_LOCALE
    GTEST_SKIP() << "Locales disabled";
#else   // SCN_DISABLE_LOCALE
    const std::locale yes_no{
        std::locale::classic(),
        new yes_no_numpunct<typename TestFixture::char_type>};
    // Stops at the first mismatch, instead of reading the whole name
    EXPECT_TRUE(TestFixture::check_error(
        TestFixture::template run_localized<bool>(yes_no, "{:L}", "x\n"),
        scn::scan_error::invalid_scanned_value, "x"));
    EXPECT_TRUE(TestFixture::check_error(
        TestFixture::template run_localized<bool>(yes_no, "{:L}", "ny\n"),
        scn::scan_error::invalid_scanned_value, "ny"));
    EXPECT_TRUE(TestFixture::check_error(
        TestFixture::template run_localized<bool>(yes_no, "{:L}", "ye\n"),
        scn::scan_error::invalid_scanned_value, "ye\n"));
    EXPECT_TRUE(TestFixture::check_success(
        TestFixture::template run_localized<bool>(yes_no, "{:L}", "no\n"),
        false, "no", "no"));
    EXPECT_TRUE(TestFixture::check_success(
        TestFixture::template run_localized<bool>(yes_no, "{:L}", "yes\n"),
        true, "yes", "yes"));
#endif  // SCN_DISABLE_LOCALE
}

TYPED_TEST_P(InteractiveSourceTest, Chrono)
{
#if SCN_DISABLE_CHRONO
    GTEST_SKIP() << "Chrono disabled";
#else   // SCN_DISABLE_CHRONO
    if constexpr (!TestFixture::narrow) {
        GTEST_SKIP() << "Narrow only";
    }
    else {
        const auto time =
            TestFixture::template run<std::tm>("{:%H:%M}", "12:34\n");
        if (time.values_reliable) {
            ASSERT_TRUE(time.values);
            EXPECT_EQ(std::get<0>(*time.values).tm_hour, 12);
            EXPECT_EQ(std::get<0>(*time.values).tm_min, 34);
        }
        EXPECT_TRUE(TestFixture::check_extent(time, "12:34", "12:34"));

        const auto year = TestFixture::template run<std::tm>("{:%Y}", "2024\n");
        if (year.values_reliable) {
            ASSERT_TRUE(year.values);
            EXPECT_EQ(std::get<0>(*year.values).tm_year, 124);
        }
        EXPECT_TRUE(TestFixture::check_extent(year, "2024", "2024"));
    }
#endif  // SCN_DISABLE_CHRONO
}

REGISTER_TYPED_TEST_SUITE_P(InteractiveSourceTest,
                            Int,
                            IntBases,
                            IntFailure,
                            IntBasePrefixWithoutDigits,
                            Pointer,
                            Double,
                            DoubleInfinityAndNan,
                            DoubleAfterUtf8LeadByte,
                            Bool,
                            Char,
                            CodePoint,
                            String,
                            StringUtf8,
                            Literal,
                            TwoValues,
                            TrailingWhitespaceReadsPastInput,
                            ClassicLocale,
                            LocalizedBoolNames,
                            Chrono);
