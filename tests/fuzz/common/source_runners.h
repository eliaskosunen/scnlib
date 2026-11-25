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

// Runs a script from source_chain.h over one kind of source, built from the
// input. The `run_*` functions that take the input are the entries of the
// fuzzer's source table, and return nothing if the source can't be created.
//
// The raw `FILE*` runner scans a `FILE*` directly, which is deprecated: the
// including file disables `-Wdeprecated-declarations`.

#pragma once

#include <scn/scan.h>

#if !SCN_DISABLE_IOSTREAM
#include <scn/istream.h>
#endif

#include "../../common/fake_streambufs.h"
#include "../../common/source_io.h"
#include "../../common/tripwire_source.h"
#include "source_chain.h"

#include <deque>
#include <list>
#include <sstream>

namespace scn::test {

template <typename Source>
trace run_range(Source& source, const step_list& steps, bool single_pass)
{
    return run_script(range_chain{source}, steps, single_pass);
}

// Scans a stream or file wrapper again for each step.
// The leftover is the characters that the wrapper has buffered but not scanned,
// followed by what `rest` returns.
template <typename Wrapper, typename Rest>
trace run_wrapper(Wrapper& wrapper, Rest rest, const step_list& steps)
{
    return run_script(
        source_chain{
            wrapper,
            [&rest](Wrapper& w) { return std::string{w.unsynced()} + rest(); }},
        steps, false);
}

template <typename Container>
std::optional<trace> run_container(const std::string& input,
                                   const step_list& steps)
{
    Container source(input.begin(), input.end());
    return run_range(source, steps, false);
}

template <typename View>
std::optional<trace> run_tripwire_view(const std::string& input,
                                       const step_list& steps)
{
    tripwire_state<char> state{input};
    View source{state};
    return run_range(source, steps, true);
}

#if !SCN_DISABLE_IOSTREAM
inline trace run_istream(std::istream& stream, const step_list& steps)
{
    scn::scan_istream source{stream};
    return run_wrapper(source, [&stream] { return read_rest(stream); }, steps);
}

// A `string_streambuf` can't put characters back, so the `scan_istream`
// can't rewind the stream
inline std::optional<trace> run_istream_unbuffered(const std::string& input,
                                                   const step_list& steps)
{
    string_streambuf buf{input};
    std::istream stream{&buf};
    return run_istream(stream, steps);
}

inline std::optional<trace> run_istream_sstream(const std::string& input,
                                                const step_list& steps)
{
    std::istringstream stream{input};
    return run_istream(stream, steps);
}
#endif  // !SCN_DISABLE_IOSTREAM

#if SCN_TEST_HAS_ISTREAM_VIEW
inline std::optional<trace> run_istream_view(const std::string& input,
                                             const step_list& steps)
{
    std::istringstream stream{input};
    stream >> std::noskipws;
    auto source = std::ranges::istream_view<char>(stream);
    return run_range(source, steps, true);
}
#endif

#if SCN_POSIX
inline std::optional<trace> run_cfile_mem(const std::string& input,
                                          const step_list& steps)
{
    std::string storage = input;
    auto file = make_memory_file(storage);
    if (!file) {
        return std::nullopt;
    }
    scn::scan_file source{file.get()};
    return run_wrapper(
        source, [&file] { return read_rest(file.get()); }, steps);
}

// Scans the `FILE*` directly, without wrapping it in a `scan_file`
inline std::optional<trace> run_cfile_raw_mem(const std::string& input,
                                              const step_list& steps)
{
    std::string storage = input;
    auto file = make_memory_file(storage);
    if (!file) {
        return std::nullopt;
    }
    std::FILE* source = file.get();
    return run_script(
        source_chain{source,
                     [&file](std::FILE*) { return read_rest(file.get()); }},
        steps, false);
}
#endif  // SCN_POSIX

}  // namespace scn::test
