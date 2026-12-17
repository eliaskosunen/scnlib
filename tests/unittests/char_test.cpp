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

#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace scn::test;

TEST(CharTest, FirstCharacter)
{
    auto narrow = scn::scan<char>("abc", "{}");
    ASSERT_THAT(narrow, Succeeded());
    EXPECT_EQ(narrow->value(), 'a');

    auto character = scn::scan<char>("a", "{:c}");
    ASSERT_THAT(character, Succeeded());
    EXPECT_EQ(character->value(), 'a');
    EXPECT_THAT(character->range(), IsEmptyRange());

    auto wide = scn::scan<wchar_t>(L"abc", L"{}");
    ASSERT_THAT(wide, Succeeded());
    EXPECT_EQ(wide->value(), L'a');
}

TEST(CharTest, WcharFromNarrowRejected)
{
    for (auto fmt : {"{}", "{:}", "{:c}"}) {
        EXPECT_THAT(scn::scan<wchar_t>("abc", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
    EXPECT_THAT(scn::scan<wchar_t>(make_non_contiguous("ab"),
                                   scn::runtime_format("{}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT((scn::scan<int, wchar_t>("1", scn::runtime_format("{}{}"))),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT((scn::scan<int, wchar_t>("1", scn::runtime_format("{} {}"))),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CharTest, WcharFromNarrowWithIntegerPresentation)
{
    auto result = scn::scan<wchar_t>("42", "{:d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), static_cast<wchar_t>(42));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(CharTest, WcharFromWideWithIntegerPresentation)
{
    auto result = scn::scan<wchar_t>(L"  42", L"{:d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), static_cast<wchar_t>(42));
}

TEST(CharTest, WcharFromWideWithCharacterPresentation)
{
    auto result = scn::scan<wchar_t>(L"a", L"{:c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), L'a');
}

struct wchar_wrapper {
    wchar_t value{};
};
}  // namespace

template <>
struct scn::scanner<wchar_wrapper, char> : scn::scanner<wchar_t, char> {
    template <typename Context>
    auto scan(wchar_wrapper& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return scn::scanner<wchar_t, char>::scan(val.value, ctx);
    }
};

namespace {
TEST(CharTest, WcharScannerSubclassFromNarrowWithIntegerPresentation)
{
    auto result = scn::scan<wchar_wrapper>("42", scn::runtime_format("{:d}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().value, static_cast<wchar_t>(42));

    for (auto fmt : {"{}", "{:c}"}) {
        EXPECT_THAT(scn::scan<wchar_wrapper>("a", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}
TEST(CharTest, CharWithWhitespace)
{
    auto result = scn::scan<char, char>("a b", "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [a, b] = result->values();
    EXPECT_EQ(a, 'a');
    EXPECT_EQ(b, 'b');
}

TEST(CharTest, SpecialChars)
{
    auto result = scn::scan<char>("\n", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), '\n');

    result = scn::scan<char>("\t", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), '\t');
}

TEST(CharTest, EmptyInputChar)
{
    auto result = scn::scan<char>("", "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, CharAfterInt)
{
    auto result = scn::scan<int, char>("42a", "{}{}");
    ASSERT_THAT(result, Succeeded());
    auto [num, ch] = result->values();
    EXPECT_EQ(num, 42);
    EXPECT_EQ(ch, 'a');
}

TEST(CharTest, CodePointEmptyInput)
{
    EXPECT_THAT(scn::scan<char32_t>("", scn::runtime_format("{:U}")),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, UnicodePresentationCodePointFromWide)
{
    auto result = scn::scan<char32_t>(L"a", L"{:U}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), char32_t{'a'});
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(CharTest, CodePointRejectsCharacterPresentation)
{
    EXPECT_THAT(scn::scan<char32_t>("a", scn::runtime_format("{:c}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CharTest, UnicodePresentationRejectedForOtherTypes)
{
    EXPECT_THAT(scn::scan<char>("a", scn::runtime_format("{:U}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(scn::scan<int>("1", scn::runtime_format("{:U}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CharTest, CodePointRejectsIntegerPresentation)
{
    constexpr std::array<const char*, 4> formats{"{:d}", "{:x}", "{:b}",
                                                 "{:s}"};
    for (auto fmt : formats) {
        EXPECT_THAT(scn::scan<char32_t>("a", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}

TEST(CharTest, CharRejectsArbitraryBasePresentation)
{
    EXPECT_THAT(scn::scan<char>("1", scn::runtime_format("{:r16}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CharTest, CharIntegerPresentationUsesSignednessOfChar)
{
    auto result = scn::scan<char>("200", "{:d}");
    EXPECT_EQ(static_cast<bool>(result), !std::is_signed_v<char>);
}

TEST(CharTest, WcharIntegerPresentationUsesSignednessOfWchar)
{
    // Doesn't fit in a signed 16-bit integer
    auto result = scn::scan<wchar_t>("40000", "{:d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), static_cast<wchar_t>(40000));

    result = scn::scan<wchar_t>("-1", "{:d}");
    EXPECT_EQ(static_cast<bool>(result), std::is_signed_v<wchar_t>);
}

TEST(CharTest, CodePointFromNarrowInvalidUtf8)
{
    constexpr std::array<std::string_view, 5> inputs{
        "\xc3\x28",          // bad continuation
        "\xe4\xb8",          // truncated at the end of input
        "\xc0\x80",          // overlong NUL
        "\xed\xa0\x80",      // surrogate U+D800
        "\xf4\x90\x80\x80",  // U+110000
    };
    for (std::string_view input : inputs) {
        EXPECT_THAT(scn::scan<char32_t>(input, "{}"),
                    FailedWith(scn::scan_error::invalid_scanned_value));
    }
}

TEST(CharTest, CodePointFromNarrowMultiByte)
{
    const std::pair<std::string_view, char32_t> cases[] = {
        {"\xc3\xa4", 0xe4},
        {"\xe4\xb8\x96", 0x4e16},
        {"\xf0\x9f\x98\x80", 0x1f600}};
    constexpr std::array<const char*, 2> formats{"{}", "{:U}"};
    for (const auto& [input, expected] : cases) {
        for (auto fmt : formats) {
            auto result = scn::scan<char32_t>(input, scn::runtime_format(fmt));
            ASSERT_THAT(result, Succeeded()) << fmt;
            EXPECT_EQ(result->value(), expected) << fmt;
            EXPECT_EQ(result->begin(), input.end()) << fmt;
        }
    }
}

TEST(CharTest, CodePointFromWideInvalid)
{
    // Converted from a variable, because truncating a constant to a 16-bit
    // wchar_t is a warning on MSVC
    constexpr std::array<char32_t, 2> code_points{0xd800, 0x110000};
    for (char32_t cp : code_points) {
        if (sizeof(wchar_t) == 2 && cp > 0xffff) {
            continue;
        }
        const auto unit = static_cast<wchar_t>(cp);
        EXPECT_THAT(scn::scan<char32_t>(std::wstring{unit}, L"{}"),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << static_cast<std::uint32_t>(cp);
    }
}

TEST(CharTest, WidthAndPrecisionRejectedWithoutIntegerPresentation)
{
    for (auto fmt : {"{:3}", "{:.3c}", "{:3?}"}) {
        EXPECT_THAT(scn::scan<char>("abcd", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}

TEST(CharTest, WidthAndPrecisionRejectedForCodePoint)
{
    for (auto fmt : {"{:3}", "{:.3U}", "{:3?}"}) {
        EXPECT_THAT(scn::scan<char32_t>("abcd", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
    EXPECT_THAT(scn::scan<char32_t>(L"abcd", scn::runtime_format(L"{:3}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CharTest, WidthWithIntegerPresentationAllowed)
{
    auto result = scn::scan<char>("42", scn::runtime_format("{:2d}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 42);
}

TEST(CharTest, IntegerPresentationSkipsLeadingWhitespace)
{
    auto decimal = scn::scan<char>(" 42", "{:d}");
    ASSERT_THAT(decimal, Succeeded());
    EXPECT_EQ(decimal->value(), 42);

    auto hex = scn::scan<char>(" \t2a", "{:x}");
    ASSERT_THAT(hex, Succeeded());
    EXPECT_EQ(hex->value(), 0x2a);

    const auto source = make_non_contiguous(" 2az");
    auto non_contiguous = scn::scan<char>(source, "{:x}");
    ASSERT_THAT(non_contiguous, Succeeded());
    EXPECT_EQ(non_contiguous->value(), 0x2a);
    EXPECT_EQ(*non_contiguous->begin(), 'z');
}

TEST(CharTest, IntegerPresentationOnWhitespaceOnlyIsEndOfInput)
{
    EXPECT_THAT(scn::scan<char>("  ", "{:d}"),
                FailedWith(scn::scan_error::end_of_input));
    EXPECT_THAT(scn::scan<char>(make_non_contiguous(" \n"), "{:x}"),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, CharacterPresentationKeepsLeadingWhitespace)
{
    auto result = scn::scan<char>(" a", "{:c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), ' ');
    EXPECT_STREQ(result->begin(), "a");
}

TEST(CharTest, EscapedPresentationChar)
{
    auto plain = scn::scan<char>("'a' rest", "{:?}");
    ASSERT_THAT(plain, Succeeded());
    EXPECT_EQ(plain->value(), 'a');
    EXPECT_STREQ(plain->begin(), " rest");

    constexpr std::array<std::pair<std::string_view, char>, 8> cases{{
        {R"('\t')", '\t'},
        {R"('\'')", '\''},
        {R"('\\')", '\\'},
        {R"('"')", '"'},
        {R"('\u{41}')", 'A'},
        {R"('\x{ff}')", '\xff'},
        {"'\t'", '\t'},
        {"'\r'", '\r'},
    }};
    for (const auto& [input, expected] : cases) {
        auto result = scn::scan<char>(input, "{:?}");
        ASSERT_THAT(result, Succeeded()) << input;
        EXPECT_EQ(result->value(), expected) << input;
        EXPECT_THAT(result->range(), IsEmptyRange()) << input;
    }

    auto source = make_non_contiguous(R"('\u{41}')");
    auto non_contiguous = scn::scan<char>(source, "{:?}");
    ASSERT_THAT(non_contiguous, Succeeded());
    EXPECT_EQ(non_contiguous->value(), 'A');
}

TEST(CharTest, EscapedPresentationSkipsLeadingWhitespace)
{
    auto result = scn::scan<char>(" \n 'a'", "{:?}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 'a');
}

TEST(CharTest, EscapedPresentationCharErrors)
{
    for (std::string_view input :
         {"a", "\"a\"", "''", "'ab'", "'\\'", "'\\x41'", "'\\u{d800}'",
          "'\\x{100}'", "'\n'",
          // Does not fit one code unit
          "'\\u{e4}'"}) {
        EXPECT_THAT(scn::scan<char>(input, scn::runtime_format("{:?}")),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << input;
    }
    EXPECT_THAT(scn::scan<char>("", scn::runtime_format("{:?}")),
                FailedWith(scn::scan_error::end_of_input));
    EXPECT_THAT(scn::scan<char>("  ", scn::runtime_format("{:?}")),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, EscapedPresentationWideChar)
{
    auto plain = scn::scan<wchar_t>(L"'a' rest", L"{:?}");
    ASSERT_THAT(plain, Succeeded());
    EXPECT_EQ(plain->value(), L'a');
    EXPECT_STREQ(plain->begin(), L" rest");

    auto escaped = scn::scan<wchar_t>(L"'\\u{e4}'", L"{:?}");
    ASSERT_THAT(escaped, Succeeded());
    EXPECT_EQ(escaped->value(), L'\u00e4');

    auto raw = scn::scan<wchar_t>(L"'\u4e16'", L"{:?}");
    ASSERT_THAT(raw, Succeeded());
    EXPECT_EQ(raw->value(), L'\u4e16');

    auto hex = scn::scan<wchar_t>(L"'\\x{ffff}'", L"{:?}");
    ASSERT_THAT(hex, Succeeded());
    EXPECT_EQ(hex->value(), static_cast<wchar_t>(0xffff));

    auto newline = scn::scan<wchar_t>(L"'\\n'", L"{:?}");
    ASSERT_THAT(newline, Succeeded());
    EXPECT_EQ(newline->value(), L'\n');
}

TEST(CharTest, EscapedPresentationWideCharErrors)
{
    for (std::wstring_view input : {L"''", L"'ab'", L"\"a\"", L"'\n'"}) {
        EXPECT_THAT(scn::scan<wchar_t>(input, scn::runtime_format(L"{:?}")),
                    FailedWith(scn::scan_error::invalid_scanned_value));
    }
    EXPECT_THAT(scn::scan<wchar_t>(L"", scn::runtime_format(L"{:?}")),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, EscapedPresentationWideCharFromNarrowSourceRejected)
{
    EXPECT_THAT(scn::scan<wchar_t>("'a'", scn::runtime_format("{:?}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CharTest, EscapedPresentationCodePoint)
{
    auto plain = scn::scan<char32_t>("'a' rest", "{:?}");
    ASSERT_THAT(plain, Succeeded());
    EXPECT_EQ(plain->value(), U'a');
    EXPECT_STREQ(plain->begin(), " rest");

    constexpr std::array<std::pair<std::string_view, char32_t>, 5> cases{{
        {R"('\n')", U'\n'},
        {R"('\'')", U'\''},
        {R"('\u{e4}')", 0xe4},
        {R"('\u{1f600}')", 0x1f600},
        {"'\xf0\x9f\x98\x80'", 0x1f600},
    }};
    for (const auto& [input, expected] : cases) {
        auto result = scn::scan<char32_t>(input, "{:?}");
        ASSERT_THAT(result, Succeeded()) << input;
        EXPECT_EQ(result->value(), expected) << input;
    }
}

TEST(CharTest, EscapedPresentationCodePointFromWide)
{
    auto result = scn::scan<char32_t>(L"'\u00e4'", L"{:?}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), char32_t{0xe4});
}

TEST(CharTest, EscapedPresentationCodePointHexEscapeFromWide)
{
    if constexpr (sizeof(wchar_t) == 4) {
        // A 32-bit wchar_t is UTF-32, like char32_t, so `\x{..}` isn't
        // transcoded
        const std::array<std::pair<std::wstring_view, char32_t>, 2> cases{{
            {LR"('\x{41}')", U'A'},
            {LR"('\x{d800}')", 0xd800},
        }};
        for (const auto& [input, expected] : cases) {
            auto result = scn::scan<char32_t>(input, L"{:?}");
            ASSERT_THAT(result, Succeeded());
            EXPECT_EQ(result->value(), expected);
        }
    }
    else {
        EXPECT_THAT(scn::scan<char32_t>(LR"('\x{41}')", L"{:?}"),
                    FailedWith(scn::scan_error::invalid_scanned_value));
    }
}

TEST(CharTest, EscapedPresentationCodePointErrors)
{
    for (std::string_view input :
         {"a", "''", "'ab'", "'\\u{d800}'", "'\\u{110000}'", "'\\x{41}'",
          "'\xff'", "'\n'"}) {
        EXPECT_THAT(scn::scan<char32_t>(input, scn::runtime_format("{:?}")),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << input;
    }
    EXPECT_THAT(scn::scan<char32_t>("", scn::runtime_format("{:?}")),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, EscapedPresentationRejectsLocalized)
{
    EXPECT_THAT(scn::scan<char>("'a'", scn::runtime_format("{:L?}")),
                FailedWith(scn::scan_error::invalid_format_string));
}
}  // namespace
