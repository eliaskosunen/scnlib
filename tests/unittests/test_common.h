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

#pragma once

#include "wrapped_gtest.h"

#include <scn/scan.h>

#include "../common/source_io.h"
#include "../common/widen.h"

#include <cstdlib>
#include <deque>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#if SCN_WINDOWS
#include <process.h>
#else
#include <unistd.h>
#endif

namespace scn::test::detail {
template <typename T>
inline constexpr bool is_char_type =
    std::is_same_v<T, char> || std::is_same_v<T, wchar_t> ||
#if SCN_HAS_CHAR8
    std::is_same_v<T, char8_t> ||
#endif
    std::is_same_v<T, char16_t> || std::is_same_v<T, char32_t>;

template <typename T, typename = void>
inline constexpr bool has_range_member = false;
template <typename T>
inline constexpr bool has_range_member<
    T,
    std::enable_if_t<
        scn::ranges::range<decltype(std::declval<const T&>().range())>>> = true;

template <typename It>
inline constexpr bool is_scan_buffer_iterator =
    std::is_same_v<It,
                   typename scn::detail::basic_scan_buffer<char>::iterator> ||
    std::is_same_v<It,
                   typename scn::detail::basic_scan_buffer<wchar_t>::iterator>;

template <typename CharT>
void print_string(std::basic_string_view<CharT> str, std::ostream* os)
{
    if constexpr (std::is_same_v<CharT, char> ||
                  std::is_same_v<CharT, wchar_t>) {
        *os << ::testing::PrintToString(str);
    }
    else {
        *os << ::testing::PrintToString(std::basic_string<CharT>{str});
    }
}

inline bool is_verbose_test_output()
{
    std::string value;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t size = 0;
    if (::_dupenv_s(&buffer, &size, "SCN_TEST_VERBOSE") == 0 &&
        buffer != nullptr) {
        value = buffer;
    }
    std::free(buffer);
#else
    if (const char* env = std::getenv("SCN_TEST_VERBOSE")) {
        value = env;
    }
#endif
    return !value.empty() && value != "0";
}
}  // namespace scn::test::detail

namespace scn {
SCN_BEGIN_NAMESPACE

namespace detail {
template <
    typename It,
    std::enable_if_t<scn::test::detail::is_scan_buffer_iterator<It>>* = nullptr>
std::ostream& operator<<(std::ostream& os, const It& it)
{
    os << "scan_buffer::iterator{position: " << it.position() << ", buffered: ";
    scn::test::detail::print_string(it.contiguous_segment(), &os);
    return os << '}';
}
}  // namespace detail

namespace ranges::detail::subrange_ {
template <typename I, typename S>
void PrintTo(const subrange<I, S>& r, std::ostream* os)
{
    using char_type = iter_value_t<I>;
    if constexpr (!scn::test::detail::is_char_type<char_type>) {
        *os << "subrange{";
        bool first = true;
        for (auto it = r.begin(); it != r.end(); ++it) {
            *os << (first ? "" : ", ") << ::testing::PrintToString(*it);
            first = false;
        }
        *os << '}';
    }
    else if constexpr (contiguous_range<subrange<I, S>> &&
                       sized_range<subrange<I, S>>) {
        scn::test::detail::print_string(
            std::basic_string_view<char_type>(ranges::data(r), ranges::size(r)),
            os);
    }
    else if constexpr (scn::test::detail::is_scan_buffer_iterator<I>) {
        scn::test::detail::print_string(r.begin().contiguous_segment(), os);
        if (r.begin().stores_parent()) {
            *os << "...";
        }
    }
    else {
        std::basic_string<char_type> str;
        for (auto it = r.begin(); it != r.end(); ++it) {
            str.push_back(*it);
        }
        scn::test::detail::print_string(std::basic_string_view<char_type>(str),
                                        os);
    }
}
}  // namespace ranges::detail::subrange_

template <typename CharT>
void PrintTo(const basic_regex_match<CharT>& m, std::ostream* os)
{
    *os << "regex_match{";
    scn::test::detail::print_string(m.get(), os);
#if SCN_REGEX_SUPPORTS_NAMED_CAPTURES
    if (auto name = m.name(); name) {
        *os << ", name: ";
        scn::test::detail::print_string(*name, os);
    }
#endif
    *os << '}';
}

template <typename CharT>
void PrintTo(const basic_regex_matches<CharT>& m, std::ostream* os)
{
    *os << "regex_matches{";
    for (std::size_t i = 0; i < m.size(); ++i) {
        *os << (i == 0 ? "" : ", ") << ::testing::PrintToString(m[i]);
    }
    *os << '}';
}

inline void PrintTo(const scan_error& err, std::ostream* os)
{
    *os << "scan_error{code: " << static_cast<int>(err.code()) << ", msg: \""
        << err.msg() << "\"}";
}

template <typename T, typename E>
void PrintTo(const expected<T, E>& e, std::ostream* os)
{
    if (e) {
        *os << "(success)";
        if constexpr (!std::is_void_v<T>) {
            *os << ' ' << ::testing::PrintToString(*e);
        }
    }
    else {
        *os << "(error) " << ::testing::PrintToString(e.error());
    }
}

template <typename Source, typename... Args>
void PrintTo(const scan_result<Source, Args...>& r, std::ostream* os)
{
    *os << "scan_result{values: " << ::testing::PrintToString(r.values());
    if constexpr (scn::test::detail::has_range_member<
                      scan_result<Source, Args...>>) {
        *os << ", remaining: " << ::testing::PrintToString(r.range());
    }
    *os << '}';
}

template <typename T>
void PrintTo(const scan_expected<T>& e, std::ostream* os)
{
    PrintTo(static_cast<const expected<T, scan_error>&>(e), os);
}

SCN_END_NAMESPACE
}  // namespace scn

