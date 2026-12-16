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

#include <scn/regex.h>
#include <scn/scan.h>
#include <scn/xchar.h>

#include <array>

namespace {

using namespace scn::test;

using namespace std::string_view_literals;

#if !SCN_DISABLE_REGEX

static_assert(scn::ranges::random_access_range<scn::regex_matches>);
#if SCN_STD >= SCN_STD_20
static_assert(
    scn::ranges::random_access_iterator<scn::regex_matches::iterator>);
static_assert(
    scn::ranges::random_access_iterator<scn::wregex_matches::iterator>);
#endif

template <typename Result, typename SourceChar>
struct result_and_source {
    using result_type = Result;
    using source_char = SourceChar;
};

template <typename T>
inline constexpr bool is_regex_matches = false;
template <typename CharT>
inline constexpr bool is_regex_matches<scn::basic_regex_matches<CharT>> = true;

// Runs each test for scanning into a string, a string view, or regex matches,
// from a narrow or wide source. Formats, inputs and expectations are written as
// ASCII strings, and widened to the character type under test.
template <typename Types>
class RegexTypedTest : public ::testing::Test {
public:
    using result_type = typename Types::result_type;
    using source_char = typename Types::source_char;
    using result_char_type =
        std::conditional_t<is_regex_matches<result_type>,
                           source_char,
                           typename result_type::value_type>;

