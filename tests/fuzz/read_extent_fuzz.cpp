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

#include "common/fuzz_common.h"

#include "../common/tripwire_source.h"

#if !SCN_DISABLE_CHRONO
#include <scn/chrono.h>
#endif

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <istream>
#include <tuple>

// Checks that a scan reads only as much of its source as it needs:
// the units it consumes, the units that could still extend the match,
// and the unit that ends it.
// A value of a fixed length (e.g., `{:c}`) isn't ended by the next unit,
// so a scan of one must not read the delimiter either.
//
// Each input is a value followed by a delimiter that ends the value.
// The scan is run over a source that holds exactly the value and the delimiter,
// and over a plain string that has one more character after them (the
// baseline). Both must give the same result, and the first must not try to read
// past the end of its data. A scan that did so would wait on a pipe or a
// terminal for input that may never come.
//
// Input layout: the low 7 bits of the first byte select a type and format
// string, and the high bit selects the delimiter. The rest of the input is the
// value text. For a format string with two values, the first byte of the rest
// chooses where to split the text between them.
//
// Set the environment variable `SCN_FUZZ_NO_KNOWN_CAUSES=1` to check reads past
// the data even for the inputs that `known_cause` explains.

namespace scn::fuzz {
using namespace scn::test;

namespace {
// Causes of reads past the data that are known and not yet fixed.
// To stop excusing a cause when it is fixed, delete its enumerator and the
// condition in `known_cause`.
enum known_cause_bit : unsigned {
    // Prefix and keyword matching reads the whole keyword before comparing
    fixed_lookahead = 1,
    // Comparing two buffer iterators reads at both positions
    iterator_compare = 2,
    // The check of the position a custom scanner returns reads one past it
    scanner_position_check = 4,
};

// The value text can be incomplete (e.g., an escaped string without its
// closing quote), and then the scan legitimately needs more data than there
// is. With `needs_success`, reads past the data are checked only if the
// baseline scan succeeds.
enum class trip_check_policy { always, needs_success };

// With `allowed`, the value text can contain whitespace without that ending
// the value, so the whitespace check in `make_text` doesn't reject it.
enum class whitespace_policy { rejected, allowed };

// With `fixed`, the value is complete after a known number of units, and the
// scan must not read past the units it consumes.
enum class value_length { variable, fixed };

struct read_ahead {
    // The length of the longest keyword or prefix that the presentation can
    // match, and the characters it can start with (lowercase)
    std::size_t keyword_length{0};
    const char* keyword_starts{""};
    // The number of units that the presentation reads before it can tell the
    // value apart from a keyword, whatever the value starts with
    std::size_t any_lookahead{0};
};

std::string_view get_strip_sign(std::string_view text)
{
    if (!text.empty() && (text[0] == '-' || text[0] == '+')) {
        text.remove_prefix(1);
    }
    return text;
}

template <typename... Ts>
unsigned known_cause(const read_ahead& ahead, std::string_view text)
{
    static const bool disabled = [] {
        const char* env = std::getenv("SCN_FUZZ_NO_KNOWN_CAUSES");
        return env != nullptr && env[0] == '1';
    }();
    if (disabled) {
        return 0;
    }

    unsigned causes = 0;

    // The value text and the delimiter are shorter than what the presentation
    // reads ahead, or than a keyword the text could start.
    // Only the last value is followed by the end of the data.
    const auto last_value = text.substr(text.find_last_of(' ') + 1);
    const auto stripped = get_strip_sign(last_value);
    if (stripped.size() + 1 < ahead.any_lookahead) {
        causes |= fixed_lookahead;
    }
    if (ahead.keyword_length != 0 &&
        stripped.size() + 1 < ahead.keyword_length && !stripped.empty() &&
        std::strchr(ahead.keyword_starts,
                    std::tolower(static_cast<unsigned char>(stripped[0]))) !=
            nullptr) {
        causes |= fixed_lookahead;
    }

    for (char ch : text) {
        if (static_cast<unsigned char>(ch) >= 0x80) {
            causes |= iterator_compare;
            break;
        }
    }

    if ((std::is_same_v<Ts, std::tm> || ...)) {
        causes |= scanner_position_check;
    }

    return causes;
}

template <typename T>
bool same(const T& a, const T& b)
{
    if constexpr (std::is_arithmetic_v<T>) {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }
    else {
        return a == b;
    }
}

#if !SCN_DISABLE_CHRONO
bool same(const std::tm& a, const std::tm& b)
{
    return a.tm_sec == b.tm_sec && a.tm_min == b.tm_min &&
           a.tm_hour == b.tm_hour && a.tm_mday == b.tm_mday &&
           a.tm_mon == b.tm_mon && a.tm_year == b.tm_year &&
           a.tm_wday == b.tm_wday && a.tm_yday == b.tm_yday &&
           a.tm_isdst == b.tm_isdst;
}
#endif

template <typename... Ts>
bool same(const std::tuple<Ts...>& a, const std::tuple<Ts...>& b)
{
    return std::apply(
        [&](const auto&... lhs) {
            return std::apply(
                [&](const auto&... rhs) { return (same(lhs, rhs) && ...); }, b);
        },
        a);
}

template <typename... Ts>
struct outcome {
    bool ok{false};
    std::tuple<Ts...> values{};
    scan_error::code_t code{};
    // Units consumed from the start of the data, -1 if the scan failed
    long consumed{-1};
    // The number of units the scan pulled from the source, counted from the
    // start of the data
    std::size_t extent{0};
    // The number of attempts to read past the end of the data
    std::size_t trips{0};

