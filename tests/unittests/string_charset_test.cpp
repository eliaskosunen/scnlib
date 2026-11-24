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
    for (auto fmt : {"{:[]}", "{:[^]}", "{:[a]]}"}) {
        EXPECT_THAT(scn::scan<std::string>("]a", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}

TYPED_TEST(StringSourceTest, CharacterSetOnEmptyInput)
{
    using char_type = typename TestFixture::source_char;
    for (const text& fmt : {text{"{:[a-z]}"}, text{"{:[^\xc3\xa4-\xc3\xb6]}",
                                                   L"{:[^\u00e4-\u00f6]}"}}) {
        EXPECT_TRUE(this->check_error("", fmt, scn::scan_error::end_of_input));

        auto deque_source = std::deque<char_type>{};
        EXPECT_THAT(scn::scan<typename TestFixture::string_type>(
                        deque_source, scn::runtime_format(fmt.as<char_type>())),
                    FailedWith(scn::scan_error::end_of_input))
            << fmt.narrow;
    }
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
    const std::string_view input =
        "ab\xff"
        "cd";
    for (auto fmt : {"{:[a-z]}", "{:[a-z\xc3\xa4]}"}) {
        auto result = scn::scan<std::string>(input, scn::runtime_format(fmt));
        ASSERT_THAT(result, Succeeded()) << fmt;
        EXPECT_EQ(result->value(), "ab") << fmt;
        EXPECT_EQ(result->begin(), input.begin() + 2) << fmt;

        auto view =
            scn::scan<std::string_view>(input, scn::runtime_format(fmt));
        ASSERT_THAT(view, Succeeded()) << fmt;
        EXPECT_EQ(view->value(), "ab") << fmt;
    }
}

// Fails because nothing matched, not because of the invalid encoding
TEST(StringTest, CharacterSetDoesNotMatchLeadingInvalidCodePoint)
{
    for (auto fmt : {"{:[a-z]}", "{:[a-z\xc3\xa4]}"}) {
        auto result = scn::scan<std::string>(
            "\xff"
            "cd",
            scn::runtime_format(fmt));
        ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value))
            << fmt;
        EXPECT_STREQ(result.error().msg(),
                     "No characters matched in [character set]")
            << fmt;
    }
}

// An inverted set consumes an invalid code point,
// and the result fails validation
TEST(StringTest, InvertedCharacterSetRejectsInvalidCodePoint)
{
    for (auto fmt : {"{:[^,]}", "{:[^,\xc3\xa4]}"}) {
        EXPECT_THAT(scn::scan<std::string>("ab\xff"
                                           "cd,x",
                                           scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << fmt;
        EXPECT_THAT(scn::scan<std::string_view>("\xff"
                                                "cd,x",
                                                scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << fmt;
    }
}

// Unlike a high surrogate followed by something else, a lone low surrogate
// can't start a UTF-16 code point.
TEST(StringTest, CharacterSetStopsAtLoneSurrogateWide)
{
    std::wstring input = L"ab";
    input.push_back(static_cast<wchar_t>(0xdc00));
    input += L"cd,x";
    for (auto fmt : {L"{:[a-z]}", L"{:[a-zä]}"}) {
        auto result = scn::scan<std::wstring>(input, scn::runtime_format(fmt));
        ASSERT_THAT(result, Succeeded());
        EXPECT_EQ(result->value(), L"ab");
        EXPECT_EQ(result->begin(), input.begin() + 2);
    }
    for (auto fmt : {L"{:[^,]}", L"{:[^,ä]}"}) {
        EXPECT_THAT(scn::scan<std::wstring>(input, scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_scanned_value));
    }
}

TEST(StringTest, CharacterSetMatchingNothingStringView)
{
    auto result = scn::scan<std::string_view>("123", "{:[a-z]}");
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
}
}  // namespace
