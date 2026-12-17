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

// "{:...}" takes the single-field fast path when its specs are valid, and
// "{0:...}" never does, so the results must be the same
template <typename T, typename Source>
testing::AssertionResult check_same_as_indexed_field(
    const Source& source,
    std::initializer_list<std::string_view> specs)
{
    using CharT = typename Source::value_type;
    for (auto spec : specs) {
        const auto fast_format = make_single_field_format<CharT>("", spec);
        const auto general_format = make_single_field_format<CharT>("0", spec);
        auto fast = scn::scan<T>(
            source,
            scn::runtime_format(std::basic_string_view<CharT>(fast_format)));
        auto general = scn::scan<T>(
            source,
            scn::runtime_format(std::basic_string_view<CharT>(general_format)));
        if (auto result = check_same_result(fast, general); !result) {
            return result << "\n  Fast path vs. general path, spec: " << spec;
        }
    }
    return testing::AssertionSuccess();
}

// Without width and precision, the reader skips the width handling.
// A precision larger than the input goes through it, but must give the same
// results.
template <typename T, typename Source>
testing::AssertionResult check_same_as_with_large_precision(
    const Source& source,
    std::initializer_list<std::string_view> types)
{
    for (auto type : types) {
        const auto format = "{:" + std::string{type} + "}";
        const auto precision_format = "{:.1000" + std::string{type} + "}";
        auto plain = scn::scan<T>(source, scn::runtime_format(format));
        auto with_precision =
            scn::scan<T>(source, scn::runtime_format(precision_format));
        if (auto result = check_same_result(plain, with_precision); !result) {
            return result << "\n  Plain format vs. format with precision: "
                          << format;
        }
    }
    return testing::AssertionSuccess();
}

template <typename T>
testing::AssertionResult check_invalid_format(
    std::string_view source,
    std::initializer_list<std::string_view> formats)
{
    for (auto fmt : formats) {
        if (auto result =
                check_that(scn::scan<T>(source, scn::runtime_format(fmt)),
                           FailedWith(scn::scan_error::invalid_format_string));
            !result) {
            return result << "\n  Format: " << fmt;
        }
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
    const std::initializer_list<std::string_view> formats{
        "{:<}",          "{:>5}",   "{:^5}",     "{:*^5}",
        "{:x<3}",        "{:_>4c}", "{:<5s}",    "{:\xc3\xa4>4}",
        "{:\xc3\x28>4}", "{:{^}",   "{:\xe4\xb8"};
    EXPECT_TRUE(check_invalid_format<std::string>("abcd", formats));
    EXPECT_TRUE(check_invalid_format<int>("42", formats));
}

TEST(FormatStringTest, CharacterSetClassesAndEscapesRejected)
{
    const std::initializer_list<std::string_view> formats{
        "{:[:alpha:]}", "{:[[:alpha:]]}", "{:[a[:digit:]]}", "{:[^[:digit:]]}",
        "{:[\\d]}",     "{:[\\w]}",       "{:[a-\\d]}"};
    EXPECT_TRUE(check_invalid_format<std::string>("abc1", formats));
    EXPECT_TRUE(check_invalid_format<std::string_view>("abc1", formats));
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

TEST(FormatStringTest, SingleFieldWithSpecsSameAsIndexedField)
{
    const std::initializer_list<std::string_view> int_specs = {
        "",   "d",     "x",   "b",  "o",  "i", "u", "r7",   "L",
        "Lx", "*^5.3", ">4d", ".2", "<6", "c", "q", "[0-9]"};
    for (std::string_view source : {"  -123abc", "0x1F rest", ""}) {
        EXPECT_TRUE(check_same_as_indexed_field<int>(source, int_specs));
        EXPECT_TRUE(check_same_as_indexed_field<unsigned>(source, int_specs));
        EXPECT_TRUE(check_same_as_indexed_field<int>(
            make_non_contiguous(source), int_specs));
    }

    const std::initializer_list<std::string_view> double_specs = {
        "", "f", "e", "a", "L", "*<8.3f", ".3", "x"};
    for (std::string_view source : {"3.25e2 x", "abc"}) {
        EXPECT_TRUE(check_same_as_indexed_field<double>(source, double_specs));
        EXPECT_TRUE(check_same_as_indexed_field<double>(
            make_non_contiguous(source), double_specs));
    }

    const std::initializer_list<std::string_view> string_specs = {
        "", "s", "c", ".3", "*^7", "[a-c]", "[^ ]", "/[a-z]+/", ".0", "d"};
    for (std::string_view source : {"abcd efg", "  xyz", ""}) {
        EXPECT_TRUE(
            check_same_as_indexed_field<std::string>(source, string_specs));
        EXPECT_TRUE(check_same_as_indexed_field<std::string>(
            make_non_contiguous(source), string_specs));
    }

    for (std::string_view source : {"true", "1", "yes"}) {
        EXPECT_TRUE(check_same_as_indexed_field<bool>(
            source, {"", "s", "i", "L", "d", "c"}));
    }
}

TEST(FormatStringTest, SpecsWithoutWidthSameAsWithLargePrecision)
{
    for (std::string_view source : {"  -123abc", "0x1F rest", "", "z"}) {
        EXPECT_TRUE(check_same_as_with_large_precision<int>(
            source, {"d", "x", "b", "o", "i", "u", "r7", "L"}));
        EXPECT_TRUE(check_same_as_with_large_precision<int>(
            make_non_contiguous(source), {"d", "x", "i", "L"}));
    }
    for (std::string_view source : {"3.25e2 x", "0x1.8p1", "inf", " -0.5"}) {
        EXPECT_TRUE(check_same_as_with_large_precision<double>(
            source, {"f", "e", "g", "a", "L"}));
        EXPECT_TRUE(check_same_as_with_large_precision<double>(
            make_non_contiguous(source), {"f", "a"}));
    }
    for (std::string_view source : {"true", "1", "false x", "  0"}) {
        EXPECT_TRUE(check_same_as_with_large_precision<bool>(source, {"i"}));
    }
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
    EXPECT_TRUE(check_invalid_format<int>(
        "42000",
        {// Zero width
         "{:0}", "{:0d}", "{:0.5}", "{:00}",
         // Leading zero
         "{:05}", "{:005}", "{:.05}", "{:5.05}", "{:05.5}", "{:.00}",
         // Precision without digits
         "{:.}", "{:5.}", "{:.d}", "{:.L}", "{:5.L}",
         // Too large
         "{:99999999999999999999}", "{:.99999999999999999999}"}));
    EXPECT_TRUE(check_invalid_format<std::string>(
        "abcd", {"{:.0}", "{:.0c}", "{:5.0}"}));
    EXPECT_TRUE(check_invalid_format<double>("1.5", {"{:.0f}"}));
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