    template <typename Result>
    void record(const Result& result)
    {
        if (result) {
            ok = true;
            values = result->values();
        }
        else {
            code = result.error().code();
        }
    }
};

template <typename... Ts, typename Range>
outcome<Ts...> observe_range(Range& range,
                             tripwire_state<char>& state,
                             std::string_view format,
                             bool measure_consumed)
{
    outcome<Ts...> obs;
    auto result = scn::scan<Ts...>(range, scn::runtime_format(format));
    obs.extent = state.extent();
    obs.trips = state.trips();
    obs.record(result);
    if (result && measure_consumed) {
        const auto buffered = result->range()._get_first().size();
        obs.consumed =
            static_cast<long>(state.available().size() - buffered -
                              (state.available().size() - state.position));
    }
    return obs;
}

template <typename... Ts>
outcome<Ts...> observe_baseline(std::string_view format,
                                const std::string& data)
{
    outcome<Ts...> obs;
    std::string_view view{data};
    auto result = scn::scan<Ts...>(view, scn::runtime_format(format));
    obs.record(result);
    if (result) {
        obs.consumed = static_cast<long>(result->begin() - view.begin());
    }
    return obs;
}

#if !SCN_DISABLE_IOSTREAM
template <typename... Ts>
outcome<Ts...> observe_istream(std::string_view format,
                               const std::string& data,
                               bool report_available)
{
    outcome<Ts...> obs;
    tripwire_streambuf<char> buf{data, report_available};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<Ts...>(wrapper, scn::runtime_format(format));
    obs.extent = buf.state().extent();
    obs.trips = buf.state().trips();
    obs.record(result);
    if (result) {
        obs.consumed = static_cast<long>(buf.state().position) -
                       static_cast<long>(wrapper.unsynced().size());
    }
    return obs;
}
#endif  // !SCN_DISABLE_IOSTREAM

// The input of a scan: what `fail` prints to reproduce a failure
struct scan_case {
    std::string_view format;
    std::string_view text;
    char delim;
};

[[noreturn]] void fail(const scan_case& input,
                       std::string_view source,
                       std::string_view what)
{
    std::cerr << "format \"" << input.format << "\", delimiter 0x" << std::hex
              << std::setfill('0') << std::setw(2)
              << static_cast<unsigned>(static_cast<unsigned char>(input.delim))
              << std::dec << std::setfill(' ') << '\n';
    print_hex("text", input.text.data(), input.text.size());
    fuzz_fail(std::string{what} + ": source " + std::string{source});
}

std::string_view outcome_name(bool ok)
{
    if (ok) {
        return "succeeded";
    }
    return "failed";
}

template <typename... Ts>
void check_source(const scan_case& input,
                  std::string_view source,
                  const outcome<Ts...>& baseline,
                  const outcome<Ts...>& observed,
                  bool measured,
                  bool check_trips,
                  unsigned causes,
                  value_length length)
{
    if (baseline.ok != observed.ok) {
        std::cerr << "Baseline " << outcome_name(baseline.ok) << " (error "
                  << static_cast<int>(baseline.code) << ", consumed "
                  << baseline.consumed << "), source "
                  << outcome_name(observed.ok) << " (error "
                  << static_cast<int>(observed.code) << ")\n";
        fail(input, source, "Success differs from the baseline");
    }
    if (baseline.ok) {
        if (!same(baseline.values, observed.values)) {
            fail(input, source, "Value differs from the baseline");
        }
        if (measured && baseline.consumed != observed.consumed) {
            fail(input, source, "Consumed length differs from the baseline");
        }
    }
    else if (baseline.code != observed.code) {
        std::cerr << "Baseline error " << static_cast<int>(baseline.code)
                  << ", source error " << static_cast<int>(observed.code)
                  << '\n';
        fail(input, source, "Error code differs from the baseline");
    }

    if (check_trips && causes == 0 && observed.trips != 0) {
        std::cerr << "Pulled " << observed.extent << " units, "
                  << observed.trips << " reads past the end\n";
        fail(input, source, "Read past the available data");
    }
    if (measured && length == value_length::fixed && baseline.ok &&
        static_cast<long>(observed.extent) > baseline.consumed) {
        std::cerr << "Pulled " << observed.extent << " units, consumed "
                  << baseline.consumed << '\n';
        fail(input, source, "Read past the end of a fixed-length value");
    }
}

template <typename... Ts>
void check_text(std::string_view format,
                std::string_view text,
                char delim,
                const read_ahead& ahead,
                value_length length,
                trip_check_policy trip_check)
{
    const scan_case input{format, text, delim};
    const std::string data = std::string{text} + delim;
    const std::string more = data + "1";

    const auto baseline = observe_baseline<Ts...>(format, more);
    if (baseline.ok && baseline.consumed > static_cast<long>(text.size())) {
        std::cerr << "Baseline consumed " << baseline.consumed << " of "
                  << text.size() << " units\n";
        fail(input, "baseline", "Consumed the delimiter");
    }

    const bool check_trips =
        trip_check == trip_check_policy::always || baseline.ok;
    const auto causes = known_cause<Ts...>(ahead, text);

    {
        tripwire_state<char> state{data};
        lazy_tripwire_view<char> view{state};
        const auto observed = observe_range<Ts...>(view, state, format, true);
        check_source(input, "lazy view", baseline, observed, true, check_trips,
                     causes, length);
    }
    {
        // Eager sources read one past by design, so only the result is
        // checked
        tripwire_state<char> state{data};
        eager_tripwire_view<char> view{state};
        const auto observed = observe_range<Ts...>(view, state, format, false);
        check_source(input, "eager view", baseline, observed, false, false,
                     causes, length);
    }
#if !SCN_DISABLE_IOSTREAM
    for (bool report_available : {true, false}) {
        const auto observed =
            observe_istream<Ts...>(format, data, report_available);
        // `scan_istream` reads all the data that a pipe reports as available,
        // which can't block, so it may read past a fixed-length value
        auto name = "istream unbuffered";
        auto istream_length = length;
        if (report_available) {
            name = "istream pipe";
            istream_length = value_length::variable;
        }
        check_source(input, name, baseline, observed, true, check_trips, causes,
                     istream_length);
    }
#endif
}

// Returns the length in bytes of the whitespace character at the start of the
// text, or 0 if the text doesn't start with one.
std::size_t whitespace_length(std::string_view text)
{
    if (text.empty()) {
        return 0;
    }
    const auto first = scn::impl::is_first_char_space(text);
    if (!first.is_space) {
        return 0;
    }
    return static_cast<std::size_t>(first.iterator - text.begin());
}

bool has_whitespace(std::string_view text)
{
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (whitespace_length(text.substr(i)) != 0) {
            return true;
        }
    }
    return false;
}

bool is_all_whitespace(std::string_view text)
{
    while (!text.empty()) {
        const auto length = whitespace_length(text);
        if (length == 0) {
            return false;
        }
        text.remove_prefix(length);
    }
    return true;
}

// Builds the value text from the bytes after the selector byte.
// Returns `false` if the input can't be used for the case,
// so the case is skipped.
bool make_text(std::string_view rest,
               std::size_t value_count,
               whitespace_policy whitespace,
               std::size_t min_text_length,
               std::string& text)
{
    if (value_count == 2) {
        // The first byte chooses where to split the text, and both values
        // must be non-empty
        if (rest.size() < 3) {
            return false;
        }
        const auto body = rest.substr(1);
        const auto split =
            1 + static_cast<std::size_t>(static_cast<std::uint8_t>(rest[0])) %
                    (body.size() - 1);
        const auto first = body.substr(0, split);
        const auto second = body.substr(split);
        if (whitespace == whitespace_policy::rejected &&
            (has_whitespace(first) || has_whitespace(second))) {
            return false;
        }
        text = std::string{first} + ' ' + std::string{second};
    }
    else {
        text = std::string{rest};
        if (whitespace == whitespace_policy::rejected && has_whitespace(text)) {
            return false;
        }
    }
    if (text.size() < min_text_length) {
        return false;
    }
    // The byte 0x10 is accepted as the digit '0' of a hexfloat prefix by the
    // contiguous scan path only. Remove this when that is fixed.
    if (text.find('\x10') != std::string::npos) {
        return false;
    }
    // A text of only whitespace is skipped: the scan skips it and hits the
    // end of the data, but the baseline goes on to read the extra character,
    // so the two results would differ legitimately.
    return !(whitespace == whitespace_policy::allowed &&
             is_all_whitespace(text));
}

// Texts shorter than `min_text_length` are skipped, because the scan can't
// complete on them (e.g., `{:3c}` needs three characters).
template <typename... Ts>
void run_case(std::string_view format,
              std::string_view rest,
              char delim,
              const read_ahead& ahead = {},
              value_length length = value_length::variable,
              whitespace_policy whitespace = whitespace_policy::rejected,
              std::size_t min_text_length = 0,
              trip_check_policy trip_check = trip_check_policy::always)
{
    static_assert(sizeof...(Ts) <= 2);
    std::string text;
    if (make_text(rest, sizeof...(Ts), whitespace, min_text_length, text)) {
        check_text<Ts...>(format, text, delim, ahead, length, trip_check);
    }
}

void run(const std::uint8_t* data, std::size_t size)
{
    const char delim = (data[0] & 0x80) != 0 ? ' ' : '\n';
    const std::string_view rest{reinterpret_cast<const char*>(data) + 1,
                                size - 1};

    // The seed corpus relies on these numbers: add new cases before `default`,
    // and raise the modulus to the number of cases.
    switch ((data[0] & 0x7f) % 25) {
        case 0:
            return run_case<int>("{}", rest, delim);
        case 1:
            return run_case<int>("{:d}", rest, delim);
        case 2:
            return run_case<int>("{:i}", rest, delim, read_ahead{0, "", 3});
        case 3:
            return run_case<int>("{:x}", rest, delim, read_ahead{0, "", 3});
        case 4:
            return run_case<unsigned>("{}", rest, delim);
        case 5:
            return run_case<unsigned>("{:i}", rest, delim,
                                      read_ahead{0, "", 3});
        case 6:
            return run_case<long long>("{}", rest, delim);
        case 7:
            return run_case<double>("{}", rest, delim, read_ahead{9, "in", 4});
        case 8:
            return run_case<float>("{}", rest, delim, read_ahead{9, "in", 4});
        case 9:
            return run_case<double>("{:a}", rest, delim,
                                    read_ahead{9, "in", 4});
        case 10:
            return run_case<bool>("{}", rest, delim, read_ahead{0, "", 6});
        case 11:
            return run_case<bool>("{:s}", rest, delim, read_ahead{0, "", 6});
        case 12:
            return run_case<bool>("{:i}", rest, delim, read_ahead{2, "0", 0});
        case 13:
            return run_case<char>("{}", rest, delim, {}, value_length::fixed);
        case 14:
            return run_case<char>("{:c}", rest, delim, {}, value_length::fixed,
                                  whitespace_policy::allowed);
        case 15:
            return run_case<std::string>("{}", rest, delim);
        case 16:
            return run_case<std::string>("{:s}", rest, delim);
        case 17:
            return run_case<std::string>("{:3c}", rest, delim, {},
                                         value_length::fixed,
                                         whitespace_policy::allowed, 3);
        case 18:
            return run_case<std::string>("{:[a-z0-9]}", rest, delim);
        case 19:
            return run_case<std::string>("{:[^\n ]}", rest, delim);
        case 20:
            return run_case<std::string>("{:?}", rest, delim, {},
                                         value_length::variable,
                                         whitespace_policy::allowed, 0,
                                         trip_check_policy::needs_success);
        case 21:
            return run_case<char32_t>("{}", rest, delim, {},
                                      value_length::fixed);
        case 22:
#if !SCN_DISABLE_CHRONO
            return run_case<std::tm>("{:%H:%M}", rest, delim);
#else
            return;
#endif
        case 23:
            return run_case<int, int>("{} {}", rest, delim);
        default:
            return run_case<std::string, double>("{} {}", rest, delim,
                                                 read_ahead{9, "in", 4});
    }
}
}  // namespace
}  // namespace scn::fuzz

SCN_FUZZ_ENTRY_SIZED(scn::fuzz::run, 2, scn::fuzz::default_max_input_bytes)
