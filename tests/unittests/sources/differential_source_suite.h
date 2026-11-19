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
//  - `file_or_stream`: whether the source is a file or a stream, which is
//    scanned again after each scan, and not a range,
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
    if (TypeParam::single_pass) {
        GTEST_SKIP() << "Known issue: a scan from the range of an earlier scan "
                        "drops what that scan read ahead";
    }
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
    if (TypeParam::single_pass) {
        GTEST_SKIP() << "Known issue: a scan from the range of an earlier scan "
                        "drops what that scan read ahead";
    }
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

TYPED_TEST_P(DifferentialSourceTest, NestedScan)
{
    if (!TypeParam::contiguous) {
        GTEST_SKIP() << "Known issue: a nested scan returns an iterator too "
                        "far ahead";
    }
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
    if (TypeParam::file_or_stream) {
        GTEST_SKIP() << "Known issue: the characters that a throwing scanner "
                        "took are not given back";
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
                            LongWord,
                            ManyIntegers,
                            NestedScan,
                            ThrowingScanner);
