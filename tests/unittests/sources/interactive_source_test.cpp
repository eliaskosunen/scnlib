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

// The interactive source suite over the sources that don't need a pipe:
// tripwire streams and ranges.

#include "interactive_source_suite.h"

#include "../../common/tripwire_source.h"

#if !SCN_DISABLE_IOSTREAM
#include <scn/istream.h>
#endif

#include <istream>

namespace {

using scn::test::tripwire_state;
using scn::test::widen;

constexpr bool range_extracts_ahead = true;

// Scans an input-only `range` that reads from `state`.
// The units the scan didn't consume are in the buffer of the result and in
// the source. `extracts_ahead` is `true` if the range has already taken its
// current unit out of the source, like `std::ranges::istream_view`.
template <typename... Ts, typename CharT, typename Range, typename Scan>
scan_report<Ts...> scan_range(Range& range,
                              tripwire_state<CharT>& state,
                              Scan scan,
                              bool extracts_ahead = false)
{
    auto result = scan(range);
    scan_report<Ts...> report;
    report.values = values_of(result);
    report.read = state.extent();
    report.read_past_input = state.tripped();
    if (result) {
        const auto available_size = state.available().size();
        const auto buffered = result->range()._get_first().size();
        auto unread = available_size - state.position;
        // The range holds a unit that it has taken out of the source, which
        // still counts as unread (unless the scan tripped)
        if (extracts_ahead && !state.tripped()) {
            ++unread;
        }
        report.consumed = available_size - buffered - unread;
    }
    return report;
}

#if !SCN_DISABLE_IOSTREAM
// `scan_istream` over a streambuf. With `ReportsAvailable`, the streambuf
// reports the available data in `in_avail`, like a pipe, so the scan can read
// it in a chunk, and how far it read can't be told.
template <typename CharT, bool ReportsAvailable>
struct istream_source {
    using char_type = CharT;
    static constexpr bool measures_read = !ReportsAvailable;
    static constexpr bool detects_trips = true;
    static constexpr bool reads_one_unit_more = false;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        scn::test::tripwire_streambuf<CharT> buf{widen<CharT>(input),
                                                 ReportsAvailable};
        std::basic_istream<CharT> stream{&buf};
        scn::basic_scan_istream<CharT> wrapper{stream};
        const auto result = scan(wrapper);
        scan_report<Ts...> report;
        report.values = values_of(result);
        report.read = buf.state().extent();
        report.read_past_input = buf.state().tripped();
        if (result) {
            report.consumed = buf.state().position - wrapper.unsynced().size();
        }
        return report;
    }
};

template <typename CharT>
struct istreambuf_view_source {
    using char_type = CharT;
    static constexpr bool measures_read = true;
    static constexpr bool detects_trips = true;
    // Known issue: the input range buffer advances the source right after
    // reading a unit
    static constexpr bool reads_one_unit_more = true;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        scn::test::tripwire_streambuf<CharT> buf{widen<CharT>(input)};
        auto view = scn::ranges::views::istreambuf(buf);
        return scan_range<Ts...>(view, buf.state(), scan, range_extracts_ahead);
    }
};

#if SCN_TEST_HAS_ISTREAM_VIEW
template <typename CharT>
struct istream_view_source {
    using char_type = CharT;
    static constexpr bool measures_read = true;
    static constexpr bool detects_trips = true;
    // Known issue: the input range buffer advances the source right after
    // reading a unit
    static constexpr bool reads_one_unit_more = true;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        scn::test::tripwire_streambuf<CharT> buf{widen<CharT>(input)};
        std::basic_istream<CharT> stream{&buf};
        stream >> std::noskipws;
        auto view = std::ranges::basic_istream_view<CharT, CharT>(stream);
        return scan_range<Ts...>(view, buf.state(), scan, range_extracts_ahead);
    }
};
#endif  // SCN_TEST_HAS_ISTREAM_VIEW
#endif  // !SCN_DISABLE_IOSTREAM

// An input-only range that reads a unit in `operator++`
template <typename CharT>
struct lazy_view_source {
    using char_type = CharT;
    static constexpr bool measures_read = true;
    static constexpr bool detects_trips = true;
    static constexpr bool reads_one_unit_more = false;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        tripwire_state<CharT> state{widen<CharT>(input)};
        scn::test::lazy_tripwire_view<CharT> view{state};
        return scan_range<Ts...>(view, state, scan);
    }
};

// An input-only range that also reads a unit when `begin()` creates the
// iterator
template <typename CharT>
struct eager_view_source {
    using char_type = CharT;
    static constexpr bool measures_read = true;
    static constexpr bool detects_trips = true;
    // Known issue: the input range buffer advances the source right after
    // reading a unit
    static constexpr bool reads_one_unit_more = true;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        tripwire_state<CharT> state{widen<CharT>(input)};
        scn::test::eager_tripwire_view<CharT> view{state};
        return scan_range<Ts...>(view, state, scan);
    }
};

#if SCN_TEST_HAS_GENERATOR
template <typename CharT>
struct generator_source {
    using char_type = CharT;
    static constexpr bool measures_read = true;
    static constexpr bool detects_trips = true;
    // Known issue: the input range buffer advances the source right after
    // reading a unit
    static constexpr bool reads_one_unit_more = true;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        tripwire_state<CharT> state{widen<CharT>(input)};
        auto view = scn::test::tripwire_generator<CharT>(state);
        return scan_range<Ts...>(view, state, scan);
    }
};
#endif  // SCN_TEST_HAS_GENERATOR

using narrow_sources = testing::Types<
#if !SCN_DISABLE_IOSTREAM
    // `in_avail` reports the data
    istream_source<char, true>,
    // `in_avail` reports zero
    istream_source<char, false>,
    istreambuf_view_source<char>,
#if SCN_TEST_HAS_ISTREAM_VIEW
    istream_view_source<char>,
#endif  // SCN_TEST_HAS_ISTREAM_VIEW
#endif  // !SCN_DISABLE_IOSTREAM
#if SCN_TEST_HAS_GENERATOR
    generator_source<char>,
#endif
    lazy_view_source<char>,
    eager_view_source<char>>;

// A wide character type changes only how the input is widened, so one stream
// and one range are enough
using wide_sources = testing::Types<
#if !SCN_DISABLE_IOSTREAM
    istream_source<wchar_t, true>,
#endif
    lazy_view_source<wchar_t>>;

INSTANTIATE_TYPED_TEST_SUITE_P(Narrow, InteractiveSourceTest, narrow_sources);
INSTANTIATE_TYPED_TEST_SUITE_P(Wide, InteractiveSourceTest, wide_sources);

}  // namespace
