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

namespace scn::fuzz {
namespace {
void run(const std::uint8_t* data, std::size_t size)
{
    const auto inputs = make_input_views(data, size);

    static const format_list formats{
        "{}",
        "{:s}",
        "{:.64c}",
        "{:64c}",
        "{:.64U}",
        "{:64U}",
        "{:?}",
        "{:[A-Za-z]}",
#if !SCN_DISABLE_REGEX
        "{:/[A-Za-z]+/}",
        "{:/[[:alnum:]]+/}",
        "{:/(.*?)/}",
#endif
    };
    run_formats(inputs, formats, [](auto& source, auto format) {
        using char_type = typename decltype(format)::value_type;
        run_formats_for_type<std::basic_string<char_type>>(source, format);

        if constexpr (scn::ranges::contiguous_range<decltype(source)>) {
            run_formats_for_type<std::basic_string_view<char_type>>(source,
                                                                    format);
        }
    });
}
}  // namespace
}  // namespace scn::fuzz

SCN_FUZZ_ENTRY(scn::fuzz::run)
