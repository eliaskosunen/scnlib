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

#include "test_common.h"

#include <scn/scan.h>
#include <scn/xchar.h>

namespace scn::test {
namespace detail {
template <typename String, typename SourceChar>
struct string_and_source {
    using string_type = String;
    using source_char = SourceChar;
};

using StringSourceTypes =
    ::testing::Types<string_and_source<std::string, char>,
                     string_and_source<std::wstring, wchar_t>,
                     string_and_source<std::string, wchar_t>,
                     string_and_source<std::wstring, char>>;
}  // namespace detail

// Narrow text (UTF-8) together with the same text in wide encoding, so a test
// can use either character type. The one-argument constructor is for ASCII
// text, where the wide text is the narrow text widened character by character.
struct text {
    text(const char* ascii) : narrow(ascii), wide(widen<wchar_t>(ascii)) {}
    text(std::string narrow_text, std::wstring wide_text)
        : narrow(std::move(narrow_text)), wide(std::move(wide_text))
    {
    }

    template <typename CharT>
    std::basic_string<CharT> as() const
    {
        if constexpr (std::is_same_v<CharT, char>) {
            return narrow;
        }
        else {
            return wide;
        }
    }

    std::string narrow;
    std::wstring wide;
};

template <typename Types>
class StringSourceTest : public ::testing::Test {
public:
    using string_type = typename Types::string_type;
    using source_char = typename Types::source_char;
    using string_char = typename string_type::value_type;
    static constexpr bool same_char = std::is_same_v<string_char, source_char>;

    static testing::AssertionResult check_scan(const text& input,
                                               const text& format,
                                               const text& expected,
                                               const text& expected_rest = "")
    {
        const auto source = input.as<source_char>();
        auto result = scn::scan<string_type>(
            source, scn::runtime_format(format.as<source_char>()));
        if (!result) {
            return testing::AssertionFailure()
                   << "Scan failed: " << testing::PrintToString(result.error())
                   << "\n  Format: " << format.narrow
                   << ", input: " << input.narrow;
        }
        if (result->value() != expected.as<string_char>()) {
            return testing::AssertionFailure()
                   << "Expected value: "
                   << testing::PrintToString(expected.as<string_char>())
                   << "\n  Actual: " << testing::PrintToString(result->value())
                   << "\n  Format: " << format.narrow
                   << ", input: " << input.narrow;
        }
        const auto rest = collect(result->range());
        if (rest != expected_rest.as<source_char>()) {
            return testing::AssertionFailure()
                   << "Expected remaining: "
                   << testing::PrintToString(expected_rest.as<source_char>())
                   << "\n  Actual: " << testing::PrintToString(rest)
                   << "\n  Format: " << format.narrow
                   << ", input: " << input.narrow;
        }
        return testing::AssertionSuccess();
    }

    static testing::AssertionResult check_error(const text& input,
                                                const text& format,
                                                scn::scan_error::code_t code)
    {
        const auto source = input.as<source_char>();
        if (auto result = check_that(
                scn::scan<string_type>(
                    source, scn::runtime_format(format.as<source_char>())),
                FailedWith(code));
            !result) {
            return result << "\n  Format: " << format.narrow
                          << ", input: " << input.narrow;
        }
        return testing::AssertionSuccess();
    }
};

TYPED_TEST_SUITE(StringSourceTest, detail::StringSourceTypes);
}  // namespace scn::test
