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
#include "test_locale.h"

#include <array>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <scn/ranges.h>
#include <scn/scan.h>
#include <scn/xchar.h>

#if defined(__cpp_lib_format_ranges)
#include <format>
#endif

namespace {

using namespace scn::test;

struct arrow_separated {
    std::vector<int> values;
};
}  // namespace

template <>
struct scn::scanner<arrow_separated, char> {
    constexpr scanner()
    {
        m_underlying.set_separator("->");
        m_underlying.set_brackets("<<", ">>");
    }

    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return m_underlying.parse(pctx);
    }

    template <typename Context>
    auto scan(arrow_separated& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return m_underlying.scan(val.values, ctx);
    }

    scn::range_scanner<int, char> m_underlying;
};

namespace {
struct quoted_name {
    std::string value;
};
}  // namespace

template <>
struct scn::scanner<quoted_name, char> : scn::scanner<std::string, char> {
    template <typename Context>
    auto scan(quoted_name& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return scn::scanner<std::string, char>::scan(val.value, ctx);
    }
};

namespace {
TEST(RangesTest, VectorSequence)
{
    static_assert(scn::range_format_kind<std::vector<int>, char>::value ==
                  scn::range_format::sequence);

    auto result = scn::scan<std::vector<int>>("[123, 456]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(123, 456));
}

TEST(RangesTest, Set)
{
    static_assert(scn::range_format_kind<std::set<int>, char>::value ==
                  scn::range_format::set);

    auto result = scn::scan<std::set<int>>("{123, 456}", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(123, 456));
}

TEST(RangesTest, Map)
{
    static_assert(scn::range_format_kind<std::map<int, int>, char>::value ==
                  scn::range_format::map);

    auto result = scn::scan<std::map<int, int>>("{12: 34, 56: 78}", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(),
                testing::ElementsAre(std::pair{12, 34}, std::pair{56, 78}));
}

TEST(RangesTest, VectorEmpty)
{
    auto result = scn::scan<std::vector<int>>("[]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), ::testing::IsEmpty());
}

TEST(RangesTest, SetEmpty)
{
    auto result = scn::scan<std::set<int>>("{}", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), ::testing::IsEmpty());
}

TEST(RangesTest, MapEmpty)
{
    auto result = scn::scan<std::map<int, int>>("{}", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), ::testing::IsEmpty());
}

TEST(RangesTest, VectorMalformedMissingCloseBracket)
{
    auto result = scn::scan<std::vector<int>>("[123, 456", "{}");
    ASSERT_THAT(result, Failed());
}

TEST(RangesTest, SetMalformedMissingCloseBrace)
{
    auto result = scn::scan<std::set<int>>("{123, 456", "{}");
    ASSERT_THAT(result, Failed());
}

TEST(RangesTest, MapMalformedMissingColon)
{
    auto result = scn::scan<std::map<int, int>>("{12 34}", "{}");
    ASSERT_THAT(result, Failed());
}

TEST(RangesTest, VectorNegativeNumbers)
{
    auto result = scn::scan<std::vector<int>>("[-1, -2, -3]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(-1, -2, -3));
}

TEST(RangesTest, VectorDoubles)
{
    auto result = scn::scan<std::vector<double>>("[1.5, 2.5, 3.5]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().size(), 3);
    EXPECT_NEAR(result->value()[0], 1.5, 0.001);
    EXPECT_NEAR(result->value()[1], 2.5, 0.001);
    EXPECT_NEAR(result->value()[2], 3.5, 0.001);
}

TEST(RangesTest, VectorWithExtraWhitespace)
{
    auto result = scn::scan<std::vector<int>>("[  1  ,  2  ,  3  ]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(1, 2, 3));
}

TEST(RangesTest, SetDuplicates)
{
    auto result = scn::scan<std::set<int>>("{1, 2, 2, 3}", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(1, 2, 3));
}

TEST(RangesTest, VectorMalformedNoOpenBracket)
{
    auto result = scn::scan<std::vector<int>>("123, 456]", "{}");
    ASSERT_THAT(result, Failed());
}

TEST(RangesTest, SetMalformedNoOpenBrace)
{
    auto result = scn::scan<std::set<int>>("123, 456}", "{}");
    ASSERT_THAT(result, Failed());
}

TEST(RangesTest, VectorInvalidElementType)
{
    auto result = scn::scan<std::vector<int>>("[abc, def]", "{}");
    ASSERT_THAT(result, Failed());
}

TEST(RangesTest, WcharVectorFromNarrowSource)
{
    auto result = scn::scan<std::vector<wchar_t>>("[65, 66]",
                                                  scn::runtime_format("{::d}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(L'A', L'B'));
    EXPECT_THAT(result->range(), IsEmptyRange());

    for (auto fmt : {"{}", "{::c}"}) {
        EXPECT_THAT(
            scn::scan<std::vector<wchar_t>>("[A, B]", scn::runtime_format(fmt)),
            FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}

// Each element type needs its scanner instantiated in the library
TEST(RangesTest, VectorOfEachBuiltinType)
{
    auto bools = scn::scan<std::vector<bool>>("[1, 0]", "{}");
    ASSERT_THAT(bools, Succeeded());
    EXPECT_THAT(bools->value(), testing::ElementsAre(true, false));

    auto code_points = scn::scan<std::vector<char32_t>>(L"['a']", L"{}");
    ASSERT_THAT(code_points, Succeeded());
    EXPECT_THAT(code_points->value(), testing::ElementsAre(U'a'));

    auto pointers = scn::scan<std::vector<void*>>("[0x10]", "{}");
    ASSERT_THAT(pointers, Succeeded());
    EXPECT_THAT(pointers->value(),
                testing::ElementsAre(reinterpret_cast<void*>(0x10)));

#if SCN_HAS_INT128
    auto int128s = scn::scan<std::vector<scn::int128>>("[-2]", "{}");
    ASSERT_THAT(int128s, Succeeded());
    EXPECT_THAT(int128s->value(), testing::ElementsAre(scn::int128{-2}));
#endif
#if SCN_HAS_STD_F32
    auto float32s = scn::scan<std::vector<std::float32_t>>("[1.5]", "{}");
    ASSERT_THAT(float32s, Succeeded());
    EXPECT_THAT(float32s->value(), testing::ElementsAre(1.5f32));
#endif
}

TEST(RangesTest, Tuple)
{
    auto result = scn::scan<std::tuple<int, double>>("(1, 2.5) x", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(std::get<0>(result->value()), 1);
    EXPECT_DOUBLE_EQ(std::get<1>(result->value()), 2.5);
    EXPECT_STREQ(result->begin(), " x");
}

TEST(RangesTest, WideTuple)
{
    auto result = scn::scan<std::tuple<int, double>>(L"(1, 2.5)", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(std::get<0>(result->value()), 1);
    EXPECT_DOUBLE_EQ(std::get<1>(result->value()), 2.5);
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, TupleWithStringAndChar)
{
    auto result = scn::scan<std::tuple<std::string, char, int>>(
        R"(("a b", 'c', 3))", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(std::get<0>(result->value()), "a b");
    EXPECT_EQ(std::get<1>(result->value()), 'c');
    EXPECT_EQ(std::get<2>(result->value()), 3);
}

TEST(RangesTest, VectorOfStrings)
{
    auto result = scn::scan<std::vector<std::string>>(R"(["a", "b, c"])", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("a", "b, c"));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, VectorOfWideStrings)
{
    auto result =
        scn::scan<std::vector<std::wstring>>(LR"(["a", "b, c"])", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(L"a", L"b, c"));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, VectorOfWideStringsFromNarrowSource)
{
    auto result =
        scn::scan<std::vector<std::wstring>>("[\"a\", \"\\u{e4}\"]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(L"a", L"\u00e4"));
}

TEST(RangesTest, VectorOfStringsWithEscapes)
{
    auto result = scn::scan<std::vector<std::string>>(
        R"(["a\"b", "line\nbreak", "]"])", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(),
                testing::ElementsAre("a\"b", "line\nbreak", "]"));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, VectorOfChars)
{
    auto result = scn::scan<std::vector<char>>("['a', 'b', '\\'', ',']", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre('a', 'b', '\'', ','));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, VectorOfWideChars)
{
    auto result = scn::scan<std::vector<wchar_t>>(L"['a', 'b']", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(L'a', L'b'));
}

TEST(RangesTest, VectorOfCodePointsFromNarrowSource)
{
    auto result = scn::scan<std::vector<char32_t>>("['a', '\\u{e4}']", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(U'a', U'\u00e4'));
}

TEST(RangesTest, SetOfStrings)
{
    auto result = scn::scan<std::set<std::string>>(R"({"b", "a"})", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("a", "b"));
}

TEST(RangesTest, SetOfStringsSpecOverridesQuoting)
{
    auto result = scn::scan<std::set<std::string>>(
        "{b , a }", scn::runtime_format("{::s}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("a", "b"));
}

TEST(RangesTest, MapOfStringToInt)
{
    auto result =
        scn::scan<std::map<std::string, int>>(R"({"a": 1, "b c": 2})", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(
        result->value(),
        testing::ElementsAre(std::pair<const std::string, int>{"a", 1},
                             std::pair<const std::string, int>{"b c", 2}));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, MapOfCharToString)
{
    auto result = scn::scan<std::map<char, std::string>>(
        R"({'a': "x y", 'b': "z"})", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(
        result->value(),
        testing::ElementsAre(std::pair<const char, std::string>{'a', "x y"},
                             std::pair<const char, std::string>{'b', "z"}));
}

TEST(RangesTest, PairInVector)
{
    auto result = scn::scan<std::vector<std::pair<std::string, int>>>(
        R"([("a", 1), ("b, c", 2)])", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(),
                testing::ElementsAre(std::pair<std::string, int>{"a", 1},
                                     std::pair<std::string, int>{"b, c", 2}));
}

TEST(RangesTest, NestedVectorOfStrings)
{
    auto result = scn::scan<std::vector<std::vector<std::string>>>(
        R"([["a", "b"], [], ["c d"]])", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(
        result->value(),
        testing::ElementsAre(testing::ElementsAre("a", "b"), testing::IsEmpty(),
                             testing::ElementsAre("c d")));
}

TEST(RangesTest, MapOfStringToVectorOfStrings)
{
    auto result = scn::scan<std::map<std::string, std::vector<std::string>>>(
        R"({"k": ["a", "b"], "l": []})", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(
        result->value(),
        testing::ElementsAre(testing::Pair("k", testing::ElementsAre("a", "b")),
                             testing::Pair("l", testing::IsEmpty())));
}

TEST(RangesTest, UnquotedStringElementsFail)
{
    EXPECT_THAT(scn::scan<std::vector<std::string>>("[a, b]", "{}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<std::vector<char>>("[a, b]", "{}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT((scn::scan<std::map<std::string, int>>("{a: 1}", "{}")),
                FailedWith(scn::scan_error::invalid_scanned_value));
}

TEST(RangesTest, StringElementsSpecOverridesQuoting)
{
    auto result = scn::scan<std::vector<std::string>>(
        "[a , b ]", scn::runtime_format("{::s}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("a", "b"));
}

TEST(RangesTest, CharElementsSpecOverridesQuoting)
{
    auto result =
        scn::scan<std::vector<char>>("[a,b]", scn::runtime_format("{::c}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre('a', 'b'));
}

TEST(RangesTest, StringElementsWithEmptySpecAreQuoted)
{
    auto result = scn::scan<std::vector<std::string>>(
        R"(["a", "b c"])", scn::runtime_format("{:}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("a", "b c"));
}

TEST(RangesTest, StringElementsWithWidth)
{
    auto result = scn::scan<std::vector<std::string>>(
        "[abcde, fghij]", scn::runtime_format("{::5}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("abcde", "fghij"));
}

TEST(RangesTest, StringElementsWithEmptyElementSpecAreUnquoted)
{
    auto result = scn::scan<std::vector<std::string>>(
        "[a , b ]", scn::runtime_format("{::}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre("a", "b"));
}

TEST(RangesTest, NestedElementSpecAppliesToInnerElements)
{
    auto unquoted = scn::scan<std::vector<std::vector<std::string>>>(
        "[[a , b ], [c ]]", scn::runtime_format("{:::s}"));
    ASSERT_THAT(unquoted, Succeeded());
    EXPECT_THAT(unquoted->value(),
                testing::ElementsAre(testing::ElementsAre("a", "b"),
                                     testing::ElementsAre("c")));

    auto quoted = scn::scan<std::vector<std::vector<std::string>>>(
        R"([["a", "b"], ["c"]])", "{}");
    ASSERT_THAT(quoted, Succeeded());
    EXPECT_THAT(quoted->value(),
                testing::ElementsAre(testing::ElementsAre("a", "b"),
                                     testing::ElementsAre("c")));
}

TEST(RangesTest, IntegerElementsWithHexSpec)
{
    auto result =
        scn::scan<std::vector<int>>("[a, ff]", scn::runtime_format("{::x}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(10, 255));
}

TEST(RangesTest, RangeFormatSpecifiersAreNotSupported)
{
    for (auto fmt : {"{:s}", "{:5}", "{:n}", "{:x}", "{:<}", "{:?s}", "{:m}"}) {
        EXPECT_THAT(scn::scan<std::vector<std::string>>(
                        "[a]", scn::runtime_format(fmt)),
                    FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
        EXPECT_THAT(
            scn::scan<std::vector<int>>("[1]", scn::runtime_format(fmt)),
            FailedWith(scn::scan_error::invalid_format_string))
            << fmt;
    }
}

TEST(RangesTest, MapElementSpecsAreNotSupported)
{
    EXPECT_THAT(
        (scn::scan<std::map<int, int>>("{1: 2}", scn::runtime_format("{::x}"))),
        FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(
        (scn::scan<std::map<int, int>>("{1: 2}", scn::runtime_format("{:x}"))),
        FailedWith(scn::scan_error::invalid_format_string));
}

TEST(RangesTest, MapWithEmptySpecs)
{
    auto result = scn::scan<std::map<std::string, std::string>>(
        R"({"a": "b"})", scn::runtime_format("{::}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(testing::Pair("a", "b")));
}

TEST(RangesTest, CustomElementWithDebugFormatIsQuoted)
{
    auto result = scn::scan<std::vector<quoted_name>>(R"(["a b", "c"])", "{}");
    ASSERT_THAT(result, Succeeded());
    ASSERT_EQ(result->value().size(), 2u);
    EXPECT_EQ(result->value()[0].value, "a b");
    EXPECT_EQ(result->value()[1].value, "c");
}

TEST(RangesTest, CustomTupleElementWithDebugFormatIsQuoted)
{
    auto result =
        scn::scan<std::tuple<quoted_name, int>>(R"(("a b", 1))", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(std::get<0>(result->value()).value, "a b");
    EXPECT_EQ(std::get<1>(result->value()), 1);
}

TEST(RangesTest, OtherStringTypesHaveNoDebugFormat)
{
    struct other_char_traits : std::char_traits<char> {};
    static_assert(
        !scn::detail::has_set_debug_format<scn::scanner<
            std::basic_string<char, other_char_traits>, char>>::value);
    static_assert(scn::detail::has_set_debug_format<
                  scn::scanner<std::string, char>>::value);
}

#if defined(__cpp_lib_format_ranges)
template <typename T>
testing::AssertionResult check_round_trip(const T& value)
{
    const auto formatted = std::format("{}", value);
    auto result = scn::scan<T>(formatted, "{}");
    if (!result) {
        return testing::AssertionFailure()
               << "Scan failed: " << testing::PrintToString(result.error())
               << "\n  Formatted: " << formatted;
    }
    if (auto check = check_that(result->value(), testing::Eq(value)); !check) {
        return check << "\n  Formatted: " << formatted;
    }
    return testing::AssertionSuccess();
}

TEST(RangesTest, StdFormatRoundTrip)
{
    EXPECT_TRUE(check_round_trip(
        std::vector<std::string>{"", "a b", "q\"'\\", "t\tn\n", "]},"}));
    EXPECT_TRUE(
        check_round_trip(std::vector<char>{'a', '\'', '"', '\n', ',', ' '}));
    EXPECT_TRUE(check_round_trip(std::set<std::string>{"x y", "z"}));
    EXPECT_TRUE(
        check_round_trip(std::map<std::string, int>{{"a", 1}, {"b, c", 2}}));
    EXPECT_TRUE(check_round_trip(
        std::map<char, std::string>{{'a', "x y"}, {'\'', "z"}}));
    EXPECT_TRUE(check_round_trip(
        std::vector<std::vector<std::string>>{{"a", "b"}, {}, {"c d"}}));
    EXPECT_TRUE(check_round_trip(
        std::vector<std::pair<std::string, int>>{{"a", 1}, {"b c", 2}}));
}
#endif  // defined(__cpp_lib_format_ranges)

TEST(RangesTest, MultiCharacterSeparatorAndBrackets)
{
    auto result = scn::scan<arrow_separated>("<<1->2>>", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value().values, testing::ElementsAre(1, 2));
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(RangesTest, MultiCharacterSeparatorAndBracketsWithElementSpec)
{
    auto result =
        scn::scan<arrow_separated>("<<a->ff>>", scn::runtime_format("{::x}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value().values, testing::ElementsAre(10, 255));
}

TEST(RangesTest, MultiCharacterSeparatorAndBracketsTruncated)
{
    constexpr std::array<std::string_view, 3> inputs{"<", "<<1-", "<<1->2>"};
    for (std::string_view input : inputs) {
        auto result = scn::scan<arrow_separated>(input, "{}");
        EXPECT_THAT(result, Failed()) << input;
    }
}
}  // namespace

#if !SCN_DISABLE_LOCALE
namespace {
struct localized_int {
    int value;
};
}  // namespace

template <>
struct scn::scanner<localized_int, char> : scn::scanner<int, char> {
    template <typename Context>
    auto scan(localized_int& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return scn::scanner<int, char>::scan(val.value, ctx);
    }
};

namespace {
TEST(RangesTest, VectorOfIntsUsesLocaleArgument)
{
    const auto loc = make_numpunct_locale<char>("\3", '.', ',');

    auto result = scn::scan<std::vector<int>>(loc, "[1.000, 2.000]", "{::L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(1000, 2000));
}

TEST(RangesTest, InheritedBuiltinScannerUsesLocaleArgument)
{
    const auto loc = make_numpunct_locale<char>("\3", '.', ',');

    auto result = scn::scan<localized_int>(loc, "1.000", "{:L}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().value, 1000);
}
}  // namespace
#endif  // !SCN_DISABLE_LOCALE

// Not in an anonymous namespace: Clang warns about members that are only used
// in unevaluated contexts
namespace max_size_test {
struct bounded_vector {
    using value_type = int;
    using iterator = std::vector<int>::const_iterator;

    iterator begin() const noexcept
    {
        return elements.begin();
    }
    iterator end() const noexcept
    {
        return elements.end();
    }
    // A signed type narrower than the difference type must still limit the
    // scan: casting the difference type's maximum to it would give -1
    short max_size() const
    {
        return 3;
    }
    void push_back(int value)
    {
        ASSERT_LT(elements.size(), static_cast<std::size_t>(max_size()));
        elements.push_back(value);
    }
    void clear()
    {
        elements.clear();
    }

    std::vector<int> elements;
};

struct reference_returning_vector {
    using value_type = int;
    using iterator = std::vector<int>::const_iterator;

    iterator begin() const noexcept
    {
        return elements.begin();
    }
    iterator end() const noexcept
    {
        return elements.end();
    }
    int& push_back(int value)
    {
        return elements.emplace_back(value);
    }
    void clear()
    {
        elements.clear();
    }

    std::vector<int> elements;
};
}  // namespace max_size_test

namespace {
using max_size_test::bounded_vector;
using max_size_test::reference_returning_vector;

TEST(RangesTest, PushBackReturningReference)
{
    auto result = scn::scan<reference_returning_vector>("[1, 2, 3]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value().elements, testing::ElementsAre(1, 2, 3));
}

TEST(RangesTest, MaxSizeIsHonored)
{
    auto result = scn::scan<bounded_vector>("[1, 2, 3]", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value().elements, testing::ElementsAre(1, 2, 3));

    EXPECT_THAT(scn::scan<bounded_vector>("[1, 2, 3, 4]", "{}"), Failed());
}

TEST(RangesTest, InitialValueContainerIsReplaced)
{
    auto result = scn::scan<std::vector<int>>("[1, 2, 3]", "{}",
                                              std::tuple{std::vector{7, 8}});
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(std::get<0>(result->values()), testing::ElementsAre(1, 2, 3));
}

TEST(RangesTest, ScanValueInitialContainerIsReplaced)
{
    auto result =
        scn::scan_value<std::vector<int>>("[1, 2]", std::vector<int>{7, 8, 9});
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), testing::ElementsAre(1, 2));
}

TEST(RangesTest, MaxSizeLimitsOnlyTheScannedElements)
{
    auto result =
        scn::scan_value<bounded_vector>("[1, 2]", bounded_vector{{7, 8}});
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value().elements, testing::ElementsAre(1, 2));
}
}  // namespace
