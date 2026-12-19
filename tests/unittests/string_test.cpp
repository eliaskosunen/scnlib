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

#include <iterator>

namespace {

using namespace scn::test;

testing::AssertionResult check_leading_invalid_code_point(
    std::string_view format)
{
    return check_that(scn::scan<std::string>("\xff"
                                             "cd",
                                             scn::runtime_format(format)),
                      FailedWithMessage(scn::scan_error::invalid_scanned_value,
                                        "Invalid encoding in scanned string"));
}

TYPED_TEST(StringSourceTest, DefaultAndStringPresentation)
{
    EXPECT_TRUE(this->check_scan("abc def", "{}", "abc", " def"));
    EXPECT_TRUE(this->check_scan("abc def", "{:s}", "abc", " def"));
    EXPECT_TRUE(this->check_scan("hello world", "{:5}", "hello", " world"));
    EXPECT_TRUE(this->check_scan("   leading", "{}", "leading"));
    EXPECT_TRUE(this->check_error("", "{}", scn::scan_error::end_of_input));
}

TEST(StringTest, CharacterAndUnicodePresentationRequireWidthOrPrecision)
{
    EXPECT_THAT(scn::scan<std::string>("abc def", scn::runtime_format("{:c}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(scn::scan<std::string>("abc def", scn::runtime_format("{:U}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

// The `c` presentation doesn't transcode, so it is accepted only when the
// string has the same character type as the source.
TYPED_TEST(StringSourceTest, CharacterPresentation)
{
    if constexpr (TestFixture::same_char) {
        EXPECT_TRUE(this->check_scan("abc def", "{:.4c}", "abc ", "def"));
        EXPECT_TRUE(this->check_scan("abc def", "{:5c}", "abc d", "ef"));
        EXPECT_TRUE(this->check_scan("abc def", "{:2.5c}", "abc d", "ef"));
    }
    else {
        EXPECT_TRUE(this->check_error("abc def", "{:1c}",
                                      scn::scan_error::invalid_format_string));
        EXPECT_TRUE(this->check_error("", "{:1c}",
                                      scn::scan_error::invalid_format_string));
        EXPECT_TRUE(this->check_error("abc def", "{:.4c}",
                                      scn::scan_error::invalid_format_string));
        EXPECT_TRUE(this->check_error("", "{:.4c}",
                                      scn::scan_error::invalid_format_string));
    }
}

TYPED_TEST(StringSourceTest, UnicodePresentation)
{
    EXPECT_TRUE(this->check_scan("abc def", "{:.4U}", "abc ", "def"));
    EXPECT_TRUE(this->check_scan("abc def", "{:5U}", "abc d", "ef"));
    EXPECT_TRUE(this->check_scan("abc def", "{:2.5U}", "abc d", "ef"));
    EXPECT_TRUE(this->check_scan(" a b", "{:3U}", " a ", "b"));
}

// Unlike `c`, the `U` presentation transcodes between the character types of
// the source and the string.
TYPED_TEST(StringSourceTest, UnicodePresentationTranscodes)
{
    EXPECT_TRUE(this->check_scan(
        text{"a\xc3\xa4\xe4\xb8\x96x", L"a\u00e4\u4e16x"}, "{:3U}",
        text{"a\xc3\xa4\xe4\xb8\x96", L"a\u00e4\u4e16"}, "x"));
}

// U+00E4 is two bytes, and `c` counts them separately
TEST(StringTest, CharacterPresentationWithWidthFromNonContiguousSource)
{
    const auto input = std::string_view{
        "a\xc3\xa4"
        "bcd"};
    const auto source = make_non_contiguous(input);
    auto result = scn::scan<std::string>(source, "{:4c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(),
              "a\xc3\xa4"
              "b");
    EXPECT_EQ(std::distance(source.begin(), result->begin()), 4);

    const auto short_source = make_non_contiguous("abc");
    EXPECT_THAT(scn::scan<std::string>(short_source, "{:4c}"),
                FailedWith(scn::scan_error::length_too_short));
}

// U+00E4 is two bytes, and `U` counts it as one
TEST(StringTest, UnicodePresentationWithWidthFromNonContiguousSource)
{
    const auto input = std::string_view{
        "a\xc3\xa4"
        "bcd"};
    const auto source = make_non_contiguous(input);
    auto result = scn::scan<std::string>(source, "{:4U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(),
              "a\xc3\xa4"
              "bc");
    EXPECT_EQ(std::distance(source.begin(), result->begin()), 5);

    const auto short_source = make_non_contiguous("abc");
    EXPECT_THAT(scn::scan<std::string>(short_source, "{:4U}"),
                FailedWith(scn::scan_error::length_too_short));
}

// Behaves like a character set of every valid code point
TEST(StringTest, UnicodePresentationStopsAtInvalidCodePoint)
{
    const std::string_view input =
        "ab\xff"
        "cd";
    auto result = scn::scan<std::string>(input, "{:.5U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "ab");
    EXPECT_EQ(result->begin(), input.begin() + 2);

    EXPECT_THAT(scn::scan<std::string>(input, "{:5U}"),
                FailedWith(scn::scan_error::length_too_short));
}

TEST(StringTest, UnicodePresentationDoesNotMatchLeadingInvalidCodePoint)
{
    EXPECT_TRUE(check_leading_invalid_code_point("{:.5U}"));
    EXPECT_TRUE(check_leading_invalid_code_point("{:2U}"));
    EXPECT_TRUE(check_leading_invalid_code_point("{:1.5U}"));
}

TEST(StringTest, UnicodePresentationStopsAtLoneSurrogateWide)
{
    std::wstring input = L"ab";
    input.push_back(static_cast<wchar_t>(0xdc00));
    input += L"cd";
    auto result = scn::scan<std::wstring>(input, L"{:.5U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), L"ab");
    EXPECT_EQ(result->begin(), input.begin() + 2);

    EXPECT_THAT(scn::scan<std::wstring>(input, L"{:5U}"),
                FailedWith(scn::scan_error::length_too_short));
    EXPECT_THAT(scn::scan<std::wstring>(input.substr(2), L"{:.5U}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
}

// U+4E00 is 3 bytes long in UTF-8. Precision counts code points.
TEST(StringTest, PrecisionOfOneMultibyteCodePoint)
{
    EXPECT_TRUE(
        check_value<std::string>("\xe4\xb8\x80"
                                 "a",
                                 "{:.1}", "\xe4\xb8\x80", "a"));
    EXPECT_TRUE(
        check_value<std::string>("\xe4\xb8\x80"
                                 "a",
                                 "{:.1[^x]}", "\xe4\xb8\x80", "a"));
    EXPECT_TRUE(
        check_value<std::string>("\xe4\xb8\x80"
                                 "a",
                                 "{:.1s}", "\xe4\xb8\x80", "a"));
}

// Precision longer than the input takes all of it
TEST(StringTest, PrecisionOfMultibyteCodePointAsStringView)
{
    const std::string wide_char = "\xe4\xb8\x80";

    auto result =
        scn::scan<std::string_view>(wide_char, scn::runtime_format("{:.1}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), wide_char);

    result =
        scn::scan<std::string_view>(wide_char, scn::runtime_format("{:.2}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), wide_char);
}

TEST(StringTest, WonkyInput)
{
    const char source[] = {'o', ' ', '\x0f', '\n', '\n', '\xc3'};
    auto input = std::string_view{source, sizeof(source)};

    // `c` doesn't validate the encoding
    auto result = scn::scan<std::string>(input, "{:.64c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), input);
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(StringTest, WonkyInputAndFormatWithTranscoding)
{
    const char source[] = {'a', ']', 'c', '{', '}', '\xdf', ':', '\xb1'};
    auto input = std::string_view{source, sizeof(source)};

    auto result = scn::scan<std::wstring>(input, scn::runtime_format(input));
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
}

TEST(StringTest, WonkyInput2)
{
    const auto input =
        std::string_view{"\303 \245å\377åä\3035\377ååíääccccc\307c\244c"};
    auto result = scn::scan<std::string_view>(input, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));

    const char source[] = {
        '\216', '\030', 0,      0,      0,      0,      0,      0,      0,
        '\216', '\'',   'a',    '\216', '\216', '\216', '\216', '\216', '\216',
        '\216', '\216', '\216', '\216', '\216', '\360', '\237', '\237'};
    auto owned =
        scn::scan<std::string>(std::string_view{source, sizeof(source)}, "{}");
    ASSERT_THAT(owned, FailedWith(scn::scan_error::invalid_scanned_value));
}
}  // namespace
