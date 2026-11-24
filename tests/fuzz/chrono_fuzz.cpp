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

#include "common/run_formats.h"

#include <scn/chrono.h>

namespace scn::fuzz {
using namespace scn::test;

namespace {
template <typename Duration>
using sys_time = std::chrono::time_point<std::chrono::system_clock, Duration>;

constexpr auto scan_chrono_types = [](auto& source, auto format) {
    run_formats_for_type<std::tm>(source, format);
    run_formats_for_type<tm_with_tz>(source, format);
    run_formats_for_type<datetime_components>(source, format);
    run_formats_for_type<sys_time<std::chrono::seconds>>(source, format);
    run_formats_for_type<sys_time<std::chrono::milliseconds>>(source, format);
    run_formats_for_type<sys_time<std::chrono::nanoseconds>>(source, format);
    run_formats_for_type<year_month_day>(source, format);
};

// If the input starts with this byte, the rest of it is
// `format string NUL data`. Otherwise, the input is scanned with a fixed set of
// format strings.
constexpr std::uint8_t custom_format_mode = 1;

template <typename CharT>
void run_with_custom_format(std::string_view format, std::string_view data)
{
    // Both as is, and as the contents of a replacement field
    const auto raw_format = widen<CharT>(format);
    const auto field_format =
        widen<CharT>("{:") + raw_format + widen<CharT>("}");
    const std::vector<std::basic_string<CharT>> formats{raw_format,
                                                        field_format};

    run_formats(widen<CharT>(data), formats, scan_chrono_types);
}

void run_with_custom_format(const std::uint8_t* data, std::size_t size)
{
    const std::string_view input{reinterpret_cast<const char*>(data) + 1,
                                 size - 1};
    const auto nul = input.find('\0');
    const auto format = input.substr(0, nul);
    const auto rest = nul == std::string_view::npos ? std::string_view{}
                                                    : input.substr(nul + 1);

    run_with_custom_format<char>(format, rest);
    run_with_custom_format<wchar_t>(format, rest);
}

void run(const std::uint8_t* data, std::size_t size)
{
    if (data[0] == custom_format_mode) {
        run_with_custom_format(data, size);
        return;
    }

    const auto inputs = make_input_views(data, size);

    static const format_list formats{"{:%T}",
                                     "{:%R}",
                                     "{:%D}",
                                     "{:%F}",
                                     "{:%Y-%m-%dT%H:%M:%S%z}",
                                     "{:%F %T}",
                                     "{:%Y-%m-%d %H:%M:%.S}",
                                     "{:%a, %d %b %Y %H:%M:%S}",
                                     "{:L%c}",
                                     "{:%a}",
                                     "{:%b}"};
    run_formats(inputs, formats, scan_chrono_types);
}
}  // namespace
}  // namespace scn::fuzz

SCN_FUZZ_ENTRY(scn::fuzz::run)
