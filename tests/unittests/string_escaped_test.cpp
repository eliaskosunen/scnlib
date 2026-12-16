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

#include <scn/istream.h>
#include <scn/scan.h>
#include <scn/xchar.h>

#include <algorithm>
#include <sstream>

#if defined(__cpp_lib_format_ranges)
#include <format>
#endif

namespace {

using namespace scn::test;

template <typename T, typename = void>
struct has_set_debug_format : std::false_type {};
template <typename T>
struct has_set_debug_format<
    T,
    std::void_t<
        decltype(std::declval<scn::scanner<T, char>&>().set_debug_format())>>
    : std::true_type {};

template <typename CharT>
struct debug_string {
    std::basic_string<CharT> value;
};
}  // namespace

template <>
struct scn::scanner<debug_string<char>, char>
    : scn::scanner<std::string, char> {
    constexpr scanner()
    {
        set_debug_format();
    }

    template <typename Context>
    auto scan(debug_string<char>& val, Context& ctx) const
    {
        return scn::scanner<std::string, char>::scan(val.value, ctx);
    }
};

namespace {
testing::AssertionResult check_escaped_error(std::string_view input,
                                             scn::scan_error::code_t expected)
{
    if (auto result = check_error<std::string>(input, "{:?}", expected);
        !result) {
        return result;
    }

    if (auto result = check_that(scn::scan<std::wstring>(input, "{:?}"),
                                 FailedWith(expected));
        !result) {
        return result << "\n  Input: " << input << ", wide source";
    }

    // Widening non-ASCII bytes one by one gives other characters
    if (std::all_of(input.begin(), input.end(), [](char ch) {
            return static_cast<unsigned char>(ch) < 128;
        })) {
        const auto wide = widen<wchar_t>(input);
        if (auto result = check_that(scn::scan<std::wstring>(wide, L"{:?}"),
                                     FailedWith(expected));
            !result) {
            return result << "\n  Input: " << input << ", widened source";
        }
    }
    return testing::AssertionSuccess();
}

TEST(StringTest, EscapedPresentationPlain)
{
    EXPECT_TRUE(check_value<std::string>("\"abc def\"", "{:?}", "abc def", ""));
    EXPECT_TRUE(check_value<std::string>("\"\"", "{:?}", "", ""));
    EXPECT_TRUE(check_value<std::string>(
        "\"a\xc3\xa4\xe4\xb8\x96\xf0\x9f\x98\x80\"", "{:?}",
        "a\xc3\xa4\xe4\xb8\x96\xf0\x9f\x98\x80", ""));
}

// MSVC before 19.50 misreads some raw string literals in macro arguments, so
// those literals are written with escapes in this file.
TEST(StringTest, EscapedPresentationEscapes)
{
    EXPECT_TRUE(check_value<std::string>("\"\\t\\n\\r\\\"\\'\\\\\"", "{:?}",
                                         "\t\n\r\"'\\", ""));
    EXPECT_TRUE(check_value<std::string>(R"("a\nb")", "{:?}", "a\nb", ""));
}

TEST(StringTest, EscapedPresentationQuotesInEitherKind)
{
    EXPECT_TRUE(check_value<std::string>(R"("it's")", "{:?}", "it's", ""));
    EXPECT_TRUE(check_value<std::string>(R"("it\'s")", "{:?}", "it's", ""));
    EXPECT_TRUE(check_value<std::string>("\"say \\\"hi\\\"\"", "{:?}",
                                         "say \"hi\"", ""));
}

TEST(StringTest, EscapedPresentationUnicodeEscape)
{
    EXPECT_TRUE(check_value<std::string>(R"("\u{41}")", "{:?}", "A", ""));
    EXPECT_TRUE(
        check_value<std::string>(R"("\u{e4}")", "{:?}", "\xc3\xa4", ""));
    EXPECT_TRUE(
        check_value<std::string>(R"("\u{4E16}")", "{:?}", "\xe4\xb8\x96", ""));
    EXPECT_TRUE(check_value<std::string>(R"("\u{1f600}")", "{:?}",
                                         "\xf0\x9f\x98\x80", ""));
    EXPECT_TRUE(check_value<std::string>(R"("\u{10ffff}")", "{:?}",
                                         "\xf4\x8f\xbf\xbf", ""));
    EXPECT_TRUE(
        check_value<std::string>(R"("\u{0000000041}")", "{:?}", "A", ""));
    EXPECT_TRUE(check_value<std::string>(R"("\u{0}")", "{:?}",
                                         std::string(1, '\0'), ""));
}

TEST(StringTest, EscapedPresentationHexEscape)
{
    EXPECT_TRUE(check_value<std::string>("\"\\x{41}\"", "{:?}", "A", ""));
    EXPECT_TRUE(
        check_value<std::string>("\"\\x{ff}\\x{c3}\"", "{:?}", "\xff\xc3", ""));
    EXPECT_TRUE(check_value<std::string>("\"\\x{FF}\"", "{:?}", "\xff", ""));
}

TEST(StringTest, EscapedPresentationRawControlCharacters)
{
    EXPECT_TRUE(
        check_value<std::string>("\"a\tb\rc\x01\"", "{:?}", "a\tb\rc\x01", ""));
}

TEST(StringTest, EscapedPresentationWhitespaceAndTrailingData)
{
    EXPECT_TRUE(check_value<std::string>(" \t\n\"abc\"", "{:?}", "abc", ""));
    EXPECT_TRUE(check_value<std::string>("\"abc\" def", "{:?}", "abc", " def"));
    EXPECT_TRUE(
        check_value<std::string>("\"abc\"\"def\"", "{:?}", "abc", "\"def\""));
}

TEST(StringTest, EscapedPresentationEmptySource)
{
    EXPECT_TRUE(check_escaped_error("", scn::scan_error::end_of_input));
    EXPECT_TRUE(check_escaped_error(" \n", scn::scan_error::end_of_input));
}

TEST(StringTest, EscapedPresentationMissingOpeningQuote)
{
    for (std::string_view input : {"abc\"", "'abc'"}) {
        EXPECT_TRUE(
            check_escaped_error(input, scn::scan_error::invalid_scanned_value))
            << input;
    }
}

TEST(StringTest, EscapedPresentationUnterminated)
{
    EXPECT_TRUE(
        check_escaped_error("\"", scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(
        check_escaped_error("\"abc", scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(
        check_escaped_error("\"abc\\", scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_escaped_error("\"abc\\\"",
                                    scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_escaped_error("\"\\u{41",
                                    scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(
        check_escaped_error("\"\\u", scn::scan_error::invalid_scanned_value));
}

TEST(StringTest, EscapedPresentationRawNewline)
{
    EXPECT_TRUE(check_escaped_error("\"abc\ndef\"",
                                    scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(
        check_escaped_error("\"abc\n", scn::scan_error::invalid_scanned_value));
}

TEST(StringTest, EscapedPresentationInvalidEscape)
{
    for (std::string_view input : {R"("\a")",
                                   R"("\b")",
                                   R"("\f")",
                                   R"("\v")",
                                   R"("\?")",
                                   R"("\e")",
                                   R"("\0")",
                                   R"("\101")",
                                   R"("\o{101}")",
                                   R"("\x41")",
                                   R"("\u0041")",
                                   R"("\U00000041")",
                                   R"("\N{LATIN CAPITAL LETTER A}")",
                                   R"("\q")",
                                   R"("\ ")",
                                   R"("\x")",
                                   R"("\u{}")",
                                   R"("\x{}")",
                                   R"("\u{4g}")",
                                   R"("\u{ 41}")",
                                   R"("\u{-1}")",
                                   R"("\u{+1}")",
                                   R"("\u{0x41}")"}) {
        EXPECT_TRUE(
            check_escaped_error(input, scn::scan_error::invalid_scanned_value))
            << input;
    }
}

TEST(StringTest, EscapedPresentationOutOfRangeEscape)
{
    for (std::string_view input :
         {R"("\u{110000}")", R"("\u{ffffffff}")", R"("\u{100000000}")",
          R"("\u{d800}")", R"("\u{dfff}")", R"("\u{DC00}")",
          R"("\x{100000000}")", R"("\x{ffffffffffffffffffff}")",
          R"("\u{fffffffffffffffffffffffffffff}")"}) {
        EXPECT_TRUE(
            check_escaped_error(input, scn::scan_error::invalid_scanned_value))
            << input;
    }
}

TEST(StringTest, EscapedPresentationRawInvalidEncoding)
{
    EXPECT_TRUE(check_escaped_error("\"a\xff\"",
                                    scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_escaped_error("\"a\xc3\"",
                                    scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_escaped_error("\"a\xed\xa0\x80\"",
                                    scn::scan_error::invalid_scanned_value));
}

TYPED_TEST(StringSourceTest, EscapedPresentationTranscodes)
{
    EXPECT_TRUE(
        this->check_scan(text{"\"a\\n\xc3\xa4\xe4\xb8\x96\\u{e4}\\u{1f600}\" x",
                              L"\"a\\n\u00e4\u4e16\\u{e4}\\u{1f600}\" x"},
                         "{:?}",
                         text{"a\n\xc3\xa4\xe4\xb8\x96\xc3\xa4\xf0\x9f\x98\x80",
                              L"a\n\u00e4\u4e16\u00e4\U0001F600"},
                         " x"));
}

// A hex escape stands for a single code unit of the source's character type.
// It isn't transcoded, so it's rejected when the string has another character
// type, and values that don't fit in a narrow code unit are rejected too.
TEST(StringTest, EscapedPresentationHexEscapeNotTranscoded)
{
    EXPECT_THAT(scn::scan<std::string>(L"\"\\x{41}\"", L"{:?}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<std::wstring>("\"a\\x{ff}\"", "{:?}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_error<std::string>(
        "\"\\x{100}\"", "{:?}", scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(check_error<std::string>(
        "\"\\x{ffffffff}\"", "{:?}", scn::scan_error::invalid_scanned_value));
}

TEST(StringTest, EscapedPresentationRejectsWidthAndPrecision)
{
    for (auto fmt : {"{:5?}", "{:.5?}", "{:2.5?}"}) {
        EXPECT_THAT(scn::scan<std::string>("\"abc\"", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}

#if !SCN_DISABLE_IOSTREAM
TEST(StringTest, EscapedPresentationFromIstream)
{
    std::istringstream stream{"\"a\\n\\u{e4}b\" rest"};
    auto result = scn::scan<std::string>(stream, "{:?}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(),
              "a\n\xc3\xa4"
              "b");
    std::string rest;
    std::getline(stream, rest);
    EXPECT_EQ(rest, " rest");

    std::istringstream unterminated{"\"abc"};
    EXPECT_THAT(scn::scan<std::string>(unterminated, "{:?}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
}
#endif  // !SCN_DISABLE_IOSTREAM

TEST(StringTest, EscapedPresentationWideSourceRawInvalidEncoding)
{
    std::wstring input = L"\"a";
    input.push_back(static_cast<wchar_t>(0xdc00));
    input += L"\"";
    EXPECT_THAT(scn::scan<std::string>(input, L"{:?}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
}

TEST(StringTest, EscapedPresentationHexEscapeWideCodeUnit)
{
    auto result = scn::scan<std::wstring>(L"\"\\x{ffff}\"", L"{:?}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), std::wstring(1, static_cast<wchar_t>(0xffff)));

    if constexpr (sizeof(wchar_t) == 2) {
        EXPECT_THAT(scn::scan<std::wstring>(L"\"\\x{10000}\"", L"{:?}"),
                    FailedWith(scn::scan_error::invalid_scanned_value));
    }
}

TEST(StringTest, EscapedPresentationRejectsLocalized)
{
    EXPECT_THAT(scn::scan<std::string>("\"abc\"", scn::runtime_format("{:L?}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(StringTest, EscapedPresentationInTuple)
{
    auto result = scn::scan<std::string, int, std::string>(
        "\"a b\" 42 \"c\\\"d\"", "{:?} {} {:?}");
    ASSERT_THAT(result, Succeeded());
    auto [first, number, second] = result->values();
    EXPECT_EQ(first, "a b");
    EXPECT_EQ(number, 42);
    EXPECT_EQ(second, "c\"d");
}

TEST(StringTest, SetDebugFormatOnlyForStringsAndCharacters)
{
    static_assert(has_set_debug_format<std::string>::value);
    static_assert(has_set_debug_format<char>::value);
    static_assert(has_set_debug_format<wchar_t>::value);
    static_assert(has_set_debug_format<char32_t>::value);
    static_assert(!has_set_debug_format<std::string_view>::value);
    static_assert(!has_set_debug_format<int>::value);
    static_assert(!has_set_debug_format<bool>::value);
    static_assert(!has_set_debug_format<double>::value);
}

TEST(StringTest, SetDebugFormatInDerivedScanner)
{
    auto result = scn::scan<debug_string<char>>("\"a b\"", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().value, "a b");

    auto spaced = scn::scan<debug_string<char>>("a b", "{}");
    EXPECT_THAT(spaced, FailedWith(scn::scan_error::invalid_scanned_value));
}

// The `?` presentation of `std::format` for strings and characters comes from
// P2286, so these tests need the library support for it.
#if defined(__cpp_lib_format_ranges)
// Returns whether `std::format` escapes a byte that isn't valid UTF-8 on its
// own. Without /utf-8, MSVC's `std::format` treats narrow strings as being in
// the ANSI code page, and writes such bytes unescaped.
bool std_format_escapes_invalid_utf8()
{
    return std::format("{:?}", '\xff') == "'\\x{ff}'";
}

testing::AssertionResult check_round_trip(const std::string& input)
{
    const auto formatted = std::format("{:?}", input);
    auto result = scn::scan<std::string>(formatted, "{:?}");
    if (!result) {
        return testing::AssertionFailure()
               << "Scan failed: " << testing::PrintToString(result.error())
               << "\n  Formatted: " << formatted;
    }
    if (auto check = check_that(result->value(), testing::Eq(input)); !check) {
        return check << "\n  Formatted: " << formatted;
    }
    if (auto check = check_that(result->range(), IsEmptyRange()); !check) {
        return check << "\n  Formatted: " << formatted;
    }

    auto source = make_non_contiguous(formatted);
    auto non_contiguous = scn::scan<std::string>(source, "{:?}");
    if (!non_contiguous) {
        return testing::AssertionFailure()
               << "Scan of non-contiguous source failed: "
               << testing::PrintToString(non_contiguous.error())
               << "\n  Formatted: " << formatted;
    }
    if (auto check = check_that(non_contiguous->value(), testing::Eq(input));
        !check) {
        return check << "\n  Formatted: " << formatted
                     << ", non-contiguous source";
    }
    return testing::AssertionSuccess();
}

TEST(StringTest, EscapedPresentationRoundTripsStdFormat)
{
    const std::string inputs[] = {
        "",
        "abc def",
        "tab\there\nnewline\rcarriage",
        "quote\"double'single\\backslash",
        "\"'\\",
        std::string("nul\0byte", 8),
        "\x01\x02\x1f\x7f",
        "a\xc3\xa4\xe4\xb8\x96\xf0\x9f\x98\x80",
        "\xc2\x85\xe2\x80\xa8",
        "}{}{ ?",
    };
    for (const auto& input : inputs) {
        EXPECT_TRUE(check_round_trip(input));
    }

    if (std_format_escapes_invalid_utf8()) {
        for (const auto& input :
             {"invalid\xff\xc3", "\xed\xa0\x80", "\xf4\x90\x80\x80"}) {
            EXPECT_TRUE(check_round_trip(input));
        }
    }
}

TEST(StringTest, EscapedPresentationRoundTripsStdFormatWide)
{
    const std::wstring inputs[] = {
        L"",
        L"abc def",
        L"tab\there\nnewline\rcarriage",
        L"quote\"double'single\\backslash",
        L"a\u00e4\u4e16\U0001F600",
        L"\x01\x1f\x7f",
    };
    for (const auto& input : inputs) {
        const auto formatted = std::format(L"{:?}", input);
        auto result = scn::scan<std::wstring>(formatted, L"{:?}");
        ASSERT_THAT(result, Succeeded());
        EXPECT_EQ(result->value(), input);
        EXPECT_THAT(result->range(), IsEmptyRange());
    }
}

TEST(StringTest, EscapedPresentationCharRoundTripsStdFormat)
{
    const int end = std_format_escapes_invalid_utf8() ? 256 : 128;
    for (int value = 0; value < end; ++value) {
        const auto ch = static_cast<char>(value);
        const auto formatted = std::format("{:?}", ch);
        auto result = scn::scan<char>(formatted, "{:?}");
        ASSERT_THAT(result, Succeeded()) << formatted;
        EXPECT_EQ(result->value(), ch) << formatted;
        EXPECT_THAT(result->range(), IsEmptyRange()) << formatted;
    }
    for (wchar_t ch : {L'a', L'\'', L'"', L'\\', L'\n', L'\t', L'\0', L'\u00e4',
                       L'\u4e16'}) {
        const auto formatted = std::format(L"{:?}", ch);
        auto result = scn::scan<wchar_t>(formatted, L"{:?}");
        ASSERT_THAT(result, Succeeded());
        EXPECT_EQ(result->value(), ch);
    }
}
#endif  // defined(__cpp_lib_format_ranges)
}  // namespace