namespace scn::test {
MATCHER(Succeeded, negation ? "has an error" : "has a value")
{
    return arg.has_value();
}

MATCHER(Failed, negation ? "has a value" : "has an error")
{
    return !arg.has_value();
}

MATCHER_P(FailedWith,
          code,
          std::string{negation ? "doesn't have" : "has"} +
              " an error with code " + ::testing::PrintToString(code))
{
    return !arg.has_value() && arg.error().code() == code;
}

MATCHER_P2(FailedWithMessage, code, message, "")
{
    if (arg.has_value()) {
        return false;
    }
    *result_listener << "whose message is \"" << arg.error().msg() << '"';
    return arg.error().code() == code &&
           std::string_view{arg.error().msg()} == std::string_view{message};
}

MATCHER(IsEmptyRange, negation ? "isn't empty" : "is empty")
{
    return scn::ranges::begin(arg) == scn::ranges::end(arg);
}

inline std::deque<char> make_non_contiguous(std::string_view input)
{
    return std::deque<char>(input.begin(), input.end());
}

inline std::deque<wchar_t> make_non_contiguous(std::wstring_view input)
{
    return std::deque<wchar_t>(input.begin(), input.end());
}

// Returns a path for a file named `name` in the temporary directory of the test
// run. Meant for creating a `temporary_file_path`.
inline std::string make_temporary_path(std::string_view name)
{
    // Prefixed with the process ID,
    // so that two test runs at the same time don't share the file
#if SCN_WINDOWS
    const int process_id = ::_getpid();
#else
    const auto process_id = ::getpid();
#endif
    return ::testing::TempDir() + std::to_string(process_id) + "_" +
           std::string{name};
}

// Like EXPECT_THAT, for helpers that return an assertion result
template <typename T, typename Matcher>
testing::AssertionResult check_that(const T& value, const Matcher& matcher)
{
    testing::StringMatchResultListener listener;
    if (testing::ExplainMatchResult(matcher, value, &listener)) {
        return testing::AssertionSuccess();
    }
    return testing::AssertionFailure()
           << "Expected: " << testing::DescribeMatcher<const T&>(matcher)
           << "\n  Actual: " << testing::PrintToString(value) << ' '
           << listener.str();
}

namespace detail {
template <typename T, typename Source, typename... Locale>
testing::AssertionResult check_value_from(Source&& source,
                                          std::string_view format,
                                          const T& expected,
                                          std::string_view expected_rest,
                                          const Locale&... loc)
{
    auto result = scn::scan<T>(loc..., source, scn::runtime_format(format));
    if (!result) {
        return testing::AssertionFailure()
               << "Scan failed: " << testing::PrintToString(result.error());
    }
    if (auto value_result = check_that(result->value(), testing::Eq(expected));
        !value_result) {
        return value_result;
    }
    return check_that(std::string(result->begin(), result->end()),
                      testing::Eq(expected_rest));
}

template <typename T, typename Source, typename... Locale>
testing::AssertionResult check_error_from(Source&& source,
                                          std::string_view format,
                                          scn::scan_error::code_t expected,
                                          const Locale&... loc)
{
    return check_that(scn::scan<T>(loc..., source, scn::runtime_format(format)),
                      FailedWith(expected));
}
}  // namespace detail

// Checks that a contiguous and a non-contiguous source give the same result
template <typename T, typename... Locale>
testing::AssertionResult check_value(std::string_view input,
                                     std::string_view format,
                                     const T& expected,
                                     std::string_view expected_rest,
                                     const Locale&... loc)
{
    if (auto result = detail::check_value_from<T>(input, format, expected,
                                                  expected_rest, loc...);
        !result) {
        return result << "\n  Format: " << format << ", input: " << input
                      << ", contiguous source";
    }

    auto source = make_non_contiguous(input);
    if (auto result = detail::check_value_from<T>(source, format, expected,
                                                  expected_rest, loc...);
        !result) {
        return result << "\n  Format: " << format << ", input: " << input
                      << ", non-contiguous source";
    }
    return testing::AssertionSuccess();
}

template <typename T, typename... Locale>
testing::AssertionResult check_error(std::string_view input,
                                     std::string_view format,
                                     scn::scan_error::code_t expected,
                                     const Locale&... loc)
{
    if (auto result =
            detail::check_error_from<T>(input, format, expected, loc...);
        !result) {
        return result << "\n  Format: " << format << ", input: " << input
                      << ", contiguous source";
    }

    auto source = make_non_contiguous(input);
    if (auto result =
            detail::check_error_from<T>(source, format, expected, loc...);
        !result) {
        return result << "\n  Format: " << format << ", input: " << input
                      << ", non-contiguous source";
    }
    return testing::AssertionSuccess();
}
}  // namespace scn::test
