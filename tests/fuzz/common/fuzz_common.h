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

#include <scn/impl.h>
#include <scn/istream.h>
#include <scn/scan.h>
#include <scn/xchar.h>

#include "../../common/source_io.h"
#include "../../common/widen.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace scn::fuzz {

inline constexpr std::size_t default_max_input_bytes = 4096;

// Prints the message to stderr and aborts, so that the fuzzer reports a crash.
[[noreturn]] void fuzz_fail(std::string_view message);

// Prints the bytes as hex to stderr, for including the input in a failure.
void print_hex(std::string_view label, const void* data, std::size_t size);

constexpr bool size_in_range(std::size_t size,
                             std::size_t min_bytes,
                             std::size_t max_bytes)
{
    return size >= min_bytes && size <= max_bytes;
}

struct input_views {
    std::string narrow;
    // Each byte widened to a `wchar_t`
    std::wstring wide_copied;
    // The bytes copied as they are into a buffer of `wchar_t`
    std::wstring wide_reinterpreted;
    // `narrow` transcoded to UTF-16 or UTF-32, whichever `wchar_t` uses.
    // Empty if `narrow` is invalid UTF-8.
    std::wstring wide_transcoded;
};

input_views make_input_views(const std::uint8_t* data, std::size_t size);

}  // namespace scn::fuzz

// Defines `LLVMFuzzerTestOneInput`, calling `run(data, size)` for the inputs
// with `min_bytes <= size <= max_bytes`.
#define SCN_FUZZ_ENTRY_SIZED(run, min_bytes, max_bytes)             \
    extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, \
                                          std::size_t size)         \
    {                                                               \
        if (scn::fuzz::size_in_range(size, min_bytes, max_bytes)) { \
            run(data, size);                                        \
        }                                                           \
        return 0;                                                   \
    }

// Like `SCN_FUZZ_ENTRY_SIZED`, for non-empty inputs of
// at most `default_max_input_bytes`.
#define SCN_FUZZ_ENTRY(run) \
    SCN_FUZZ_ENTRY_SIZED(run, 1, scn::fuzz::default_max_input_bytes)