    // `groups[0]` is the whole match. A string or string view result holds only
    // the whole match, so only `groups[0]` is compared with it.
    // Regex matches are compared with all of `groups`.
    static testing::AssertionResult check_scan(
        std::string_view input,
        std::string_view format,
        const std::vector<std::string_view>& groups,
        std::string_view rest = "")
    {
        const auto source = widen<source_char>(input);
        auto r = scn::scan<result_type>(
            source, scn::runtime_format(widen<source_char>(format)));
        if (!r) {
            return testing::AssertionFailure()
                   << "Scan failed: " << testing::PrintToString(r.error())
                   << "\n  Format: " << format;
        }
        if (auto result = check_that(collect(r->range()),
                                     testing::Eq(widen<source_char>(rest)));
            !result) {
            return result << "\n  Format: " << format;
        }
        if constexpr (is_regex_matches<result_type>) {
            const auto& matches = r->value();
            if (auto result =
                    check_that(matches.size(), testing::Eq(groups.size()));
                !result) {
                return result << "\n  Format: " << format;
            }
            for (std::size_t i = 0; i < groups.size(); ++i) {
                if (!matches[i]) {
                    return testing::AssertionFailure()
                           << "Group " << i
                           << " didn't match\n  Format: " << format;
                }
                if (auto result = check_that(
                        matches[i]->get(),
                        testing::Eq(widen<result_char_type>(groups[i])));
                    !result) {
                    return result << "\n  Group: " << i
                                  << ", format: " << format;
                }
            }
        }
        else {
            if (auto result =
                    check_that(r->value(),
                               testing::Eq(widen<result_char_type>(groups[0])));
                !result) {
                return result << "\n  Format: " << format;
            }
        }
        return testing::AssertionSuccess();
    }
};

#if SCN_REGEX_SUPPORTS_WIDE_STRINGS
using RegexTypes =
    ::testing::Types<result_and_source<std::string, char>,
                     result_and_source<std::string_view, char>,
                     result_and_source<scn::regex_matches, char>,
                     result_and_source<std::wstring, char>,
                     result_and_source<std::wstring, wchar_t>,
                     result_and_source<std::wstring_view, wchar_t>,
                     result_and_source<scn::wregex_matches, wchar_t>,
                     result_and_source<std::string, wchar_t>>;
#else   // SCN_REGEX_SUPPORTS_WIDE_STRINGS
using RegexTypes = ::testing::Types<result_and_source<std::string, char>,
                                    result_and_source<std::string_view, char>,
                                    result_and_source<scn::regex_matches, char>,
                                    result_and_source<std::wstring, char>>;
#endif  // SCN_REGEX_SUPPORTS_WIDE_STRINGS

TYPED_TEST_SUITE(RegexTypedTest, RegexTypes);

TEST(RegexTest, InvalidRegex)
{
    EXPECT_THAT(
        scn::scan<std::string>("foobar123", scn::runtime_format("{:/[a/}")),
        FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(scn::scan<scn::regex_matches>("foobar123",
                                              scn::runtime_format("{:/[a/}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TYPED_TEST(RegexTypedTest, Basic)
{
    EXPECT_TRUE(TestFixture::check_scan("foobar123", "{:/[a-zA-Z]+/}",
                                        {"foobar"}, "123"));
    EXPECT_TRUE(TestFixture::check_scan("foobar123", "{:/([a-zA-Z]+)/}",
                                        {"foobar", "foobar"}, "123"));
    EXPECT_TRUE(TestFixture::check_scan("foobar123", "{:/([a-zA-Z]+)([0-9]+)/}",
                                        {"foobar123", "foobar", "123"}));
}

TYPED_TEST(RegexTypedTest, NoCaseFlag)
{
    EXPECT_TRUE(TestFixture::check_scan("FooBar123", "{:/[a-z]+/i}", {"FooBar"},
                                        "123"));
    EXPECT_TRUE(TestFixture::check_scan("FooBar123", "{:/([a-z]+)/i}",
                                        {"FooBar", "FooBar"}, "123"));
    EXPECT_TRUE(TestFixture::check_scan("FooBar123", "{:/([a-z]+)([0-9]+)/in}",
                                        {"FooBar123"}));
}

TYPED_TEST(RegexTypedTest, Precision)
{
    EXPECT_TRUE(
        TestFixture::check_scan("abcdef", "{:.3/[a-z]+/}", {"abc"}, "def"));
    EXPECT_TRUE(TestFixture::check_scan("abcdef", "{:.3/([a-z]+)/}",
                                        {"abc", "abc"}, "def"));
    // The precision limits the input the regex sees, so `$` matches after the
    // third character, even though more text follows.
    EXPECT_TRUE(
        TestFixture::check_scan("abcdef", "{:.3/[a-z]+$/}", {"abc"}, "def"));
}

template <typename T>
testing::AssertionResult check_invalid_format(const char* format)
{
    return check_that(scn::scan<T>("foobar123", scn::runtime_format(format)),
                      FailedWith(scn::scan_error::invalid_format_string))
           << "\n  Format: " << format;
}

TEST(RegexTest, InvalidSpecs)
{
    EXPECT_TRUE(check_invalid_format<scn::regex_matches>("{:.0/a+/}"));
    EXPECT_TRUE(check_invalid_format<scn::regex_matches>("{:0/a+/}"));
    EXPECT_TRUE(check_invalid_format<scn::regex_matches>("{:L/a+/}"));
}

TEST(RegexTest, MatchesIteratorArithmetic)
{
    auto r =
        scn::scan<scn::regex_matches>("foobar123", "{:/([a-zA-Z]+)([0-9]+)/}");
    ASSERT_THAT(r, Succeeded());
    const auto& matches = r->value();

    const auto first = matches.begin();
    const auto last = matches.end();
    EXPECT_EQ(last - first, 3);
    EXPECT_EQ(first - last, -3);
    EXPECT_TRUE(first < last);
    EXPECT_TRUE(first <= last);
    EXPECT_TRUE(last > first);
    EXPECT_TRUE(last >= first);
    EXPECT_FALSE(first > last);
    EXPECT_TRUE(first <= first);
    EXPECT_TRUE(first >= first);

    EXPECT_EQ(first + 3, last);
    EXPECT_EQ(3 + first, last);
    EXPECT_EQ(last - 3, first);
    EXPECT_EQ((first + 2) - first, 2);

    EXPECT_EQ(first[1]->get(), "foobar");
    EXPECT_EQ(first[2]->get(), "123");
    EXPECT_EQ((last - 1)[0]->get(), "123");
}

scn::regex_matches scan_matches(std::string_view source,
                                std::string_view format)
{
    auto r = scn::scan<scn::regex_matches>(source, scn::runtime_format(format));
    EXPECT_TRUE(r.has_value());
    return r ? r->value() : scn::regex_matches{};
}

TEST(RegexTest, MatchesFrontBackStr)
{
    auto m = scan_matches("foobar123", "{:/([a-z]+)([0-9]+)/}");
    ASSERT_EQ(m.size(), 3);
    ASSERT_TRUE(m.front());
    EXPECT_EQ(m.front()->get(), "foobar123");
    ASSERT_TRUE(m.back());
    EXPECT_EQ(m.back()->get(), "123");
    EXPECT_EQ(m.str(), "foobar123");
    EXPECT_EQ(m.cend() - m.cbegin(), 3);
    EXPECT_EQ(m.cbegin(), m.begin());
    EXPECT_EQ(m.cend(), m.end());
    EXPECT_EQ((*m.cbegin())->get(), "foobar123");
}

TEST(RegexTest, MatchesBackUnmatched)
{
    auto m = scan_matches("b", "{:/(a)?b/}");
    ASSERT_EQ(m.size(), 2);
    EXPECT_FALSE(m.back());
    EXPECT_TRUE(m.front());
}

TEST(RegexTest, MatchesAtOutOfRange)
{
    auto m = scan_matches("ab1", "{:/([a-z]+)/}");
#if SCN_HAS_EXCEPTIONS
    EXPECT_THROW((void)m.at(2), std::out_of_range);
#endif
    EXPECT_TRUE(m.at(1));
}

TEST(RegexTest, MatchesSwap)
{
    auto a = scan_matches("ab1", "{:/([a-z]+)([0-9])/}");
    auto b = scan_matches("y", "{:/(y)/}");
    a.swap(b);
    EXPECT_EQ(a.size(), 2);
    EXPECT_EQ(a.str(), "y");
    EXPECT_EQ(a[1]->get(), "y");
    EXPECT_EQ(b.size(), 3);
    EXPECT_EQ(b[2]->get(), "1");

    using std::swap;
    swap(a, b);
    EXPECT_EQ(a.size(), 3);
    EXPECT_EQ(a[1]->get(), "ab");
    EXPECT_EQ(b[1]->get(), "y");
    static_assert(noexcept(swap(a, b)));
    static_assert(noexcept(a.swap(b)));
}

TEST(RegexTest, MatchesCopyAndMoveShortMatch)
{
    auto m = scan_matches("ab1", "{:/([a-z]+)([0-9])/}");
    auto copy = m;
    EXPECT_EQ(copy.str(), "ab1");
    EXPECT_EQ(copy[1]->get(), "ab");
    EXPECT_EQ(copy[2]->get(), "1");
    EXPECT_EQ(m[1]->get(), "ab");
    EXPECT_EQ(copy, m);

    auto moved = std::move(copy);
    EXPECT_EQ(moved.str(), "ab1");
    EXPECT_EQ(moved[1]->get(), "ab");
    EXPECT_EQ(moved[2]->get(), "1");

    scn::regex_matches assigned;
    assigned = moved;
    EXPECT_EQ(assigned[2]->get(), "1");
    EXPECT_EQ(assigned.str().data(), assigned[0]->get().data());
    EXPECT_NE(assigned.str().data(), m.str().data());
}

TEST(RegexTest, MatchesEquality)
{
    auto a = scan_matches("foobar123", "{:/([a-z]+)([0-9]+)/}");
    auto same = scan_matches("foobar123", "{:/([a-z]+)([0-9]+)/}");
    EXPECT_TRUE(a == same);
    EXPECT_FALSE(a != same);

    auto other_whole = scan_matches("foobaz123", "{:/([a-z]+)([0-9]+)/}");
    EXPECT_FALSE(a == other_whole);
    EXPECT_TRUE(a != other_whole);

    auto split = scan_matches("foobar123", "{:/([a-z]{3})([a-z0-9]+)/}");
    EXPECT_EQ(a.str(), split.str());
    EXPECT_NE(a, split);

    EXPECT_NE(a, scan_matches("foobar123", "{:/([a-z]+)([0-9]+)()/}"));
}

TEST(RegexTest, MatchesEqualityMatchedVsUnmatched)
{
    auto unmatched = scan_matches("b", "{:/(a)?b/}");
    auto matched = scan_matches("b", "{:/(b)?b?/}");
    EXPECT_EQ(unmatched.str(), matched.str());
    ASSERT_EQ(unmatched.size(), matched.size());
    EXPECT_FALSE(unmatched[1]);
    EXPECT_TRUE(matched[1]);
    EXPECT_NE(unmatched, matched);
    EXPECT_EQ(unmatched, scan_matches("b", "{:/(a)?b/}"));
}

#if SCN_REGEX_SUPPORTS_NAMED_CAPTURES
TEST(RegexTest, MatchesEqualityNames)
{
    auto named = scan_matches("foobar", "{:/(?<x>[a-z]+)/}");
    EXPECT_EQ(named, scan_matches("foobar", "{:/(?<x>[a-z]+)/}"));
    EXPECT_NE(named, scan_matches("foobar", "{:/(?<y>[a-z]+)/}"));
    EXPECT_NE(named, scan_matches("foobar", "{:/([a-z]+)/}"));
}
#endif

#if SCN_REGEX_SUPPORTS_NAMED_CAPTURES
TEST(RegexTest, NamedString)
{
    auto r = scn::scan<std::string>("foobar123",
                                    "{:/(?<prefix>[a-zA-Z]+)([0-9]+)/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), IsEmptyRange());
    EXPECT_EQ(r->value(), "foobar123");
}

TEST(RegexTest, NamedMatches)
{
    auto r = scn::scan<scn::regex_matches>("foobar123",
                                           "{:/(?<prefix>[a-zA-Z]+)([0-9]+)/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), IsEmptyRange());

    ASSERT_TRUE(r->value()[0]);
    EXPECT_EQ(r->value()[0]->get(), "foobar123");
    EXPECT_FALSE(r->value()[0]->name());

    ASSERT_TRUE(r->value()[1]);
    EXPECT_EQ(r->value()[1]->get(), "foobar");
    ASSERT_TRUE(r->value()[1]->name());
    EXPECT_EQ(*r->value()[1]->name(), "prefix");

    ASSERT_TRUE(r->value()[2]);
    EXPECT_EQ(r->value()[2]->get(), "123");
    EXPECT_FALSE(r->value()[2]->name());
}
#endif  // SCN_REGEX_SUPPORTS_NAMED_CAPTURES

TEST(RegexTest, AlphaCharacterClassWithNonAscii)
{
#if SCN_REGEX_BOOST_USE_ICU
    // [[:alpha:]] uses the ICU with Boost.Regex + ICU
    auto r = scn::scan<std::string_view>("fööbär123", "{:/[[:alpha:]]+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), ::testing::Not(IsEmptyRange()));
    EXPECT_EQ(r->value(), "fööbär");
#else
    // [[:alpha:]] is ASCII-only with std::regex, re2, and Boost.Regex without
    // ICU
    auto r = scn::scan<std::string_view>("fööbär123", "{:/[[:alpha:]]+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), ::testing::Not(IsEmptyRange()));
    EXPECT_EQ(r->value(), "f");
#endif
}

#if SCN_REGEX_BACKEND != SCN_REGEX_BACKEND_STD
// std::regex doesn't support Unicode character classes
TEST(RegexTest, LetterUnicodeCharacterClassWithNonAscii)
{
#if SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION
    auto r = scn::scan<std::string_view>("fööbär123", "{:/\\pL+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), ::testing::Not(IsEmptyRange()));
    EXPECT_EQ(r->value(), "fööbär");
#else   // SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION
    auto r = scn::scan<std::string_view>("fööbär123", "{:/\\pL+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), ::testing::Not(IsEmptyRange()));
    EXPECT_EQ(r->value(), "f");
#endif  // SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION
}

TEST(RegexTest, EmojiWithSoUnicodeCharacterClass)
{
#if SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION
    // U+1F600 "GRINNING FACE" and U+1F601 "GRINNING FACE WITH SMILING EYES"
    auto r = scn::scan<std::string_view>("\xf0\x9f\x98\x80\xf0\x9f\x98\x81 abc",
                                         "{:/\\p{So}+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), ::testing::Not(IsEmptyRange()));
    EXPECT_EQ(r->value(), "\xf0\x9f\x98\x80\xf0\x9f\x98\x81");
#else   // SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION
    auto r = scn::scan<std::string_view>("\xf0\x9f\x98\x80\xf0\x9f\x98\x81 abc",
                                         "{:/\\p{So}+/}");
    ASSERT_THAT(r, FailedWith(scn::scan_error::invalid_format_string));
#endif  // SCN_REGEX_SUPPORTS_UTF8_CLASSIFICATION
}
#endif  // SCN_REGEX_BACKEND != SCN_REGEX_BACKEND_STD

TEST(RegexTest, EscapedSlashInPattern)
{
    auto r = scn::scan<std::string_view>("foo/bar", "{:/[a-z]+\\/[a-z]+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_THAT(r->range(), IsEmptyRange());
    EXPECT_EQ(r->value(), "foo/bar");
}

TEST(RegexTest, PatternEndingInEscapedBackslash)
{
    auto r = scn::scan<std::string_view>("a\\b", "{:/a\\\\/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "a\\");
    EXPECT_STREQ(r->begin(), "b");
}

TEST(RegexTest, EscapedSlashAfterEscapedBackslash)
{
    auto r = scn::scan<std::string_view>("a\\/b", "{:/a\\\\\\/b/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "a\\/b");
    EXPECT_THAT(r->range(), IsEmptyRange());
}

testing::AssertionResult check_invalid_pattern_encoding(std::string_view fmt)
{
    if (auto result =
            check_that(scn::scan<std::string>("abc", scn::runtime_format(fmt)),
                       FailedWith(scn::scan_error::invalid_format_string));
        !result) {
        return result << "\n  Format: " << testing::PrintToString(fmt)
                      << ", string";
    }
    return check_that(
               scn::scan<scn::regex_matches>("abc", scn::runtime_format(fmt)),
               FailedWith(scn::scan_error::invalid_format_string))
           << "\n  Format: " << testing::PrintToString(fmt)
           << ", regex_matches";
}

TEST(RegexTest, InvalidEncodingInPattern)
{
    // Each pattern is invalid UTF-8: a raw byte, a truncated sequence,
    // and a surrogate
    EXPECT_TRUE(check_invalid_pattern_encoding("{:/\xff/}"));
    EXPECT_TRUE(check_invalid_pattern_encoding("{:/a\xc3/}"));
    EXPECT_TRUE(check_invalid_pattern_encoding("{:/\xed\xa0\x80/}"));
}

TEST(RegexTest, NonAsciiPattern)
{
    auto r = scn::scan<std::string>("\xc3\xa4\xc3\xa4", "{:/(\xc3\xa4)+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "\xc3\xa4\xc3\xa4");
}

TEST(RegexTest, AsciiHexEscapeInPattern)
{
    // The regex engine sees the four ASCII characters `\x41`, not a raw byte,
    // so the pattern is valid even though a raw byte would be invalid UTF-8.
    auto r = scn::scan<std::string>("A", "{:/\\x41/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "A");
}

#if SCN_REGEX_SUPPORTS_WIDE_STRINGS
TEST(RegexTest, WideNonAsciiPattern)
{
    auto r = scn::scan<std::wstring>(L"ääb", L"{:/ä+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), L"ää");
}

testing::AssertionResult check_invalid_wide_pattern_encoding(
    std::wstring_view fmt)
{
    return check_that(scn::scan<std::wstring>(L"abc", scn::runtime_format(fmt)),
                      FailedWith(scn::scan_error::invalid_format_string))
           << "\n  Format: " << testing::PrintToString(fmt);
}

TEST(RegexTest, WideInvalidEncodingInPattern)
{
#if WCHAR_MAX <= 0xffff
    // With 16-bit `wchar_t`: a lone low surrogate, a high surrogate followed by
    // a non-surrogate, and a high surrogate at the end of the pattern
    EXPECT_TRUE(check_invalid_wide_pattern_encoding(L"{:/a\xdc00/}"));
    EXPECT_TRUE(check_invalid_wide_pattern_encoding(L"{:/a\xd800x/}"));
    EXPECT_TRUE(check_invalid_wide_pattern_encoding(L"{:/a\xd800/}"));
#else
    // With 32-bit `wchar_t`: a surrogate, and a value past U+10FFFF
    EXPECT_TRUE(check_invalid_wide_pattern_encoding(L"{:/a\xd800/}"));
    EXPECT_TRUE(check_invalid_wide_pattern_encoding(L"{:/a\x110000/}"));
#endif  // WCHAR_MAX <= 0xffff
}
#endif  // SCN_REGEX_SUPPORTS_WIDE_STRINGS

TEST(RegexTest, EmptyGroup)
{
    auto r = scn::scan<scn::regex_matches>("b", "{:/(a*)b/}");
    ASSERT_THAT(r, Succeeded());
    ASSERT_EQ(r->value().size(), 2);
    ASSERT_TRUE(r->value()[1]);
    EXPECT_EQ(r->value()[1]->get(), "");
    EXPECT_THAT(r->range(), IsEmptyRange());
}

TEST(RegexTest, MultilineFlagAbsent)
{
    auto r = scn::scan<std::string_view>("a\nb", "{:/a$/}");
#if SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_STD && SCN_STDLIB_MS_STL && \
    _MSVC_STL_UPDATE < 202506L
    // Older MSVC STL versions always match in multiline mode
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "a");
#else
    EXPECT_THAT(r, FailedWith(scn::scan_error::invalid_scanned_value));
#endif
}

TEST(RegexTest, MultilineFlag)
{
#if SCN_REGEX_BACKEND != SCN_REGEX_BACKEND_STD || SCN_HAS_STD_REGEX_MULTILINE
    auto r = scn::scan<std::string_view>("a\nb", "{:/a$/m}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "a");
    EXPECT_STREQ(r->begin(), "\nb");
#else
    auto r =
        scn::scan<std::string_view>("a\nb", scn::runtime_format("{:/a$/m}"));
    EXPECT_THAT(r, FailedWith(scn::scan_error::invalid_format_string));
#endif
}

TEST(RegexTest, SinglelineFlagAbsent)
{
    auto r = scn::scan<std::string_view>("a\nb", "{:/a.b/}");
    EXPECT_THAT(r, FailedWith(scn::scan_error::invalid_scanned_value));
}

TEST(RegexTest, SinglelineFlag)
{
#if SCN_REGEX_BACKEND != SCN_REGEX_BACKEND_STD
    auto r = scn::scan<std::string_view>("a\nb", "{:/a.b/s}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "a\nb");
    EXPECT_THAT(r->range(), IsEmptyRange());
#else
    auto r =
        scn::scan<std::string_view>("a\nb", scn::runtime_format("{:/a.b/s}"));
    EXPECT_THAT(r, FailedWith(scn::scan_error::invalid_format_string));
#endif
}

TEST(RegexTest, WidthLongerThanMatch)
{
    auto r = scn::scan<std::string>("abc123", "{:4/[a-z]+/}");
    ASSERT_THAT(r, FailedWith(scn::scan_error::length_too_short));
}

// U+00E4, U+00F6, U+00FC are two bytes each
TEST(RegexTest, WidthCountsCodePoints)
{
    auto r = scn::scan<scn::regex_matches>("\xc3\xa4\xc3\xb6\xc3\xbc",
                                           "{:2/[^a]+/}");
    ASSERT_THAT(r, Succeeded());
    ASSERT_EQ(r->value().size(), 1);
    EXPECT_EQ(r->value()[0]->get(), "\xc3\xa4\xc3\xb6");
    EXPECT_STREQ(r->begin(), "\xc3\xbc");
}

#if SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_STD || \
    SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_BOOST

TEST(RegexTest, NonContiguousSourceWidthCountsCodePoints)
{
    const auto input = std::string_view{"\xc3\xa4\xc3\xb6\xc3\xbc"};
    auto source = make_non_contiguous(input);
    auto r = scn::scan<scn::regex_matches>(source, "{:2/[^a]+/}");
    ASSERT_THAT(r, Succeeded());
    ASSERT_EQ(r->value().size(), 1);
    EXPECT_EQ(r->value()[0]->get(), "\xc3\xa4\xc3\xb6");
    EXPECT_EQ(std::distance(source.begin(), r->begin()), 4);
}

TEST(RegexTest, NonContiguousSource)
{
    auto source = make_non_contiguous("Foo42");
    auto r = scn::scan<std::string>(source, "{:/[a-zA-Z]+/}");
    ASSERT_THAT(r, Succeeded());
    EXPECT_EQ(r->value(), "Foo");
    EXPECT_EQ(std::distance(source.begin(), r->begin()), 3);

    auto precision = scn::scan<std::string>(source, "{:.2/[a-zA-Z]+/}");
    ASSERT_THAT(precision, Succeeded());
    EXPECT_EQ(precision->value(), "Fo");
    EXPECT_EQ(std::distance(source.begin(), precision->begin()), 2);
}

#endif  // SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_STD ||
        // SCN_REGEX_BACKEND == SCN_REGEX_BACKEND_BOOST

TEST(RegexTest, RegexMatchesWithRuntimeFormatWithoutRegexFails)
{
    EXPECT_THAT(
        scn::scan<scn::regex_matches>("Foo", scn::runtime_format("{}")),
        FailedWithMessage(scn::scan_error::invalid_format_string,
                          "Regular expression needs to be specified when "
                          "reading regex_matches"));
    EXPECT_TRUE(check_invalid_format<scn::regex_matches>("{:5}"));
    EXPECT_TRUE(check_invalid_format<scn::regex_matches>("{:L}"));
}

#endif  // !SCN_DISABLE_REGEX
}  // namespace
