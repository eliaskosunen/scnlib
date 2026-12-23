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

#include "../common/source_io.h"

#include <scn/istream.h>
#include <scn/scan.h>

#include <locale>
#include <sstream>

namespace {

using namespace scn::test;

// Calls `callback` once per kind of source, each time with a fresh source
// holding `input`: contiguous, non-contiguous, istream, and file.
template <typename Callback>
void for_each_source(const std::string& input, Callback&& callback)
{
    {
        SCOPED_TRACE("contiguous source");
        auto source = std::string_view{input.data(), input.size()};
        callback(source);
    }
    {
        SCOPED_TRACE("non-contiguous source");
        auto source = make_non_contiguous(input);
        callback(source);
    }
#if !SCN_DISABLE_IOSTREAM
    {
        SCOPED_TRACE("istream source");
        std::istringstream source{input};
        callback(source);
    }
#endif
    {
        SCOPED_TRACE("file source");
        const auto file = make_temporary_file(input);
        ASSERT_NE(file, nullptr);
        scn::scan_file source{file.get()};
        callback(source);
    }
}

// Checks that the scan consumed the whole source.
// A scan from a file or an istream doesn't return a range, so nothing is
// checked for those.
template <typename Source, typename Result>
testing::AssertionResult check_source_consumed(const Source&,
                                               const Result& result)
{
    if constexpr (std::is_same_v<Source, scn::scan_file>) {
        return testing::AssertionSuccess();
    }
#if !SCN_DISABLE_IOSTREAM
    else if constexpr (std::is_base_of_v<std::istream, Source>) {
        return testing::AssertionSuccess();
    }
#endif
    else {
        return check_that(result->range(), IsEmptyRange());
    }
}

// Simple wrapper over a `char`, doesn't allow a custom format string
struct char_wrapper {
    char value{};
};
}  // namespace

template <>
struct scn::scanner<char_wrapper, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(char_wrapper& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return scn::scan<char>(ctx.range(), "{}")
            .transform([&val](const auto& result) noexcept {
                val.value = result.value();
                return result.begin();
            });
    }
};

namespace {
static_assert(scn::detail::is_scannable<char_wrapper, char>::value);
static_assert(!scn::detail::is_scannable<const char_wrapper, char>::value);
static_assert(!scn::detail::is_scannable<const int, char>::value);
static_assert(!scn::detail::is_scannable<volatile int, char>::value);
static_assert(!scn::detail::is_scannable<const volatile int, char>::value);
static_assert(!scn::detail::is_scannable<volatile char_wrapper, char>::value);

TEST(CustomTypeTest, CharWrapperWithDefaultFormatString)
{
    for_each_source("c", [](auto& source) {
        auto result = scn::scan<char_wrapper>(source, "{}");
        ASSERT_THAT(result, Succeeded());
        EXPECT_TRUE(check_source_consumed(source, result));
        EXPECT_EQ(result->value().value, 'c');
    });
}

// Scanner whose `parse` returns an iterator outside of the format string
struct bad_parse_type {};
}  // namespace

template <>
struct scn::scanner<bad_parse_type, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx&) -> typename ParseCtx::iterator
    {
        return typename ParseCtx::iterator{};
    }

    template <typename Context>
    auto scan(bad_parse_type&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return ctx.begin();
    }
};

namespace {
TEST(CustomTypeTest, ParseReturningIteratorOutsideOfFormatString)
{
    auto result =
        scn::scan<bad_parse_type, int>("abc 1", scn::runtime_format("{:} {}"));
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_format_string));
}

TEST(CustomTypeTest, CharWrapperWithCustomFormatString)
{
    // `char_wrapper` has no format specifiers
    auto result = scn::scan<char_wrapper>("c", scn::runtime_format("{:c}"));
    ASSERT_THAT(result, Failed());
}
}  // namespace

#if !SCN_DISABLE_LOCALE
namespace {
// Records whether it was scanned with a locale, without consuming anything
struct locale_probe {
    bool has_locale{};
};
}  // namespace

template <>
struct scn::scanner<locale_probe, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(locale_probe& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        val.has_locale = static_cast<bool>(ctx.locale());
        return ctx.begin();
    }
};

