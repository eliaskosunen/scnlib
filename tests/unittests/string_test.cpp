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

#include <scn/istream.h>
#include <scn/scan.h>
#include <scn/xchar.h>

#include "test_common.h"

#include <array>
#include <iterator>
#include <sstream>

TEST(StringTest, DefaultNarrowStringFromNarrowSource)
{
    auto result = scn::scan<std::string>("abc def", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), " def");
    EXPECT_EQ(result->value(), "abc");
}
TEST(StringTest, DefaultWideStringFromWideSource)
{
    auto result = scn::scan<std::wstring>(L"abc def", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), L" def");
    EXPECT_EQ(result->value(), L"abc");
}

TEST(StringTest, DefaultNarrowStringFromWideSource)
{
    auto result = scn::scan<std::string>(L"abc def", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), L" def");
    EXPECT_EQ(result->value(), "abc");
}
TEST(StringTest, DefaultWideStringFromNarrowSource)
{
    auto result = scn::scan<std::wstring>("abc def", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), " def");
    EXPECT_EQ(result->value(), L"abc");
}

TEST(StringTest, StringPresentationNarrowStringFromNarrowSource)
{
    auto result = scn::scan<std::string>("abc def", "{:s}");
    EXPECT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), " def");
    EXPECT_EQ(result->value(), "abc");
}
TEST(StringTest, StringPresentationWideStringFromWideSource)
{
    auto result = scn::scan<std::wstring>(L"abc def", L"{:s}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), L" def");
    EXPECT_EQ(result->value(), L"abc");
}

TEST(StringTest, StringPresentationNarrowStringFromWideSource)
{
    auto result = scn::scan<std::string>(L"abc def", L"{:s}");
    EXPECT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), L" def");
    EXPECT_EQ(result->value(), "abc");
}
TEST(StringTest, StringPresentationWideStringFromNarrowSource)
{
    auto result = scn::scan<std::wstring>("abc def", "{:s}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), " def");
    EXPECT_EQ(result->value(), L"abc");
}

TEST(StringTest, CharacterPresentationRequiresWidthOrPrecision)
{
    auto result =
        scn::scan<std::string>("abc def", scn::runtime_format("{:c}"));
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_format_string));
}

