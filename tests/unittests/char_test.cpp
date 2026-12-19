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

#include <string>
#include <string_view>

namespace {

using namespace scn::test;

template <typename T, typename Source, typename Format>
testing::AssertionResult check_fails(const Source& input,
                                     const Format& format,
                                     scn::scan_error::code_t code)
{
    return check_that(scn::scan<T>(input, scn::runtime_format(format)),
                      FailedWith(code));
}

template <typename T, typename Source, typename Format>
testing::AssertionResult check_format_rejected(const Source& input,
                                               const Format& format)
{
    return check_fails<T>(input, format,
                          scn::scan_error::invalid_format_string);
}

template <typename T, typename Source, typename Format>
testing::AssertionResult check_invalid_value(const Source& input,
                                             const Format& format)
{
    return check_fails<T>(input, format,
                          scn::scan_error::invalid_scanned_value);
}

#if WCHAR_MAX > 0xffff
testing::AssertionResult check_wide_escaped_code_point(std::wstring_view input,
                                                       char32_t expected)
{
    auto result = scn::scan<char32_t>(input, L"{:?}");
    if (!result) {
        return testing::AssertionFailure()
               << "Scan failed: " << testing::PrintToString(result.error());
    }
    return check_that(result->value(), testing::Eq(expected));
}
#endif  // WCHAR_MAX > 0xffff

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
    EXPECT_TRUE(check_format_rejected<wchar_t>("abc", "{}"));
    EXPECT_TRUE(check_format_rejected<wchar_t>("abc", "{:}"));
    EXPECT_TRUE(check_format_rejected<wchar_t>("abc", "{:c}"));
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

    EXPECT_TRUE(check_format_rejected<wchar_wrapper>("a", "{}"));
    EXPECT_TRUE(check_format_rejected<wchar_wrapper>("a", "{:c}"));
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
    EXPECT_TRUE(check_format_rejected<char32_t>("a", "{:d}"));
    EXPECT_TRUE(check_format_rejected<char32_t>("a", "{:x}"));
    EXPECT_TRUE(check_format_rejected<char32_t>("a", "{:b}"));
    EXPECT_TRUE(check_format_rejected<char32_t>("a", "{:s}"));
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
    // bad continuation
    EXPECT_TRUE(check_invalid_value<char32_t>("\xc3\x28", "{}"));
    // truncated at the end of input
    EXPECT_TRUE(check_invalid_value<char32_t>("\xe4\xb8", "{}"));
    // overlong NUL
    EXPECT_TRUE(check_invalid_value<char32_t>("\xc0\x80", "{}"));
    // surrogate U+D800
    EXPECT_TRUE(check_invalid_value<char32_t>("\xed\xa0\x80", "{}"));
    // U+110000
    EXPECT_TRUE(check_invalid_value<char32_t>("\xf4\x90\x80\x80", "{}"));
}

TEST(CharTest, CodePointFromNarrowMultiByte)
{
    EXPECT_TRUE(check_value<char32_t>("\xc3\xa4", "{}", 0xe4, ""));
    EXPECT_TRUE(check_value<char32_t>("\xc3\xa4", "{:U}", 0xe4, ""));
    EXPECT_TRUE(check_value<char32_t>("\xe4\xb8\x96", "{}", 0x4e16, ""));
    EXPECT_TRUE(check_value<char32_t>("\xe4\xb8\x96", "{:U}", 0x4e16, ""));
    EXPECT_TRUE(check_value<char32_t>("\xf0\x9f\x98\x80", "{}", 0x1f600, ""));
    EXPECT_TRUE(check_value<char32_t>("\xf0\x9f\x98\x80", "{:U}", 0x1f600, ""));
}

TEST(CharTest, CodePointFromWideInvalid)
{
    EXPECT_TRUE(check_invalid_value<char32_t>(L"\xd800", L"{}"));
#if WCHAR_MAX > 0xffff
    EXPECT_TRUE(check_invalid_value<char32_t>(L"\x110000", L"{}"));
#endif
}

TEST(CharTest, WidthAndPrecisionRejectedWithoutIntegerPresentation)
{
    EXPECT_TRUE(check_format_rejected<char>("abcd", "{:3}"));
    EXPECT_TRUE(check_format_rejected<char>("abcd", "{:.3c}"));
    EXPECT_TRUE(check_format_rejected<char>("abcd", "{:3?}"));
}

