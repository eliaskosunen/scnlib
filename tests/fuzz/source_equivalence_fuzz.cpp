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

// Scanning a raw `FILE*` is deprecated, but is exercised on purpose.
// `scn/fwd.h` comes first, because it defines the macros that silence the
// deprecation warning.
#include <scn/fwd.h>

SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wdeprecated-declarations")

#include "common/fuzz_common.h"

#include "common/source_runners.h"

#include <cstdio>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#if SCN_POSIX
#include <unistd.h>
#endif

// Runs a sequence of 2-4 scans over one input, first over a `std::string_view`
// (the baseline) and then over every other kind of source. The outcome of each
// step, and what is left of the input afterwards, must be the same for all of
// them. Between steps, a range source continues from `result->range()`, and a
// file or stream source is scanned again from where the last step stopped.
// Some of the steps use custom scanners that read `ctx.range()` themselves.
//
// A failed scan from an input-only range consumes what it read, whereas the
// baseline doesn't. Such a run is therefore compared only up to its first
// failed step, and its leftover is compared only if no step failed.
//
// Input layout:
//  - byte 0: the low 7 bits, modulo 3, select the number of steps minus 2.
//    The high bit selects the mode. In the default mode, the steps are run
//    over all the sources. In the other mode, they are run with `scn::input`
//    over `stdin`, which is a pipe holding the data.
//  - bytes 1-4: the index in the step table of each step, modulo the table
//    size. Only as many of these bytes as there are steps are used.
//  - the rest: the data.

namespace scn::fuzz {
using namespace scn::test;

namespace {
constexpr std::size_t header_bytes = 5;

constexpr step_spec step_table[] = {
    {step_type::integer, "{}"},       {step_type::integer, " {}"},
    {step_type::integer, "{:i}"},     {step_type::real, "{}"},
    {step_type::word, "{}"},          {step_type::word, " {}"},
    {step_type::codepoint, "{}"},     {step_type::character, "{}"},
    {step_type::integer, " ,{}"},     {step_type::nested_pair, "{} {}"},
    {step_type::nested_single, "{}"}, {step_type::nested_real, "{} {}{}"},
#if SCN_HAS_EXCEPTIONS
    {step_type::throwing, "{}"},
#endif
};

#if SCN_POSIX
// Reads a source with `scn::input` from `stdin`
class input_chain {
public:
    template <typename... Ts>
    std::string scan(std::string_view format)
    {
        return describe(scn::input<Ts...>(scn::runtime_format(format)));
    }

    std::string leftover()
    {
        auto text = scn::stdin_file()->release_unsynced();
        text += read_rest(stdin);
        return text;
    }
};
#endif  // SCN_POSIX

void check(std::string_view source,
           const std::string& data,
           const step_list& steps,
           const trace& baseline,
           const trace& actual)
{
    const auto expected = comparable_baseline(baseline, actual.single_pass);
    if (traces_match(expected, actual)) {
        return;
    }
    std::string message = std::string{"Source "} + std::string{source} +
                          " differs from the baseline\nsteps:";
    for (const auto& step : steps) {
        message += " \"" + std::string{step.format} + "\"";
    }
    print_hex("data", data.data(), data.size());
    fuzz_fail(message + "\nbaseline:\n" + show_trace(expected) + "actual:\n" +
              show_trace(actual));
}

#if SCN_POSIX
// Sets stdin to the read end of a pipe holding `data`
bool install_stdin_pipe(const std::string& data)
{
    pipe_with_contents pipe{data};
    if (!pipe.valid()) {
        return false;
    }
    const int read_fd = pipe.release_read_fd();
    if (read_fd != 0) {
        // Make file descriptor 0 (the one `stdin` wraps) refer to the pipe
        ::dup2(read_fd, 0);
        ::close(read_fd);
    }
    // Clear the end-of-file and error flags that the previous pipe left
    std::clearerr(stdin);
    return true;
}

void run_pipe(const std::string& data,
              const step_list& steps,
              const trace& baseline)
{
    // Drop the characters that the previous iteration left in the stdin buffer
    scn::stdin_file()->release_unsynced();
    if (!install_stdin_pipe(data)) {
        return;
    }
    const auto actual = run_script(input_chain{}, steps, true);
    // The script reads the leftover input only if every step succeeded.
    // Drain it otherwise, so that it doesn't leak into the next
    // fuzzer iteration.
    if (!actual.compare_leftover) {
        input_chain{}.leftover();
    }
    std::clearerr(stdin);
    check("input over a pipe", data, steps, baseline, actual);
}
#endif  // SCN_POSIX

struct fuzzed_source {
    std::string_view name;
    std::optional<trace> (*run)(const std::string& input,
                                const step_list& steps);
};

constexpr fuzzed_source fuzzed_sources[] = {
    {"deque", run_container<std::deque<char>>},
    {"list", run_container<std::list<char>>},
    {"lazy view", run_tripwire_view<lazy_tripwire_view<char>>},
    {"eager view", run_tripwire_view<eager_tripwire_view<char>>},
#if SCN_TEST_HAS_ISTREAM_VIEW
    {"istream view", run_istream_view},
#endif
#if !SCN_DISABLE_IOSTREAM
    {"istringstream", run_istream_sstream},
    {"unbuffered stream", run_istream_unbuffered},
#endif
#if SCN_POSIX
    {"scan_file over fmemopen", run_cfile_mem},
    {"FILE* over fmemopen", run_cfile_raw_mem},
#endif
};

void run_sources(const std::string& data,
                 const step_list& steps,
                 const trace& baseline)
{
    for (const auto& source : fuzzed_sources) {
        const auto actual = source.run(data, steps);
        if (actual) {
            check(source.name, data, steps, baseline, *actual);
        }
    }
}

void run(const std::uint8_t* bytes, std::size_t size)
{
    const std::size_t step_count = 2 + (bytes[0] & 0x7fu) % 3;
    const bool pipe_mode = (bytes[0] & 0x80) != 0;

    step_list steps;
    for (std::size_t i = 0; i < step_count; ++i) {
        steps.push_back(step_table[bytes[1 + i] % std::size(step_table)]);
    }
    const std::string data{reinterpret_cast<const char*>(bytes) + header_bytes,
                           size - header_bytes};

    std::string_view source{data};
    const auto baseline = run_script(range_chain{source}, steps, false);

    if (pipe_mode) {
#if SCN_POSIX
        run_pipe(data, steps, baseline);
#endif
        return;
    }
    run_sources(data, steps, baseline);
}
}  // namespace
}  // namespace scn::fuzz

SCN_FUZZ_ENTRY_SIZED(scn::fuzz::run,
                     scn::fuzz::header_bytes,
                     scn::fuzz::default_max_input_bytes)

SCN_GCC_COMPAT_POP
