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

#include <scn/scan.h>
#include <scn/xchar.h>

#include <deque>

namespace {

using namespace scn::test;

template <typename CharT>
std::basic_string<CharT> make_single_field_format(std::string_view arg_id,
                                                  std::string_view specs)
{
    std::basic_string<CharT> result{CharT{'{'}};
    for (char ch : arg_id) {
        result.push_back(static_cast<CharT>(ch));
    }
    result.push_back(CharT{':'});
    for (char ch : specs) {
        result.push_back(static_cast<CharT>(ch));
    }
    result.push_back(CharT{'}'});
    return result;
}

// Both scans must succeed or fail alike, with the same error, value and
// remaining input.
template <typename Result>
testing::AssertionResult check_same_result(const Result& first,
                                           const Result& second)
{
    if (first.has_value() != second.has_value()) {
        return testing::AssertionFailure()
               << "One scan succeeded and the other failed";
    }
    if (!first) {
        if (auto result = check_that(first.error().code(),
                                     testing::Eq(second.error().code()));
            !result) {
            return result;
        }
        return check_that(std::string{first.error().msg()},
                          testing::Eq(second.error().msg()));
    }
    if (auto result = check_that(first->value(), testing::Eq(second->value()));
        !result) {
        return result;
    }
    if (first->begin() != second->begin()) {
        return testing::AssertionFailure() << "Remaining inputs differ";
    }
    return testing::AssertionSuccess();
}

constexpr auto invalid_format = scn::scan_error::invalid_format_string;

// For `std::string_view`, which can't be scanned from the non-contiguous source
// that `check_error` also uses
template <typename T>
testing::AssertionResult check_invalid_format(std::string_view source,
                                              std::string_view fmt)
{
    if (auto result =
            check_that(scn::scan<T>(source, scn::runtime_format(fmt)),
                       FailedWith(scn::scan_error::invalid_format_string));
        !result) {
        return result << "\n  Format: " << fmt;
    }
    return testing::AssertionSuccess();
}

TEST(FormatStringTest, ConstructFromLiteral)
{
    scn::scan_format_string<std::string_view, int> str{"{}"};
    EXPECT_EQ(str, std::string_view{"{}"});
}

TEST(FormatStringTest, ValidStringCompileTimeCheck)
{
    auto result = scn::scan<int>("42", SCN_STRING("{}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(std::get<0>(result->values()), 42);
}

TEST(FormatStringTest, EscapedBraces)
{
    auto result = scn::scan<int>("{}123", scn::runtime_format("{{}}{}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
}

TEST(FormatStringTest, TooManyArgsInFormatStringRuntime)
{
    auto result = scn::scan<int>("42 43", scn::runtime_format("{} {}"));
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_format_string));
}
TEST(FormatStringTest, TooManyArgsInArgListRuntime)
{
    auto result = scn::scan<int, int>("42", scn::runtime_format("{}"));
    EXPECT_THAT(result, Failed());
}

TEST(FormatStringTest, AutomaticThenManualIndexingRuntime)
{
    auto result = scn::scan<int, int>("1 2", scn::runtime_format("{} {0}"));
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_format_string));
}
TEST(FormatStringTest, ManualThenAutomaticIndexingRuntime)
{
    auto result = scn::scan<int, int>("1 2", scn::runtime_format("{1} {}"));
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_format_string));
}

testing::AssertionResult check_format_fails(const char* fmt)
{
    return check_that(scn::scan<std::string>("42", scn::runtime_format(fmt)),
                      Failed())
           << "\n  Format: " << testing::PrintToString(fmt);
}

TEST(FormatStringTest, UnexpectedEndOfSpecs)
{
    EXPECT_TRUE(check_format_fails("{"));
    EXPECT_TRUE(check_format_fails("{\n"));
    EXPECT_TRUE(check_format_fails("{:"));
    EXPECT_TRUE(check_format_fails("{:\n"));
}

TEST(FormatStringTest, NonTerminatedCharacterSet)
{
    auto result = scn::scan<std::string>("abc", scn::runtime_format("{:["));
    EXPECT_THAT(result, Failed());
}
TEST(FormatStringTest, InvalidRangeSet)
{
    auto result =
        scn::scan<std::string>("abcd", scn::runtime_format("{:[c-a]}"));
    ASSERT_THAT(result, Failed());
}

