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

#include "fuzz_common.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>

namespace scn::fuzz {

void fuzz_fail(std::string_view message)
{
    std::cerr << message << std::endl;
    std::abort();
}

void print_hex(std::string_view label, const void* data, std::size_t size)
{
    std::cerr << label << ':' << std::hex << std::setfill('0');
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        std::cerr << ' ' << std::setw(2) << static_cast<unsigned>(bytes[i]);
    }
    std::cerr << std::dec << std::setfill(' ') << std::endl;
}

input_views make_input_views(const std::uint8_t* data, std::size_t size)
{
    std::string narrow(size, '\0');
    std::memcpy(&narrow[0], data, size);

    std::wstring wcopied{};
    wcopied.reserve(size);
    for (char ch : narrow) {
        wcopied.push_back(static_cast<wchar_t>(ch));
    }

    const auto wreinterpret_size =
        size < sizeof(wchar_t) ? 1 : (size / sizeof(wchar_t));
    std::wstring wreinterpreted(wreinterpret_size, L'\0');
    std::memcpy(wreinterpreted.data(), data,
                std::min(size, wreinterpret_size * sizeof(wchar_t)));

    std::wstring wtranscoded{};
    scn::impl::transcode_to_string(std::string_view{narrow}, wtranscoded);

    return {std::move(narrow), std::move(wcopied), std::move(wreinterpreted),
            std::move(wtranscoded)};
}

}  // namespace scn::fuzz