namespace {
TEST(CustomTypeTest, LocaleWithSingleArgument)
{
    auto result = scn::scan<locale_probe>(std::locale::classic(), "abc", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_TRUE(result->value().has_locale);
}

TEST(CustomTypeTest, NoLocaleWithSingleArgument)
{
    auto result = scn::scan<locale_probe>("abc", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_FALSE(result->value().has_locale);
}
}  // namespace
#endif

namespace {
// Simple wrapper over an `int`, inherits all its scanning properties
struct integer_wrapper {
    int value{};
};
}  // namespace

template <>
struct scn::scanner<integer_wrapper, char> : scn::scanner<int, char> {
    template <typename Context>
    scn::scan_expected<typename Context::iterator> scan(integer_wrapper& val,
                                                        Context& ctx) const
    {
        return scn::scanner<int, char>::scan(val.value, ctx);
    }
};

namespace {
TEST(CustomTypeTest, IntegerWrapperWithDefaultAndCustomFormatString)
{
    auto result = scn::scan<integer_wrapper>("123", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->range(), IsEmptyRange());
    EXPECT_EQ(result->value().value, 123);

    result = scn::scan<integer_wrapper>("123", "{:x}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->range(), IsEmptyRange());
    EXPECT_EQ(result->value().value, 0x123);
}

testing::AssertionResult check_integer_wrapper_format_error(
    std::string_view format)
{
    auto result =
        scn::scan<integer_wrapper>("12345", scn::runtime_format(format));
    if (auto error_result = check_that(
            result, FailedWith(scn::scan_error::invalid_format_string));
        !error_result) {
        return error_result << "\n  Format: " << format;
    }

    // Same message as for the built-in type
    auto int_result = scn::scan<int>("12345", scn::runtime_format(format));
    if (auto error_result = check_that(
            int_result, FailedWith(scn::scan_error::invalid_format_string));
        !error_result) {
        return error_result << "\n  Format: " << format;
    }
    return check_that(std::string(result.error().msg()),
                      testing::Eq(int_result.error().msg()))
           << "\n  Format: " << format;
}

TEST(CustomTypeTest, IntegerWrapperWithInvalidRuntimeFormatString)
{
    EXPECT_TRUE(check_integer_wrapper_format_error("{:q}"));
    EXPECT_TRUE(check_integer_wrapper_format_error("{:5.3}"));
    EXPECT_TRUE(check_integer_wrapper_format_error("{:<5}"));
}

TEST(CustomTypeTest, IntegerWrapperWithWidthInRuntimeFormatString)
{
    auto result =
        scn::scan<integer_wrapper>("12345", scn::runtime_format("{:3}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().value, 123);
    EXPECT_STREQ(result->begin(), "45");
}

// Wrapper over a variant,
// with fully custom format string parsing
struct variant_wrapper {
    std::variant<int, char, double, std::string> value{};

    friend bool operator==(const variant_wrapper& a, const variant_wrapper& b)
    {
        return a.value == b.value;
    }
};
}  // namespace

template <>
struct scn::scanner<variant_wrapper, char> {
    template <typename ParseContext>
    constexpr typename ParseContext::iterator parse(ParseContext& pctx)
    {
        if (pctx.begin() == pctx.end() || *pctx.begin() == '}') {
#if SCN_HAS_EXCEPTIONS
            throw scn::scan_format_string_error(
                "Invalid format string: format specifier required");
#else
            pctx.on_error("Invalid format string: format specifier required");
            return pctx.begin();
#endif
        }

        auto it = pctx.begin();
        switch (*it) {
            case 'i':
                format = format_int;
                break;
            case 'c':
                format = format_char;
                break;
            case 'f':
                format = format_double;
                break;
            case 's':
                format = format_string;
                break;
            default:
                pctx.on_error(
                    "Invalid format string: invalid format specifier");
        }
        return ++it;
    }

    template <typename Context>
    scn::scan_expected<typename Context::iterator> scan(variant_wrapper& val,
                                                        Context& ctx) const
    {
        switch (format) {
            case format_int: {
                return scn::scanner<int, char>{}.scan(val.value.emplace<int>(),
                                                      ctx);
            }
            case format_char:
                return scn::scanner<char, char>{}.scan(
                    val.value.emplace<char>(), ctx);
            case format_double:
                return scn::scanner<double, char>{}.scan(
                    val.value.emplace<double>(), ctx);
            case format_string:
                return scn::scanner<std::string, char>{}.scan(
                    val.value.emplace<std::string>(), ctx);

                SCN_CLANG_PUSH
                SCN_CLANG_IGNORE("-Wcovered-switch-default")
            default:
                SCN_UNREACHABLE;
                SCN_CLANG_POP
        }
    }

private:
    enum {
        format_int,
        format_char,
        format_double,
        format_string,
    } format{};
};

namespace {
// With `consteval`, `parse` of the scanner also runs at compile time for this
// literal format string. With `runtime_format`, it doesn't.
TEST(CustomTypeTest, VariantWrapperWithIntegerFormat)
{
    auto result = scn::scan<variant_wrapper>("123", "{:i}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->range(), IsEmptyRange());

    const auto& val = result->value().value;
    ASSERT_TRUE(std::holds_alternative<int>(val));
    EXPECT_EQ(std::get<int>(val), 123);
}

TEST(CustomTypeTest, VariantWrapperWithFormats)
{
    EXPECT_TRUE(check_value<variant_wrapper>("123", "{:i}", {123}, ""));
    EXPECT_TRUE(check_value<variant_wrapper>("123", "{:c}", {'1'}, "23"));
    EXPECT_TRUE(check_value<variant_wrapper>("123", "{:f}", {123.0}, ""));
    EXPECT_TRUE(
        check_value<variant_wrapper>("123", "{:s}", {std::string{"123"}}, ""));
}

TEST(CustomTypeTest, VariantWrapperInvalidFormat)
{
    auto result =
        scn::scan<variant_wrapper>("123", scn::runtime_format("{:d}"));
    ASSERT_THAT(result, Failed());

    result = scn::scan<variant_wrapper>("123", scn::runtime_format("{}"));
    ASSERT_THAT(result, Failed());
}

struct non_copyable_type {
    // `scn::scan` requires a default-constructible value type. Clang considers
    // this constructor unused (the value is zero-initialized), and warns about
    // it in an anonymous namespace.
    [[maybe_unused]] non_copyable_type() = default;

    non_copyable_type(const non_copyable_type&) = delete;
    non_copyable_type& operator=(const non_copyable_type&) = delete;

    non_copyable_type(non_copyable_type&&) = default;
    non_copyable_type& operator=(non_copyable_type&&) = default;

    int val;
};
}  // namespace

template <>
struct scn::scanner<non_copyable_type> : scn::scanner<int> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx)
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(non_copyable_type& val, Context& ctx) const
        -> scan_expected<typename Context::iterator>
    {
        return scn::scanner<int>::scan(val.val, ctx);
    }
};

namespace {
TEST(CustomTypeTest, NonCopyableType)
{
    auto result = scn::scan<non_copyable_type>("123", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().val, 123);
}

// Scanner that advances the iterator by `Advance` characters
// without checking the source
template <int Advance>
struct advancing_type {
    int unused{};
};
}  // namespace

template <int Advance>
struct scn::scanner<advancing_type<Advance>, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(advancing_type<Advance>&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        auto it = ctx.begin();
        for (int i = 0; i < Advance; ++i) {
            ++it;
        }
        return it;
    }
};

namespace {
using overrunning_type = advancing_type<100>;
using exact_type = advancing_type<3>;

TEST(CustomTypeTest, OverrunningIterator)
{
    for_each_source("abc", [](auto& source) {
        auto r = scn::scan<overrunning_type>(source, "{}");
        ASSERT_THAT(r, FailedWith(scn::scan_error::invalid_source_state));
    });
    for_each_source("abc 1", [](auto& source) {
        auto r = scn::scan<overrunning_type, int>(source, "{} {}");
        ASSERT_THAT(r, FailedWith(scn::scan_error::invalid_source_state));
    });
}

TEST(CustomTypeTest, IteratorAtEndOfSourceIsAccepted)
{
    for_each_source("abc", [](auto& source) {
        auto r = scn::scan<exact_type>(source, scn::runtime_format("{}"));
        ASSERT_THAT(r, Succeeded());
        EXPECT_TRUE(check_source_consumed(source, r));
    });
    for_each_source("abc", [](auto& source) {
        auto r = scn::scan<exact_type>(source, scn::runtime_format("{:}"));
        ASSERT_THAT(r, Succeeded());
        EXPECT_TRUE(check_source_consumed(source, r));
    });
}

// Scans its value by calling `scn::scan<int>` on `ctx.range()`,
// instead of reading from the context directly.
// The nested scan has a format spec (`{:x}`) if `Hex` is set.
template <bool Hex>
struct delegating_int_wrapper {
    int value{};
};
}  // namespace

template <bool Hex>
struct scn::scanner<delegating_int_wrapper<Hex>, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(delegating_int_wrapper<Hex>& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        auto result = scn::scan<int>(ctx.range(),
                                     scn::runtime_format(Hex ? "{:x}" : "{}"));
        if (!result) {
            return scn::unexpected(result.error());
        }
        val.value = result->value();
        return result->begin();
    }
};

namespace {
TEST(CustomTypeTest, DelegatingAfterAnotherValueNonContiguous)
{
    auto src = make_non_contiguous("10 20 30");
    auto result =
        scn::scan<int, delegating_int_wrapper<false>, int>(src, "{} {} {}");
    ASSERT_THAT(result, Succeeded());
    auto [first, second, third] = result->values();
    EXPECT_EQ(first, 10);
    EXPECT_EQ(second.value, 20);
    EXPECT_EQ(third, 30);
}

TEST(CustomTypeTest, DelegatingWithSpecsAfterAnotherValueNonContiguous)
{
    auto src = make_non_contiguous("10 14 30");
    auto result =
        scn::scan<int, delegating_int_wrapper<true>, int>(src, "{} {} {}");
    ASSERT_THAT(result, Succeeded());
    auto [first, second, third] = result->values();
    EXPECT_EQ(first, 10);
    EXPECT_EQ(second.value, 0x14);
    EXPECT_EQ(third, 30);
}

TEST(CustomTypeTest, TwoDelegatingValuesContiguous)
{
    auto result =
        scn::scan<delegating_int_wrapper<false>, delegating_int_wrapper<false>>(
            "12 34", "{:} {:}");
    ASSERT_THAT(result, Succeeded());
    auto [first, second] = result->values();
    EXPECT_EQ(first.value, 12);
    EXPECT_EQ(second.value, 34);
}

// Only the outermost scan syncs the buffer of an input-only range.
// The nested scan inside the scanner of `delegating_int_wrapper` doesn't, so
// the result's range is empty instead of holding what the nested scan buffered.
TEST(CustomTypeTest, DelegatingFromInputRangeLeavesNothingBehind)
{
    auto input = scn::ranges::views::to_input(std::string_view{"12 34"});
    auto result = scn::scan<delegating_int_wrapper<false>, int>(input, "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [first, second] = result->values();
    EXPECT_EQ(first.value, 12);
    EXPECT_EQ(second, 34);
    EXPECT_EQ(collect(result->range()), "");
}

// The `double` scan has to read the `x` to see that there's no exponent,
// so the next scan reads only what was left in the buffer
TEST(CustomTypeTest, ChainedScansFromInputRange)
{
    auto input = scn::ranges::views::to_input(std::string_view{"5 1e+x"});
    auto integer = scn::scan<int>(input, "{}");
    ASSERT_THAT(integer, Succeeded());
    EXPECT_EQ(integer->value(), 5);

    auto after_integer = std::move(integer->range());
    auto number = scn::scan<double>(after_integer, "{}");
    ASSERT_THAT(number, Succeeded());
    EXPECT_EQ(number->value(), 1.0);

    auto rest = std::move(number->range());
    auto character = scn::scan<char>(rest, "{}");
    ASSERT_THAT(character, Succeeded());
    EXPECT_EQ(character->value(), 'e');
    EXPECT_EQ(collect(character->range()), "+x");
}
}  // namespace