TEST(CharTest, WidthAndPrecisionRejectedForCodePoint)
{
    EXPECT_TRUE(check_format_rejected<char32_t>("abcd", "{:3}"));
    EXPECT_TRUE(check_format_rejected<char32_t>("abcd", "{:.3U}"));
    EXPECT_TRUE(check_format_rejected<char32_t>("abcd", "{:3?}"));
    EXPECT_TRUE(check_format_rejected<char32_t>(L"abcd", L"{:3}"));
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

    EXPECT_TRUE(check_value<char>(R"('\t')", "{:?}", '\t', ""));
    EXPECT_TRUE(check_value<char>(R"('\'')", "{:?}", '\'', ""));
    EXPECT_TRUE(check_value<char>(R"('\\')", "{:?}", '\\', ""));
    EXPECT_TRUE(check_value<char>(R"('"')", "{:?}", '"', ""));
    EXPECT_TRUE(check_value<char>(R"('\u{41}')", "{:?}", 'A', ""));
    EXPECT_TRUE(check_value<char>(R"('\x{ff}')", "{:?}", '\xff', ""));
    EXPECT_TRUE(check_value<char>("'\t'", "{:?}", '\t', ""));
    EXPECT_TRUE(check_value<char>("'\r'", "{:?}", '\r', ""));
}

TEST(CharTest, EscapedPresentationSkipsLeadingWhitespace)
{
    auto result = scn::scan<char>(" \n 'a'", "{:?}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 'a');
}

TEST(CharTest, EscapedPresentationCharErrors)
{
    EXPECT_TRUE(check_invalid_value<char>("a", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("\"a\"", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("''", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("'ab'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("'\\'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("'\\x41'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("'\\u{d800}'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("'\\x{100}'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char>("'\n'", "{:?}"));
    // Does not fit one code unit
    EXPECT_TRUE(check_invalid_value<char>("'\\u{e4}'", "{:?}"));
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
    EXPECT_TRUE(check_invalid_value<wchar_t>(L"''", L"{:?}"));
    EXPECT_TRUE(check_invalid_value<wchar_t>(L"'ab'", L"{:?}"));
    EXPECT_TRUE(check_invalid_value<wchar_t>(L"\"a\"", L"{:?}"));
    EXPECT_TRUE(check_invalid_value<wchar_t>(L"'\n'", L"{:?}"));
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

    EXPECT_TRUE(check_value<char32_t>(R"('\n')", "{:?}", U'\n', ""));
    EXPECT_TRUE(check_value<char32_t>(R"('\'')", "{:?}", U'\'', ""));
    EXPECT_TRUE(check_value<char32_t>(R"('\u{e4}')", "{:?}", 0xe4, ""));
    EXPECT_TRUE(check_value<char32_t>(R"('\u{1f600}')", "{:?}", 0x1f600, ""));
    EXPECT_TRUE(
        check_value<char32_t>("'\xf0\x9f\x98\x80'", "{:?}", 0x1f600, ""));
}

TEST(CharTest, EscapedPresentationCodePointFromWide)
{
    auto result = scn::scan<char32_t>(L"'\u00e4'", L"{:?}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), char32_t{0xe4});
}

TEST(CharTest, EscapedPresentationCodePointHexEscapeFromWide)
{
#if WCHAR_MAX > 0xffff
    // A 32-bit wchar_t is UTF-32, like char32_t, so `\x{..}` isn't
    // transcoded
    EXPECT_TRUE(check_wide_escaped_code_point(LR"('\x{41}')", U'A'));
    EXPECT_TRUE(check_wide_escaped_code_point(LR"('\x{d800}')", 0xd800));
#else
    EXPECT_THAT(scn::scan<char32_t>(LR"('\x{41}')", L"{:?}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
#endif
}

TEST(CharTest, EscapedPresentationCodePointErrors)
{
    EXPECT_TRUE(check_invalid_value<char32_t>("a", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("''", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("'ab'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("'\\u{d800}'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("'\\u{110000}'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("'\\x{41}'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("'\xff'", "{:?}"));
    EXPECT_TRUE(check_invalid_value<char32_t>("'\n'", "{:?}"));
    EXPECT_THAT(scn::scan<char32_t>("", scn::runtime_format("{:?}")),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(CharTest, EscapedPresentationRejectsLocalized)
{
    EXPECT_THAT(scn::scan<char>("'a'", scn::runtime_format("{:L?}")),
                FailedWith(scn::scan_error::invalid_format_string));
}
}  // namespace