TEST(FormatStringTest, FillAndAlignmentAreInvalid)
{
    EXPECT_TRUE(check_error<std::string>("abcd", "{:<}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:>5}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:^5}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:*^5}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:x<3}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:_>4c}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:<5s}", invalid_format));
    EXPECT_TRUE(
        check_error<std::string>("abcd", "{:\xc3\xa4>4}", invalid_format));
    EXPECT_TRUE(
        check_error<std::string>("abcd", "{:\xc3\x28>4}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:{^}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:\xe4\xb8", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:<}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:>5}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:^5}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:*^5}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:x<3}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:_>4c}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:<5s}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:\xc3\xa4>4}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:\xc3\x28>4}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:{^}", invalid_format));
    EXPECT_TRUE(check_error<int>("42", "{:\xe4\xb8", invalid_format));
}

TEST(FormatStringTest, CharacterSetClassesAndEscapesRejected)
{
    EXPECT_TRUE(
        check_error<std::string>("abc1", "{:[:alpha:]}", invalid_format));
    EXPECT_TRUE(
        check_error<std::string>("abc1", "{:[[:alpha:]]}", invalid_format));
    EXPECT_TRUE(
        check_error<std::string>("abc1", "{:[a[:digit:]]}", invalid_format));
    EXPECT_TRUE(
        check_error<std::string>("abc1", "{:[^[:digit:]]}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abc1", "{:[\\d]}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abc1", "{:[\\w]}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abc1", "{:[a-\\d]}", invalid_format));
    EXPECT_TRUE(check_invalid_format<std::string_view>("abc1", "{:[:alpha:]}"));
    EXPECT_TRUE(
        check_invalid_format<std::string_view>("abc1", "{:[[:alpha:]]}"));
    EXPECT_TRUE(
        check_invalid_format<std::string_view>("abc1", "{:[a[:digit:]]}"));
    EXPECT_TRUE(
        check_invalid_format<std::string_view>("abc1", "{:[^[:digit:]]}"));
    EXPECT_TRUE(check_invalid_format<std::string_view>("abc1", "{:[\\d]}"));
    EXPECT_TRUE(check_invalid_format<std::string_view>("abc1", "{:[\\w]}"));
    EXPECT_TRUE(check_invalid_format<std::string_view>("abc1", "{:[a-\\d]}"));
}