TEST(StringTest, CharacterPresentationWithWidth)
{
    auto result = scn::scan<std::string>("abc def", "{:5c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), "ef");
    EXPECT_EQ(result->value(), "abc d");

    auto with_precision = scn::scan<std::string>("abc def", "{:2.5c}");
    ASSERT_THAT(with_precision, Succeeded());
    EXPECT_STREQ(with_precision->begin(), "ef");
    EXPECT_EQ(with_precision->value(), "abc d");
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

#if !SCN_DISABLE_IOSTREAM
TEST(StringTest, CharacterPresentationWithWidthFromIstream)
{
    std::istringstream stream{
        "a\xc3\xa4"
        "bcd"};
    auto result = scn::scan<std::string>(stream, "{:4c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(),
              "a\xc3\xa4"
              "b");
    std::string rest;
    std::getline(stream, rest);
    EXPECT_EQ(rest, "cd");

    std::istringstream short_stream{"abc"};
    EXPECT_THAT(scn::scan<std::string>(short_stream, "{:4c}"),
                FailedWith(scn::scan_error::length_too_short));
}
#endif

TEST(StringTest, CharacterPresentationNarrowStringFromNarrowSource)
{
    auto result = scn::scan<std::string>("abc def", "{:.4c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), "def");
    EXPECT_EQ(result->value(), "abc ");
}
TEST(StringTest, CharacterPresentationWideStringFromWideSource)
{
    auto result = scn::scan<std::wstring>(L"abc def", L"{:.4c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), L"def");
    EXPECT_EQ(result->value(), L"abc ");
}

// `c` doesn't transcode
TEST(StringTest, CharacterPresentationNarrowStringFromWideSource)
{
    for (auto fmt : {L"{:1c}", L"{:.4c}"}) {
        EXPECT_THAT(
            scn::scan<std::string>(L"abc def", scn::runtime_format(fmt)),
            FailedWith(scn::scan_error::invalid_format_string));
        EXPECT_THAT(scn::scan<std::string>(L"", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string));
    }
}
TEST(StringTest, CharacterPresentationWideStringFromNarrowSource)
{
    for (auto fmt : {"{:1c}", "{:.4c}"}) {
        EXPECT_THAT(
            scn::scan<std::wstring>("abc def", scn::runtime_format(fmt)),
            FailedWith(scn::scan_error::invalid_format_string));
        EXPECT_THAT(scn::scan<std::wstring>("", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string));
    }
}

TEST(StringTest, UnicodePresentationRequiresWidthOrPrecision)
{
    EXPECT_THAT(scn::scan<std::string>("abc def", scn::runtime_format("{:U}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(
        scn::scan<std::wstring>(L"abc def", scn::runtime_format(L"{:U}")),
        FailedWith(scn::scan_error::invalid_format_string));
}

TEST(StringTest, UnicodePresentationWithWidth)
{
    auto result = scn::scan<std::string>("abc def", "{:5U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), "ef");
    EXPECT_EQ(result->value(), "abc d");

    auto with_precision = scn::scan<std::string>("abc def", "{:2.5U}");
    ASSERT_THAT(with_precision, Succeeded());
    EXPECT_STREQ(with_precision->begin(), "ef");
    EXPECT_EQ(with_precision->value(), "abc d");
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

#if !SCN_DISABLE_IOSTREAM
TEST(StringTest, UnicodePresentationWithWidthFromIstream)
{
    std::istringstream stream{
        "a\xc3\xa4"
        "bcd"};
    auto result = scn::scan<std::string>(stream, "{:4U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(),
              "a\xc3\xa4"
              "bc");
    std::string rest;
    std::getline(stream, rest);
    EXPECT_EQ(rest, "d");

    std::istringstream short_stream{"abc"};
    EXPECT_THAT(scn::scan<std::string>(short_stream, "{:4U}"),
                FailedWith(scn::scan_error::length_too_short));
}
#endif

TEST(StringTest, UnicodePresentationDoesNotSkipLeadingWhitespace)
{
    auto result = scn::scan<std::string>(" a b", "{:3U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), " a ");
}

TEST(StringTest, UnicodePresentationNarrowStringFromNarrowSource)
{
    auto result = scn::scan<std::string>("abc def", "{:.4U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), "def");
    EXPECT_EQ(result->value(), "abc ");
}
TEST(StringTest, UnicodePresentationWideStringFromWideSource)
{
    auto result = scn::scan<std::wstring>(L"abc def", L"{:.4U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_STREQ(result->begin(), L"def");
    EXPECT_EQ(result->value(), L"abc ");
}

// Unlike `c`, `U` transcodes
TEST(StringTest, UnicodePresentationNarrowStringFromWideSource)
{
    auto result = scn::scan<std::string>(L"a\u00e4\u4e16x", L"{:3U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "a\xc3\xa4\xe4\xb8\x96");
    EXPECT_STREQ(result->begin(), L"x");
}
TEST(StringTest, UnicodePresentationWideStringFromNarrowSource)
{
    auto result = scn::scan<std::wstring>(
        "a\xc3\xa4\xe4\xb8\x96"
        "x",
        "{:3U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), L"a\u00e4\u4e16");
    EXPECT_STREQ(result->begin(), "x");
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

    auto exact = scn::scan<std::string>(input, "{:2U}");
    ASSERT_THAT(exact, Succeeded());
    EXPECT_EQ(exact->value(), "ab");

    EXPECT_THAT(scn::scan<std::string>(input, "{:5U}"),
                FailedWith(scn::scan_error::length_too_short));
    EXPECT_THAT(scn::scan<std::string>(input, "{:3.5U}"),
                FailedWith(scn::scan_error::length_too_short));
}

TEST(StringTest, UnicodePresentationDoesNotMatchLeadingInvalidCodePoint)
{
    for (auto fmt : {"{:.5U}", "{:2U}", "{:1.5U}"}) {
        auto result = scn::scan<std::string>(
            "\xff"
            "cd",
            scn::runtime_format(fmt));
        ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value))
            << fmt;
        EXPECT_STREQ(result.error().msg(), "Invalid encoding in scanned string")
            << fmt;
    }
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
    const std::string wide_char = "\xe4\xb8\x80";

    constexpr std::array<const char*, 3> formats{"{:.1}", "{:.1[^x]}",
                                                 "{:.1s}"};
    for (auto fmt : formats) {
        const auto input = wide_char + "a";
        auto result = scn::scan<std::string>(input, scn::runtime_format(fmt));
        ASSERT_THAT(result, Succeeded()) << fmt;
        EXPECT_EQ(result->value(), wide_char) << fmt;
        EXPECT_EQ(result->begin(), input.begin() + 3) << fmt;

        auto deque_source = make_non_contiguous(wide_char);
        deque_source.push_back('a');
        auto from_deque =
            scn::scan<std::string>(deque_source, scn::runtime_format(fmt));
        ASSERT_THAT(from_deque, Succeeded()) << fmt;
        EXPECT_EQ(from_deque->value(), wide_char) << fmt;
        EXPECT_EQ(from_deque->begin(), deque_source.begin() + 3) << fmt;
    }
}

TEST(StringTest, PrecisionOfOneMultibyteCodePointStringView)
{
    const std::string wide_char = "\xe4\xb8\x80";

    auto result =
        scn::scan<std::string_view>(wide_char, scn::runtime_format("{:.1}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), wide_char);
}

// `c` counts code units, and can split a code point
TEST(StringTest, CharacterPresentationSplitsMultibyteCodePoint)
{
    const std::string input = "\xe4\xb8\x80";

    auto result = scn::scan<std::string>(input, "{:.1c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "\xe4");
    EXPECT_EQ(result->begin(), input.begin() + 1);

    auto view = scn::scan<std::string_view>(input, "{:2c}");
    ASSERT_THAT(view, Succeeded());
    EXPECT_EQ(view->value(), "\xe4\xb8");
    EXPECT_EQ(view->begin(), input.begin() + 2);
}

TEST(StringTest, PrecisionLongerThanInput)
{
    const std::string wide_char = "\xe4\xb8\x80";

    constexpr std::array<const char*, 2> formats{"{:.2}", "{:.2[^x]}"};
    for (auto fmt : formats) {
        auto result =
            scn::scan<std::string>(wide_char, scn::runtime_format(fmt));
        ASSERT_THAT(result, Succeeded()) << fmt;
        EXPECT_EQ(result->value(), wide_char) << fmt;
    }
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
}

TEST(StringTest, WonkyInput3)
{
    const char source[] = {
        '\216', '\030', 0,      0,      0,      0,      0,      0,      0,
        '\216', '\'',   'a',    '\216', '\216', '\216', '\216', '\216', '\216',
        '\216', '\216', '\216', '\216', '\216', '\360', '\237', '\237'};
    auto input = std::string_view{source, sizeof(source)};

    auto result = scn::scan<std::string>(input, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
}

TEST(StringTest, EmptyString)
{
    auto result = scn::scan<std::string>("", "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
}

TEST(StringTest, StringWithWidth)
{
    auto result = scn::scan<std::string>("hello world", "{:5}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "hello");
    EXPECT_STREQ(result->begin(), " world");
}

TEST(StringTest, StringWithWhitespace)
{
    auto result = scn::scan<std::string>("   leading", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "leading");
}

TEST(StringTest, UnicodeString)
{
    auto result = scn::scan<std::string>("你好世界 next", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "你好世界");
}
