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

    static const format_list formats{"{}",   "{:a}", "{:e}",
                                     "{:f}", "{:g}", "{:L}"};
    run_formats(inputs, formats, [](auto& source, auto format) {
        run_formats_for_type<float>(source, format);
        run_formats_for_type<double>(source, format);
        run_formats_for_type<long double>(source, format);

#if SCN_HAS_STD_F16
        run_formats_for_type<std::float16_t>(source, format);
#endif
#if SCN_HAS_STD_F32
        run_formats_for_type<std::float32_t>(source, format);
#endif
#if SCN_HAS_STD_F64
        run_formats_for_type<std::float64_t>(source, format);
#endif
#if SCN_HAS_STD_F128
        run_formats_for_type<std::float128_t>(source, format);
#endif
#if SCN_HAS_STD_BF16
        run_formats_for_type<std::bfloat16_t>(source, format);
#endif
    });
}
}  // namespace
}  // namespace scn::fuzz

SCN_FUZZ_ENTRY(scn::fuzz::run)