TEST(FormatStringTest, CharacterSetLiteralColon)
{
    auto result =
        scn::scan<std::string>("a:b:c", scn::runtime_format("{:[a:b]}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "a:b:");
    EXPECT_STREQ(result->begin(), "c");
}

TEST(FormatStringTest, CharacterSetOnlyColon)
{
    auto result = scn::scan<std::string>("::a", "{:[:]}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "::");
    EXPECT_STREQ(result->begin(), "a");
}

TEST(FormatStringTest, CharacterSetLiteralBackslash)
{
    // Backslash is a literal: [a\-z] is 'a' and the range '\' to 'z'
    auto result =
        scn::scan<std::string>("a\\q-", scn::runtime_format("{:[a\\-z]}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "a\\q");
    EXPECT_STREQ(result->begin(), "-");
}

template <typename T, typename Source>
testing::AssertionResult check_same_as_indexed_field_from(const Source& source,
                                                          std::string_view spec)
{
    const auto fast_format = make_single_field_format<char>("", spec);
    const auto general_format = make_single_field_format<char>("0", spec);
    auto fast = scn::scan<T>(source, scn::runtime_format(fast_format));
    auto general = scn::scan<T>(source, scn::runtime_format(general_format));
    return check_same_result(fast, general);
}

// "{:...}" takes the single-field fast path when its specs are valid, and
// "{0:...}" never does, so the results must be the same
template <typename T>
testing::AssertionResult check_same_as_indexed_field(std::string_view text,
                                                     std::string_view spec)
{
    if (auto result = check_same_as_indexed_field_from<T>(text, spec);
        !result) {
        return result << "\n  Fast path vs. general path, spec: " << spec
                      << ", contiguous source: "
                      << testing::PrintToString(text);
    }
    const auto source = make_non_contiguous(text);
    if (auto result = check_same_as_indexed_field_from<T>(source, spec);
        !result) {
        return result << "\n  Fast path vs. general path, spec: " << spec
                      << ", non-contiguous source: "
                      << testing::PrintToString(text);
    }
    return testing::AssertionSuccess();
}

template <typename T, typename Source>
testing::AssertionResult check_same_as_with_large_precision_from(
    const Source& source,
    std::string_view type)
{
    const auto format = "{:" + std::string{type} + "}";
    const auto precision_format = "{:.1000" + std::string{type} + "}";
    auto plain = scn::scan<T>(source, scn::runtime_format(format));
    auto with_precision =
        scn::scan<T>(source, scn::runtime_format(precision_format));
    return check_same_result(plain, with_precision);
}

// Without width and precision, the reader skips the width handling.
// A precision larger than the input goes through it, but must give the
// same results.
template <typename T>
testing::AssertionResult check_same_as_with_large_precision(
    std::string_view text,
    std::string_view type)
{
    if (auto result = check_same_as_with_large_precision_from<T>(text, type);
        !result) {
        return result << "\n  Plain format vs. format with precision, type: "
                      << type << ", contiguous source: "
                      << testing::PrintToString(text);
    }
    const auto source = make_non_contiguous(text);
    if (auto result = check_same_as_with_large_precision_from<T>(source, type);
        !result) {
        return result << "\n  Plain format vs. format with precision, type: "
                      << type << ", non-contiguous source: "
                      << testing::PrintToString(text);
    }
    return testing::AssertionSuccess();
}

TEST(FormatStringTest, SameAsIndexedFieldInt)
{
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", ""));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", ""));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", ""));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "*^5.3"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "*^5.3"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "*^5.3"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "r7"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "r7"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "r7"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "[0-9]"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "[0-9]"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "[0-9]"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "d"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "b"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "i"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "o"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "u"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("  -123abc", "Lx"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("0x1F rest", "Lx"));
    EXPECT_TRUE(check_same_as_indexed_field<int>("", "Lx"));
}

TEST(FormatStringTest, SameAsIndexedFieldUnsigned)
{
    EXPECT_TRUE(check_same_as_indexed_field<unsigned>("  -123abc", ""));
    EXPECT_TRUE(check_same_as_indexed_field<unsigned>("0x1F rest", ""));
    EXPECT_TRUE(check_same_as_indexed_field<unsigned>("  -123abc", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<unsigned>("0x1F rest", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<unsigned>("", ""));
    EXPECT_TRUE(check_same_as_indexed_field<unsigned>("  -123abc", "L"));
}

TEST(FormatStringTest, SameAsIndexedFieldDouble)
{
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", ""));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", ""));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "a"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", "a"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "*<8.3f"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", "*<8.3f"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", "x"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "e"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "g"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", "f"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("3.25e2 x", ".3"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", "f"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", "e"));
    EXPECT_TRUE(check_same_as_indexed_field<double>("abc", ".3"));
}

TEST(FormatStringTest, SameAsIndexedFieldString)
{
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", ""));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("", ""));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", ".3"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("", ".3"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", "[a-c]"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("", "[a-c]"));
    EXPECT_TRUE(
        check_same_as_indexed_field<std::string>("abcd efg", "/[a-z]+/"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("", "/[a-z]+/"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", "d"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("", "d"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", ".0"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", "[^ ]"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("abcd efg", "s"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("  xyz", "[a-c]"));
    EXPECT_TRUE(check_same_as_indexed_field<std::string>("  xyz", "/[a-z]+/"));
}

TEST(FormatStringTest, SameAsIndexedFieldBool)
{
    EXPECT_TRUE(check_same_as_indexed_field<bool>("true", ""));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("yes", ""));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("true", "i"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("yes", "i"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("true", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("yes", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("true", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("yes", "c"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("1", ""));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("1", "s"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("1", "i"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("1", "L"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("1", "d"));
    EXPECT_TRUE(check_same_as_indexed_field<bool>("1", "c"));
}

TEST(FormatStringTest, SameAsLargePrecisionInt)
{
    EXPECT_TRUE(check_same_as_with_large_precision<int>("0x1F rest", "d"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("", "d"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("0x1F rest", "x"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("", "x"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("0x1F rest", "r7"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("", "r7"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("0x1F rest", "L"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("", "L"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("z", "d"));
    EXPECT_TRUE(check_same_as_with_large_precision<int>("z", "L"));
}

TEST(FormatStringTest, SameAsLargePrecisionDouble)
{
    EXPECT_TRUE(check_same_as_with_large_precision<double>("3.25e2 x", "f"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("inf", "f"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("3.25e2 x", "a"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("inf", "a"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("3.25e2 x", "L"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("inf", "L"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("0x1.8p1", "a"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>(" -0.5", "f"));
    EXPECT_TRUE(check_same_as_with_large_precision<double>("0x1.8p1", "e"));
}

TEST(FormatStringTest, SameAsLargePrecisionBool)
{
    EXPECT_TRUE(check_same_as_with_large_precision<bool>("true", "i"));
    EXPECT_TRUE(check_same_as_with_large_precision<bool>("false x", "i"));
}

TEST(FormatStringTest, SingleFieldWithSpecs)
{
    auto contiguous = scn::scan<int>("  ff rest", scn::runtime_format("{:x}"));
    ASSERT_THAT(contiguous, Succeeded());
    EXPECT_EQ(contiguous->value(), 0xff);
    EXPECT_EQ(std::string(contiguous->begin(), contiguous->end()), " rest");

    auto source = make_non_contiguous("123 a");
    auto non_contiguous = scn::scan<int>(source, scn::runtime_format("{:.2d}"));
    ASSERT_THAT(non_contiguous, Succeeded());
    EXPECT_EQ(non_contiguous->value(), 12);
    ASSERT_NE(non_contiguous->begin(), source.end());
    EXPECT_EQ(*non_contiguous->begin(), '3');

    EXPECT_THAT(scn::scan<int>("abc", scn::runtime_format("{:d}")),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(
        scn::scan<int>(make_non_contiguous("2"), scn::runtime_format("{:b}")),
        FailedWith(scn::scan_error::invalid_scanned_value));
}

TEST(FormatStringTest, SingleFieldWithSpecsInvalidForString)
{
    EXPECT_THAT(scn::scan<std::string>("abc", scn::runtime_format("{:d}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

// Not a single field: handled by the general format string parser
TEST(FormatStringTest, SingleFieldWithSpecsAndOtherText)
{
    auto result = scn::scan<int>("1}", scn::runtime_format("{:d}}}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 1);
    EXPECT_THAT(result->range(), IsEmptyRange());

    EXPECT_THAT(scn::scan<int>("1}", scn::runtime_format("{:d}}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(scn::scan<int>("1 2", scn::runtime_format("{:d}{:d}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

testing::AssertionResult check_whitespace_skipped(const char* fmt)
{
    auto result = scn::scan<char, char>("a \n\tb", scn::runtime_format(fmt));
    if (!result) {
        return testing::AssertionFailure()
               << "Scan failed with format " << testing::PrintToString(fmt)
               << ": " << testing::PrintToString(result.error());
    }
    if (auto range_result = check_that(result->range(), IsEmptyRange());
        !range_result) {
        return range_result << "\n  Format: " << testing::PrintToString(fmt);
    }
    auto [a, b] = result->values();
    if (a != 'a' || b != 'b') {
        return testing::AssertionFailure()
               << "Scanned " << testing::PrintToString(a) << " and "
               << testing::PrintToString(b) << " with format "
               << testing::PrintToString(fmt);
    }
    return testing::AssertionSuccess();
}

TEST(FormatStringTest, WhitespaceInFormatSkipsAnyWhitespace)
{
    EXPECT_TRUE(check_whitespace_skipped("{} {}"));
    EXPECT_TRUE(check_whitespace_skipped("{}\n{}"));
    EXPECT_TRUE(check_whitespace_skipped("{}\n {}"));
}

TEST(FormatStringTest, LiteralsAndWhitespace)
{
    auto result =
        scn::scan<std::string>("a b c", scn::runtime_format("a {} c"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "b");
}

TEST(FormatStringTest, LongFormatString)
{
    EXPECT_TRUE(check_value<std::string>(
        "abcdefghijklmnopqrstuvwxyz 1 234567890",
        "abcdefghijklmnopqrstuvwxyz {} 23456789", "1", "0"));
    EXPECT_TRUE(check_value<char>(
        "abcdefghijklmnopqrstuvwxyz {}1{} 234567890",
        "abcdefghijklmnopqrstuvwxyz {{}}{}{{}} 23456789", '1', "0"));
}

TEST(FormatStringTest, MatchLiteralInvalidEncoding)
{
    auto result =
        scn::scan<>("\xc3\na\xa4", scn::runtime_format("\xc3\na\xa4"));
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_format_string));
}

TEST(FormatStringTest, FuzzingError)
{
    using namespace std::string_view_literals;
    auto s =
        ":+{}{\000\000\000}\000\000\000\000\000\000\000\000\000\000\000\000}}U\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247{{\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\247\377\377\377\377\377\377\377\377\377\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\346\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377\377\000\000[}\000"sv;
    auto result = scn::scan<std::string>(s, scn::runtime_format(s));
    ASSERT_THAT(result, Failed());
}

TEST(FormatStringTest, FuzzingError2)
{
    char narrow_s[] = {'{', 0, 0, 0,   ':', 0, 0, 0,  '[',
                       0,   0, 0, '^', 0,   0, 0, ']'};
    std::wstring ws;
    ws.resize(sizeof(narrow_s) / sizeof(wchar_t));
    std::memcpy(ws.data(), narrow_s, sizeof(narrow_s));
    auto result = scn::scan<wchar_t>(ws, scn::runtime_format(ws));
    ASSERT_THAT(result, Failed());
}

TEST(FormatStringTest, InvalidWidthOrPrecision)
{
    // Zero width
    EXPECT_TRUE(check_error<int>("42000", "{:0}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:0d}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:0.5}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:00}", invalid_format));
    // Leading zero
    EXPECT_TRUE(check_error<int>("42000", "{:05}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:005}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:.05}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:5.05}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:05.5}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:.00}", invalid_format));
    // Precision without digits
    EXPECT_TRUE(check_error<int>("42000", "{:.}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:5.}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:.d}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:.L}", invalid_format));
    EXPECT_TRUE(check_error<int>("42000", "{:5.L}", invalid_format));
    // Too large
    EXPECT_TRUE(
        check_error<int>("42000", "{:99999999999999999999}", invalid_format));
    EXPECT_TRUE(
        check_error<int>("42000", "{:.99999999999999999999}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:.0}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:.0c}", invalid_format));
    EXPECT_TRUE(check_error<std::string>("abcd", "{:5.0}", invalid_format));
    EXPECT_TRUE(check_error<double>("1.5", "{:.0f}", invalid_format));
}

// A string literal is split after a hex escape that is followed by a digit
// ("\xc3\xa4" "42"), because the escape would otherwise take the digit as
// part of its value.
TEST(FormatStringTest, NonAsciiLiteral)
{
    // "ä{}"
    auto prefix = scn::scan<int>(
        "\xc3\xa4"
        "42",
        scn::runtime_format("\xc3\xa4{}"));
    ASSERT_THAT(prefix, Succeeded());
    EXPECT_EQ(prefix->value(), 42);

    // "{} €"
    auto suffix = scn::scan<int>("42 \xe2\x82\xac", "{} \xe2\x82\xac");
    ASSERT_THAT(suffix, Succeeded());
    EXPECT_EQ(suffix->value(), 42);
    EXPECT_TRUE(suffix->range().empty());
}

TEST(FormatStringTest, NonAsciiLiteralNonContiguousSource)
{
    const auto source = make_non_contiguous(
        "\xc3\xa4"
        "42 \xe2\x82\xac");
    auto result = scn::scan<int>(source, "\xc3\xa4{} \xe2\x82\xac");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 42);
    EXPECT_TRUE(result->begin() == source.end());
}

TEST(FormatStringTest, NonAsciiLiteralMismatch)
{
    // The literal is "ä" ("\xc3\xa4"). The sources start with "Ĥ" and "ã",
    // which differ from it in the first and in the second code unit
    EXPECT_THAT(scn::scan<int>("\xc4\xa4"
                               "42",
                               "\xc3\xa4{}"),
                FailedWith(scn::scan_error::invalid_literal));
    EXPECT_THAT(scn::scan<int>("\xc3\xa3"
                               "42",
                               "\xc3\xa4{}"),
                FailedWith(scn::scan_error::invalid_literal));

    // The source ends in the middle of the code point
    EXPECT_THAT(scn::scan<int>("\xc3", "\xc3\xa4{}"),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(FormatStringTest, NonAsciiLiteralWide)
{
    auto result = scn::scan<int>(L"ä42", L"ä{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 42);

    // U+1F600 is a surrogate pair where `wchar_t` is 16 bits
    auto astral = scn::scan<int>(
        L"\U0001F600"
        L"42",
        scn::runtime_format(L"\U0001F600{}"));
    ASSERT_THAT(astral, Succeeded());
    EXPECT_EQ(astral->value(), 42);
}
}  // namespace
