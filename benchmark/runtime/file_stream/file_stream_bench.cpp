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

#include <scn/fwd.h>

// This file benchmarks the deprecated scanning of C FILE* on purpose.
// The warnings are silenced from here on, so this must come before any header
// that uses the deprecated declarations.
SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wdeprecated-declarations")
SCN_MSVC_PUSH
SCN_MSVC_IGNORE(4996)

#if !SCN_DISABLE_IOSTREAM
#include <scn/istream.h>
#endif

#include "source_bench_common.h"

#include "../../../tests/common/source_io.h"

#if !SCN_DISABLE_IOSTREAM
#include <chrono>
#include <sstream>
#endif

namespace {
template <typename T>
int fscanf_value(std::FILE* file)
{
    if constexpr (std::is_same_v<T, int>) {
        int value{};
        const auto ret = std::fscanf(file, "%d", &value);
        benchmark::DoNotOptimize(value);
        return ret;
    }
    else {
        char value[64]{};
        const auto ret = std::fscanf(file, "%63s", value);
        benchmark::DoNotOptimize(value);
        return ret;
    }
}

template <typename T>
void bench_file_fscanf(benchmark::State& state)
{
    const auto file = scn::test::make_temporary_file(get_text<T>());
    if (!file) {
        state.SkipWithError("Could not create a temporary file");
        return;
    }
    for (auto _ : state) {
        const auto ret = fscanf_value<T>(file.get());
        if (ret == EOF) {
            std::rewind(file.get());
        }
        else if (ret != 1) {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T>(state);
}

BENCHMARK_TEMPLATE(bench_file_fscanf, int);
BENCHMARK_TEMPLATE(bench_file_fscanf, std::string);

template <typename T>
void bench_file_scn_cfile(benchmark::State& state)
{
    const auto file = scn::test::make_temporary_file(get_text<T>());
    if (!file) {
        state.SkipWithError("Could not create a temporary file");
        return;
    }
    for (auto _ : state) {
        if (auto result = scan_values<T, 1>(file.get())) {
            benchmark::DoNotOptimize(result->values());
        }
        else if (result.error() == scn::scan_error::end_of_input) {
            std::rewind(file.get());
        }
        else {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T>(state);
}

BENCHMARK_TEMPLATE(bench_file_scn_cfile, int);
BENCHMARK_TEMPLATE(bench_file_scn_cfile, std::string);

template <typename T, int N = 1>
void bench_file_scn_scan_file(benchmark::State& state)
{
    const auto file = scn::test::make_temporary_file(get_text<T>());
    if (!file) {
        state.SkipWithError("Could not create a temporary file");
        return;
    }
    scn::scan_file source{file.get()};
    for (auto _ : state) {
        if (auto result = scan_values<T, N>(source)) {
            benchmark::DoNotOptimize(result->values());
        }
        else if (result.error() == scn::scan_error::end_of_input) {
            std::rewind(file.get());
            source = scn::scan_file{file.get()};
        }
        else {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T, N>(state);
}

BENCHMARK_TEMPLATE(bench_file_scn_scan_file, int);
BENCHMARK_TEMPLATE(bench_file_scn_scan_file, int, 4);
BENCHMARK_TEMPLATE(bench_file_scn_scan_file, std::string);

#if !SCN_DISABLE_IOSTREAM

// The path of a file in the current directory, containing the benchmark input.
// The name is made from the clock, because std::filesystem isn't available on
// GCC 7.
template <typename T>
const std::string& get_path()
{
    static const scn::test::temporary_file_path file{
        "scn_file_stream_bench_" +
            std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()) +
            ".txt",
        get_text<T>()};
    return file.path();
}

template <typename T, typename Stream>
Stream make_stream()
{
    if constexpr (std::is_same_v<Stream, std::ifstream>) {
        return Stream{get_path<T>(), std::ios::binary};
    }
    else {
        return Stream{get_text<T>()};
    }
}

template <typename Stream>
void rewind_stream(Stream& stream)
{
    stream.clear();
    stream.seekg(0);
}

template <typename T, typename Stream>
void bench_stream_extract(benchmark::State& state)
{
    auto stream = make_stream<T, Stream>();
    if (!stream) {
        state.SkipWithError("Failed to open the temporary file");
        return;
    }
    T value{};
    for (auto _ : state) {
        stream >> value;
        benchmark::DoNotOptimize(value);
        if (stream.eof()) {
            rewind_stream(stream);
        }
        else if (stream.fail()) {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T>(state);
}

BENCHMARK_TEMPLATE(bench_stream_extract, int, std::ifstream);
BENCHMARK_TEMPLATE(bench_stream_extract, int, std::istringstream);
BENCHMARK_TEMPLATE(bench_stream_extract, std::string, std::ifstream);
BENCHMARK_TEMPLATE(bench_stream_extract, std::string, std::istringstream);

template <typename T>
void bench_stream_scn_istringstream(benchmark::State& state)
{
    std::istringstream stream{get_text<T>()};
    for (auto _ : state) {
        if (auto result = scan_values<T, 1>(stream)) {
            benchmark::DoNotOptimize(result->values());
        }
        else if (result.error() == scn::scan_error::end_of_input) {
            rewind_stream(stream);
        }
        else {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T>(state);
}

BENCHMARK_TEMPLATE(bench_stream_scn_istringstream, int);
BENCHMARK_TEMPLATE(bench_stream_scn_istringstream, std::string);

template <typename T, typename Stream, int N = 1>
void bench_stream_scn_scan_istream(benchmark::State& state)
{
    auto stream = make_stream<T, Stream>();
    if (!stream) {
        state.SkipWithError("Failed to open the temporary file");
        return;
    }
    scn::scan_istream source{stream};
    for (auto _ : state) {
        if (auto result = scan_values<T, N>(source)) {
            benchmark::DoNotOptimize(result->values());
        }
        else if (result.error() == scn::scan_error::end_of_input) {
            rewind_stream(stream);
            source = scn::scan_istream{stream};
        }
        else {
            state.SkipWithError("Scan error");
            break;
        }
    }
    set_values_processed<T, N>(state);
}

BENCHMARK_TEMPLATE(bench_stream_scn_scan_istream, int, std::ifstream);
BENCHMARK_TEMPLATE(bench_stream_scn_scan_istream, int, std::ifstream, 4);
BENCHMARK_TEMPLATE(bench_stream_scn_scan_istream, int, std::istringstream);
BENCHMARK_TEMPLATE(bench_stream_scn_scan_istream, std::string, std::ifstream);
BENCHMARK_TEMPLATE(bench_stream_scn_scan_istream,
                   std::string,
                   std::istringstream);

#endif  // !SCN_DISABLE_IOSTREAM

}  // namespace
