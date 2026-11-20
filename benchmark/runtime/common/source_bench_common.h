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

#include "benchmark_common.h"

#include <scn/scan.h>

#include <random>

constexpr int source_value_count = 100000;

inline const std::string& get_int_text()
{
    static const std::string text = [] {
        std::mt19937 rng{42};
        std::uniform_int_distribution<int> dist{-999999, 999999};
        std::string result;
        for (int i = 0; i < source_value_count; ++i) {
            result += std::to_string(dist(rng));
            result += ' ';
        }
        return result;
    }();
    return text;
}

inline const std::string& get_word_text()
{
    static const std::string text = [] {
        std::mt19937 rng{43};
        std::uniform_int_distribution<int> length{3, 9};
        std::uniform_int_distribution<int> letter{'a', 'z'};
        std::string result;
        for (int i = 0; i < source_value_count; ++i) {
            for (int j = length(rng); j > 0; --j) {
                result += static_cast<char>(letter(rng));
            }
            result += ' ';
        }
        return result;
    }();
    return text;
}

// Returns the benchmark input: whitespace-separated values of type T, which is
// either int or std::string.
template <typename T>
const std::string& get_text()
{
    if constexpr (std::is_same_v<T, int>) {
        return get_int_text();
    }
    else {
        return get_word_text();
    }
}

// Scans N values (1 or 4) of type T from input, separated by spaces.
template <typename T, int N, typename Input>
auto scan_values(Input&& input)
{
    if constexpr (N == 1) {
        return scn::scan<T>(SCN_FWD(input), "{}");
    }
    else {
        static_assert(N == 4);
        return scn::scan<T, T, T, T>(SCN_FWD(input), "{} {} {} {}");
    }
}

// Reports items and bytes per second, for a benchmark where each iteration
// scanned N values of type T. The bytes are the average size of one value
// in the text.
template <typename T, int N = 1>
void set_values_processed(benchmark::State& state)
{
    const std::int64_t values = state.iterations() * N;
    state.SetItemsProcessed(values);
    state.SetBytesProcessed(values *
                            static_cast<std::int64_t>(get_text<T>().size()) /
                            source_value_count);
}
