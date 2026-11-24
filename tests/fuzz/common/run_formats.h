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

#include "fuzz_common.h"

#include <deque>
#include <initializer_list>
#include <sstream>
#include <vector>

namespace scn::fuzz {

inline constexpr const char* default_narrow_format_string = "{}";
inline constexpr const wchar_t* default_wide_format_string = L"{}";

template <typename CharT>
constexpr auto get_default_format_string()
{
    if constexpr (std::is_same_v<CharT, char>) {
        return default_narrow_format_string;
    }
    else {
        return default_wide_format_string;
    }
}

// A scan that returns an empty string doesn't advance the source
template <typename T, typename CharT, typename Result>
bool is_empty_string(const Result& result)
{
    if constexpr (std::is_same_v<detail::remove_cvref_t<T>,
                                 std::basic_string<CharT>> ||
                  std::is_same_v<detail::remove_cvref_t<T>,
                                 std::basic_string_view<CharT>>) {
        return result->value().empty();
    }
    else {
        return false;
    }
}

template <typename T,
          typename Source,
          typename CharT,
          std::enable_if_t<scn::ranges::forward_range<Source>>* = nullptr>
void run_formats_for_type(Source&& source,
                          std::basic_string_view<CharT> format_string)
{
    auto do_basic_run = [&](auto&& scan) {
        auto it = scn::ranges::begin(source);

        while (true) {
            if constexpr (scn::ranges::random_access_range<Source>) {
                SCN_EXPECT(it <= scn::ranges::end(source));
            }

            auto result = scan(it);
            if (!result) {
                break;
            }
            if (is_empty_string<T, CharT>(result)) {
                break;
            }

            it = result->begin();
        }
    };

    // Regular scan
    do_basic_run([&](auto it) {
        return scn::scan<T>(scn::ranges::subrange{it, scn::ranges::end(source)},
                            scn::runtime_format(format_string));
    });

    // scan localized
    do_basic_run([&](auto it) {
        return scn::scan<T>(std::locale::classic(),
                            scn::ranges::subrange{it, scn::ranges::end(source)},
                            scn::runtime_format(format_string));
    });

    // scan_value
    if (format_string == get_default_format_string<CharT>()) {
        do_basic_run([&](auto it) {
            return scn::scan_value<T>(
                scn::ranges::subrange{it, scn::ranges::end(source)});
        });
    }
}

template <typename T,
          typename Source,
          typename CharT,
          std::enable_if_t<scn::ranges::input_range<Source> &&
                           !scn::ranges::forward_range<Source>>* = nullptr>
void run_formats_for_type(Source&& source,
                          std::basic_string_view<CharT> format_string)
{
    CharT null_ch{};
    auto first_result = scn::scan<>(source, scn::runtime_format(&null_ch));
    auto range = std::move(first_result->range());

    while (true) {
        auto result = scn::scan<T>(range, scn::runtime_format(format_string));
        if (!result) {
            break;
        }
        if (is_empty_string<T, CharT>(result)) {
            break;
        }
        range = std::move(result->range());
    }
}

template <typename T,
          typename Source,
          typename CharT,
          std::enable_if_t<!scn::ranges::range<Source>>* = nullptr>
void run_formats_for_type(Source&& source,
                          std::basic_string_view<CharT> format_string)
{
    while (true) {
        auto result = scn::scan<T>(source, scn::runtime_format(format_string));
        if (!result) {
            break;
        }
        if (is_empty_string<T, CharT>(result)) {
            break;
        }
    }
}

// A list of format strings, given as narrow ASCII literals, and their wide
// copies
class format_list {
public:
    format_list(std::initializer_list<std::string_view> formats)
    {
        for (auto format : formats) {
            m_narrow.emplace_back(format);
            m_wide.push_back(scn::test::widen<wchar_t>(format));
        }
    }

    template <typename CharT>
    const std::vector<std::basic_string<CharT>>& get() const
    {
        if constexpr (std::is_same_v<CharT, char>) {
            return m_narrow;
        }
        else {
            return m_wide;
        }
    }

private:
    std::vector<std::string> m_narrow;
    std::vector<std::wstring> m_wide;
};

// Calls `callback(source, format)` for every format and source,
// with the formats in the outer loop.
template <typename CharT, typename Callback>
void run_formats(const std::basic_string<CharT>& data,
                 const std::vector<std::basic_string<CharT>>& formats,
                 Callback&& callback)
{
    std::deque<CharT> deque(data.begin(), data.end());

    // Files are only scanned as `char`
    scn::test::unique_file file;
    if constexpr (std::is_same_v<CharT, char>) {
        file = scn::test::make_temporary_file(data);
        SCN_ENSURE(file != nullptr);
    }

    for (const auto& format_string : formats) {
        const std::basic_string_view<CharT> format{format_string};

        callback(data, format);

        callback(deque, format);

        {
            auto input = scn::ranges::views::to_input(data);
            callback(input, format);
        }

        {
            auto stream = std::basic_istringstream<CharT>{data};
            callback(stream, format);
        }

        if constexpr (std::is_same_v<CharT, char>) {
            // Earlier callbacks have read the file, so start from the beginning
            std::rewind(file.get());
            scn::scan_file scanned_file{file.get()};
            callback(scanned_file, format);
        }
    }
}

// Calls `callback(view)` with an lvalue of each view of the input
template <typename Views, typename Callback>
void for_each_input_view(Views& inputs, Callback&& callback)
{
    callback(inputs.narrow);
    callback(inputs.wide_copied);
    callback(inputs.wide_reinterpreted);
    if (!inputs.wide_transcoded.empty()) {
        callback(inputs.wide_transcoded);
    }
}

// Runs the formats of the list on every view of the input
template <typename Callback>
void run_formats(const input_views& inputs,
                 const format_list& formats,
                 Callback&& callback)
{
    for_each_input_view(inputs, [&](const auto& view) {
        using char_type = typename std::decay_t<decltype(view)>::value_type;
        run_formats(view, formats.get<char_type>(), callback);
    });
}

}  // namespace scn::fuzz
