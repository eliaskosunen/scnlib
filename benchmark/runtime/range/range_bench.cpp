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

#include "source_bench_common.h"

#include <deque>
#include <list>
#include <optional>
#include <string_view>

#if !SCN_DISABLE_IOSTREAM
#include <sstream>
#endif

// Clang before 16 can't compile the views of libstdc++'s <ranges>, even though
// __cpp_lib_ranges is defined, so the std::ranges benchmarks
// are disabled there.
#if SCN_STD >= SCN_STD_20 && defined(__cpp_lib_ranges) && \
    __cpp_lib_ranges >= 201911L &&                        \
    !(SCN_STDLIB_GLIBCXX && SCN_CLANG && SCN_CLANG < SCN_COMPILER(16, 0, 0))
#include <ranges>
#define SCN_BENCH_HAS_STD_RANGES 1
#else
#define SCN_BENCH_HAS_STD_RANGES 0
#endif

#if defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L
// With optimizations, GCC 16 gives a false -Wnull-dereference warning in
// <coroutine> and <generator> for any use of std::generator.
SCN_GCC_PUSH
SCN_GCC_IGNORE("-Wnull-dereference")
#include <generator>
SCN_GCC_POP
#define SCN_BENCH_HAS_GENERATOR 1
#else
#define SCN_BENCH_HAS_GENERATOR 0
#endif  // defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L

namespace {
// Each source type below wraps the benchmark text in one kind of range.
// A source also stores any container or view that its range refers to.
// make() returns a new range at the start of the text, so calling it
// again restarts the input.

struct string_view_source {
    explicit string_view_source(const std::string& t) : text(t) {}
    std::string_view make()
    {
        return text;
    }
    const std::string& text;
};

struct list_source {
    explicit list_source(const std::string& t) : data(t.begin(), t.end()) {}
    std::list<char>& make()
    {
        return data;
    }
    std::list<char> data;
};

struct deque_source {
    explicit deque_source(const std::string& t) : data(t.begin(), t.end()) {}
    std::deque<char>& make()
    {
        return data;
    }
    std::deque<char> data;
};

struct to_input_source {
    explicit to_input_source(std::string_view t) : text(t) {}
    auto make()
    {
        return scn::ranges::views::to_input(text);
    }
    std::string_view text;
};

#if SCN_BENCH_HAS_STD_RANGES
struct always_true {
    bool operator()(char) const noexcept
    {
        return true;
    }
};

struct filter_source {
    explicit filter_source(const std::string& t) : text(t) {}
    auto& make()
    {
        return view.emplace(std::views::filter(text, always_true{}));
    }
    const std::string& text;
    // A filter_view of an lvalue isn't a borrowed range, so make() returns an
    // lvalue reference to this stored view for scn::scan to accept it.
    std::optional<decltype(std::views::filter(SCN_DECLVAL(const std::string&),
                                              always_true{}))>
        view;
};
#endif  // SCN_BENCH_HAS_STD_RANGES

#if SCN_BENCH_HAS_STD_RANGES && !SCN_DISABLE_IOSTREAM
struct istream_source {
    explicit istream_source(const std::string& t) : stream(t) {}
    auto& make()
    {
        stream.clear();
        stream.seekg(0);
        stream >> std::noskipws;
        return view.emplace(stream);
    }
    std::istringstream stream;
    std::optional<std::ranges::istream_view<char>> view;
};
#endif  // SCN_BENCH_HAS_STD_RANGES && !SCN_DISABLE_IOSTREAM

#if SCN_BENCH_HAS_GENERATOR
// GCC before 15 gives false -Wswitch-default warnings for coroutines
// (GCC bug 109867)
SCN_GCC_PUSH
SCN_GCC_IGNORE("-Wswitch-default")
std::generator<char> generate(const std::string& text)
{
    for (char ch : text) {
        co_yield ch;
    }
}
SCN_GCC_POP

struct generator_source {
    explicit generator_source(const std::string& t) : text(t) {}
    std::generator<char>& make()
    {
        return view.emplace(generate(text));
    }
    const std::string& text;
    std::optional<std::generator<char>> view;
};
#endif  // SCN_BENCH_HAS_GENERATOR

// Scans values from source in a loop, each scan continuing from the range
// returned by the previous one. When the input runs out, restarts from the
// beginning of the text, so the benchmark can run for any number of iterations.
template <typename T, typename Source, int N = 1>
void bench_values(benchmark::State& state)
{
    Source source{get_text<T>()};
    auto subr = std::move(*scan_values<T, N>(source.make())).range();
    for (auto _ : state) {
        if (auto result = scan_values<T, N>(subr)) {
            benchmark::DoNotOptimize(result->values());
            subr = std::move(*result).range();
        }
        else if (result.error() == scn::scan_error::end_of_input) {
            subr = std::move(*scan_values<T, N>(source.make())).range();
        }
        else {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T, N>(state);
}

// Scans one int from source, and then iterates over the rest of the
// returned range, to measure the cost of walking the unscanned input.
template <typename Source>
void bench_iterate_rest(benchmark::State& state)
{
    Source source{get_int_text()};
    std::int64_t characters = 0;

    for (auto _ : state) {
        auto result = scn::scan<int>(source.make(), "{}");
        if (!result) {
            state.SkipWithError("Scan error");
            break;
        }
        auto&& range = result->range();
        for (auto it = range.begin(); it != range.end(); ++it) {
            benchmark::DoNotOptimize(*it);
            ++characters;
        }
    }
    state.SetItemsProcessed(characters);
}

BENCHMARK_TEMPLATE(bench_values, int, string_view_source);
BENCHMARK_TEMPLATE(bench_values, std::string, string_view_source);
BENCHMARK_TEMPLATE(bench_values, int, list_source);
BENCHMARK_TEMPLATE(bench_values, std::string, list_source);
BENCHMARK_TEMPLATE(bench_values, int, deque_source);
BENCHMARK_TEMPLATE(bench_values, std::string, deque_source);
BENCHMARK_TEMPLATE(bench_values, int, to_input_source);
BENCHMARK_TEMPLATE(bench_values, std::string, to_input_source);
BENCHMARK_TEMPLATE(bench_values, int, to_input_source, 4);
BENCHMARK_TEMPLATE(bench_values, std::string, to_input_source, 4);
BENCHMARK_TEMPLATE(bench_values, int, list_source, 4);
BENCHMARK_TEMPLATE(bench_values, std::string, list_source, 4);
#if SCN_BENCH_HAS_STD_RANGES
BENCHMARK_TEMPLATE(bench_values, int, filter_source);
BENCHMARK_TEMPLATE(bench_values, std::string, filter_source);
#endif
#if SCN_BENCH_HAS_STD_RANGES && !SCN_DISABLE_IOSTREAM
BENCHMARK_TEMPLATE(bench_values, int, istream_source);
BENCHMARK_TEMPLATE(bench_values, std::string, istream_source);
#endif
#if SCN_BENCH_HAS_GENERATOR
BENCHMARK_TEMPLATE(bench_values, int, generator_source);
BENCHMARK_TEMPLATE(bench_values, std::string, generator_source);
#endif

BENCHMARK_TEMPLATE(bench_iterate_rest, to_input_source);
#if SCN_BENCH_HAS_STD_RANGES && !SCN_DISABLE_IOSTREAM
BENCHMARK_TEMPLATE(bench_iterate_rest, istream_source);
#endif
#if SCN_BENCH_HAS_GENERATOR
BENCHMARK_TEMPLATE(bench_iterate_rest, generator_source);
#endif
}  // namespace
