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

#include "string_test_common.h"

#include <scn/scan.h>
#include <scn/xchar.h>

#include <deque>

namespace {

using namespace scn::test;

template <typename Fixture>
testing::AssertionResult check_empty_charset(const text& format)
{
    using char_type = typename Fixture::source_char;
    if (auto result =
            Fixture::check_error("", format, scn::scan_error::end_of_input);
        !result) {
        return result;
    }

    auto deque_source = std::deque<char_type>{};
    return check_that(
               scn::scan<typename Fixture::string_type>(
                   deque_source, scn::runtime_format(format.as<char_type>())),
               FailedWith(scn::scan_error::end_of_input))
           << "\n  Format: " << format.narrow;
}

testing::AssertionResult check_leading_invalid_code_point(
    std::string_view format)
{
    return check_that(
        scn::scan<std::string>("\xff"
                               "cd",
                               scn::runtime_format(format)),
        FailedWithMessage(scn::scan_error::invalid_scanned_value,
                          "No characters matched in [character set]"));
}

testing::AssertionResult check_wide_set_stops_at_lone_surrogate(
    const std::wstring& input,
    std::wstring_view format)
{
    auto result = scn::scan<std::wstring>(input, scn::runtime_format(format));
    if (!result) {
        return testing::AssertionFailure()
               << "Scan failed: " << testing::PrintToString(result.error());
    }
    if (result->value() != L"ab" || result->begin() != input.begin() + 2) {
        return testing::AssertionFailure() << "Unexpected result";
    }
    return testing::AssertionSuccess();
}

testing::AssertionResult check_wide_inverted_set_rejects_lone_surrogate(
    const std::wstring& input,
    std::wstring_view format)
{
    return check_that(
        scn::scan<std::wstring>(input, scn::runtime_format(format)),
        FailedWith(scn::scan_error::invalid_scanned_value));
}

TYPED_TEST(StringSourceTest, CharacterSetPresentation)
{
    EXPECT_TRUE(this->check_scan("abc def", "{:[a-z]}", "abc", " def"));
}

// ü (U+00FC) is not in [a-ä] (U+0061..U+00E4)
TYPED_TEST(StringSourceTest, CharacterSetRangeAcrossAsciiBoundary)
{
    EXPECT_TRUE(this->check_scan(
        text{"bcd\xc3\xa4\xc3\xbcz", L"bcd\u00e4\u00fcz"},
        text{"{:[a-\xc3\xa4]}", L"{:[a-\u00e4]}"},
        text{"bcd\xc3\xa4", L"bcd\u00e4"}, text{"\xc3\xbcz", L"\u00fcz"}));
    EXPECT_TRUE(this->check_scan(text{"XY\xc3\xa4z", L"XY\u00e4z"},
                                 text{"{:[^a-\xc3\xa4]}", L"{:[^a-\u00e4]}"},
                                 "XY", text{"\xc3\xa4z", L"\u00e4z"}));
}

TYPED_TEST(StringSourceTest, CharacterSetLeadingBracket)
{
    EXPECT_TRUE(this->check_scan("a]bc]d", "{:[]abc]}", "a]bc]", "d"));
    EXPECT_TRUE(this->check_scan("]]a", "{:[]]}", "]]", "a"));
    EXPECT_TRUE(this->check_scan("xyz]abc", "{:[^]abc]}", "xyz", "]abc"));
    EXPECT_TRUE(this->check_scan("ab]c", "{:[^]]}", "ab", "]c"));
    // ']' (0x5d) .. 'a' (0x61) includes ^ _ `
    EXPECT_TRUE(this->check_scan("]^_`a-b", "{:[]-a]}", "]^_`a", "-b"));
    EXPECT_TRUE(this->check_scan("-b_c", "{:[^]-a]}", "-b", "_c"));
    EXPECT_TRUE(this->check_scan("]-^", "{:[]-]}", "]-", "^"));
    EXPECT_TRUE(this->check_scan(text{"\xc3\xa4]\xc3\xb6", L"\u00e4]\u00f6"},
                                 text{"{:[]\xc3\xa4]}", L"{:[]\u00e4]}"},
                                 text{"\xc3\xa4]", L"\u00e4]"},
                                 text{"\xc3\xb6", L"\u00f6"}));
}

TEST(StringTest, CharacterSetBracketErrors)
{
    EXPECT_TRUE(check_error<std::string>(
        "]a", "{:[]}", scn::scan_error::invalid_format_string));
    EXPECT_TRUE(check_error<std::string>(
        "]a", "{:[^]}", scn::scan_error::invalid_format_string));
    EXPECT_TRUE(check_error<std::string>(
        "]a", "{:[a]]}", scn::scan_error::invalid_format_string));
}

TYPED_TEST(StringSourceTest, CharacterSetOnEmptyInput)
{
    EXPECT_TRUE(check_empty_charset<TestFixture>("{:[a-z]}"));
    EXPECT_TRUE(check_empty_charset<TestFixture>(
        text{"{:[^\xc3\xa4-\xc3\xb6]}", L"{:[^\u00e4-\u00f6]}"}));
}

TYPED_TEST(StringSourceTest, CharacterSetNonMatchingInputIsNotEndOfInput)
{
    EXPECT_TRUE(this->check_error("\n", "{:[^\n]}",
                                  scn::scan_error::invalid_scanned_value));
}

TYPED_TEST(StringSourceTest, CharacterSetMatchingNothing)
{
    constexpr auto code = scn::scan_error::invalid_scanned_value;
    EXPECT_TRUE(this->check_error("123", "{:[a-z]}", code));
    EXPECT_TRUE(this->check_error("abc", "{:[^a-z]}", code));
    EXPECT_TRUE(this->check_error(
        "abc", text{"{:[\xc3\xa4-\xc3\xb6]}", L"{:[\u00e4-\u00f6]}"}, code));
    EXPECT_TRUE(this->check_error(
        text{"\xc3\xa4", L"\u00e4"},
        text{"{:[^\xc3\xa4-\xc3\xb6]}", L"{:[^\u00e4-\u00f6]}"}, code));
}

// An invalid code point is in no set: a non-inverted set stops before it,
// with or without non-ASCII members
TEST(StringTest, CharacterSetStopsAtInvalidCodePoint)
{
    EXPECT_TRUE(
        check_value<std::string>("ab\xff"
                                 "cd",
                                 "{:[a-z]}", "ab",
                                 "\xff"
                                 "cd"));
    EXPECT_TRUE(
        check_value<std::string>("ab\xff"
                                 "cd",
                                 "{:[a-z\xc3\xa4]}", "ab",
                                 "\xff"
                                 "cd"));
}

// Fails because nothing matched, not because of the invalid encoding
TEST(StringTest, CharacterSetDoesNotMatchLeadingInvalidCodePoint)
{
    EXPECT_TRUE(check_leading_invalid_code_point("{:[a-z]}"));
    EXPECT_TRUE(check_leading_invalid_code_point("{:[a-z\xc3\xa4]}"));
}

// An inverted set consumes an invalid code point,
// and the result fails validation
TEST(StringTest, InvertedCharacterSetRejectsInvalidCodePoint)
{
    EXPECT_TRUE(check_error<std::string>(
        "ab\xff"
        "cd,x",
        "{:[^,]}", scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_error<std::string>(
        "ab\xff"
        "cd,x",
        "{:[^,\xc3\xa4]}", scn::scan_error::invalid_scanned_value));
}

// Unlike a high surrogate followed by something else, a lone low surrogate
// can't start a UTF-16 code point.
TEST(StringTest, CharacterSetStopsAtLoneSurrogateWide)
{
    std::wstring input = L"ab";
    input.push_back(static_cast<wchar_t>(0xdc00));
    input += L"cd,x";
    EXPECT_TRUE(check_wide_set_stops_at_lone_surrogate(input, L"{:[a-z]}"));
    EXPECT_TRUE(check_wide_set_stops_at_lone_surrogate(input, L"{:[a-zä]}"));
    EXPECT_TRUE(
        check_wide_inverted_set_rejects_lone_surrogate(input, L"{:[^,]}"));
    EXPECT_TRUE(
        check_wide_inverted_set_rejects_lone_surrogate(input, L"{:[^,ä]}"));
}
}  // namespace
