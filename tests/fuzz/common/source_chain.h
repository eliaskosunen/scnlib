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

// Runs a script (a sequence of scans over one input) over a source, and records
// what each step did and what is left of the input. The source equivalence
// fuzzer compares these traces between sources.

#include <scn/scan.h>

#include "../../common/source_io.h"

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace scn::test {

// Scans a `T` by calling `scn::scan` with the format "{}" on the context
// range, like the example in the guide. This makes a scan nested in a scan.
template <typename T>
struct wrapped {
    T value{};
};

// Scans a word, and then throws an exception from the scanner
struct thrower {};

}  // namespace scn::test

template <typename T>
struct scn::scanner<scn::test::wrapped<T>, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(scn::test::wrapped<T>& val, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        auto result = scn::scan<T>(ctx.range(), "{}");
        if (!result) {
            return scn::unexpected(result.error());
        }
        val.value = result->value();
        return result->begin();
    }
};

#if SCN_HAS_EXCEPTIONS
template <>
struct scn::scanner<scn::test::thrower, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(scn::test::thrower&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        static_cast<void>(scn::scan<std::string>(ctx.range(), "{}"));
        throw std::runtime_error{"from scanner"};
    }
};
#endif  // SCN_HAS_EXCEPTIONS

namespace scn::test {

enum class step_type {
    integer,
    real,
    word,
    codepoint,
    character,
    // An int and a `wrapped<int>` in one scan, with the format "{} {}"
    nested_pair,
    // A single `wrapped<int>`
    nested_single,
    // A string, a `wrapped<double>`, and a string in one scan, with the
    // format "{} {}{}"
    nested_real,
    throwing
};

struct step_spec {
    step_type type;
    std::string_view format;
};

using step_list = std::vector<step_spec>;

// What a script did: the outcome of each step, and the input left after
// the last step
struct trace {
    std::vector<std::string> steps;
    std::string leftover;
    bool compare_leftover{true};
    bool single_pass{false};
};

inline std::string to_text(int value)
{
    return std::to_string(value);
}
// The text includes the bits of the value, so that values that compare equal
// but differ (-0.0 and 0.0), and values that don't compare equal to themselves
// (NaN), are told apart in a trace
inline std::string to_text(double value)
{
    std::uint64_t bits{};
    std::memcpy(&bits, &value, sizeof(bits));
    std::ostringstream stream;
    stream << std::setprecision(17) << value << '/' << std::hex
           << std::setfill('0') << std::setw(16) << bits;
    return stream.str();
}
inline std::string to_text(const std::string& value)
{
    return "'" + value + "'";
}
inline std::string to_text(char value)
{
    return "char " + std::to_string(static_cast<int>(value));
}
inline std::string to_text(char32_t value)
{
    return "U+" + std::to_string(static_cast<unsigned long>(value));
}
template <typename T>
std::string to_text(const wrapped<T>& value)
{
    return "wrapped " + to_text(value.value);
}
inline std::string to_text(const thrower&)
{
    return "thrower";
}

template <typename Result>
std::string describe(const Result& result)
{
    if (!result) {
        return "error " +
               std::to_string(static_cast<int>(result.error().code()));
    }
    std::string text = "ok";
    std::apply(
        [&text](const auto&... values) {
            ((text += " " + to_text(values)), ...);
        },
        result->values());
    return text;
}

// Runs the steps of a script on a source by scanning each step from
// `result->range()` of the previous step. The first step scans
// the source itself.
template <typename Source>
class range_chain {
public:
    explicit range_chain(Source& source) : m_source(source) {}

    template <typename... Ts>
    std::string scan(std::string_view format)
    {
        if (m_range) {
            return advance<Ts...>(*m_range, format);
        }
        return advance<Ts...>(m_source, format);
    }

    std::string leftover()
    {
        if (m_range) {
            return collect(*m_range);
        }
        return collect(m_source);
    }

private:
    template <typename R>
    using range_after =
        std::decay_t<decltype(scn::scan<int>(std::declval<R&>(),
                                             scn::runtime_format(""))
                                  ->range())>;
    using range_type = range_after<Source>;
    static_assert(std::is_same_v<range_type, range_after<range_type>>);

    template <typename... Ts, typename R>
    std::string advance(R& range, std::string_view format)
    {
        auto result = scn::scan<Ts...>(range, scn::runtime_format(format));
        auto text = describe(result);
        if (result) {
            m_range.reset();
            m_range.emplace(std::move(*result).range());
        }
        return text;
    }

    Source& m_source;
    std::optional<range_type> m_range;
};

template <typename Source>
range_chain(Source&) -> range_chain<Source>;

// Runs the steps of a script on a source that is scanned again for each step,
// like a stream or a file, instead of scanning the ranges of the results.
// `leftover` is called with the source to read what is left of the input.
template <typename Source, typename Leftover>
class source_chain {
public:
    source_chain(Source& source, Leftover leftover)
        : m_source(source), m_leftover(std::move(leftover))
    {
    }

    template <typename... Ts>
    std::string scan(std::string_view format)
    {
        return describe(
            scn::scan<Ts...>(m_source, scn::runtime_format(format)));
    }

    std::string leftover()
    {
        return m_leftover(m_source);
    }

private:
    Source& m_source;
    Leftover m_leftover;
};

template <typename Source, typename Leftover>
source_chain(Source&, Leftover) -> source_chain<Source, Leftover>;

// This is a chain of `if`s instead of a `switch`, because `step_type::throwing`
// is handled only if `SCN_HAS_EXCEPTIONS` is set.
// A `switch` would then cover all enumerators in some configurations and
// not in others, and `-Weverything` rejects both a missing `default` and
// a redundant one.
template <typename Chain>
std::string dispatch_step(Chain& chain, const step_spec& step)
{
    if (step.type == step_type::integer) {
        return chain.template scan<int>(step.format);
    }
    if (step.type == step_type::real) {
        return chain.template scan<double>(step.format);
    }
    if (step.type == step_type::word) {
        return chain.template scan<std::string>(step.format);
    }
    if (step.type == step_type::codepoint) {
        return chain.template scan<char32_t>(step.format);
    }
    if (step.type == step_type::character) {
        return chain.template scan<char>(step.format);
    }
    if (step.type == step_type::nested_pair) {
        return chain.template scan<int, wrapped<int>>(step.format);
    }
    if (step.type == step_type::nested_single) {
        return chain.template scan<wrapped<int>>(step.format);
    }
    if (step.type == step_type::nested_real) {
        return chain.template scan<std::string, wrapped<double>, std::string>(
            step.format);
    }
#if SCN_HAS_EXCEPTIONS
    if (step.type == step_type::throwing) {
        return chain.template scan<thrower>(step.format);
    }
#endif
    return {};
}

template <typename Chain>
std::string run_step(Chain& chain, const step_spec& step)
{
#if SCN_HAS_EXCEPTIONS
    try {
        return dispatch_step(chain, step);
    }
    catch (const std::runtime_error&) {
        return "threw";
    }
#else
    return dispatch_step(chain, step);
#endif  // SCN_HAS_EXCEPTIONS
}

inline bool succeeded(const std::string& outcome)
{
    return outcome.compare(0, 2, "ok") == 0;
}

// A failed scan from an input-only range consumes what it read, so what is
// left of the input can't be compared with the other sources.
// With `single_pass`, the script then stops at its first failed step, and the
// trace's leftover isn't compared.
template <typename Chain>
trace run_script(Chain&& chain, const step_list& steps, bool single_pass)
{
    trace result;
    result.single_pass = single_pass;
    for (const auto& step : steps) {
        result.steps.push_back(run_step(chain, step));
        if (single_pass && !succeeded(result.steps.back())) {
            result.compare_leftover = false;
            return result;
        }
    }
    result.leftover = chain.leftover();
    return result;
}

// Cuts `baseline` to what an input-only range can match. If a step failed,
// that's the steps up to and including the first failed one, without the
// leftover. Any other source is compared with the whole baseline.
inline trace comparable_baseline(const trace& baseline, bool single_pass)
{
    if (!single_pass) {
        return baseline;
    }
    trace result;
    for (const auto& step : baseline.steps) {
        result.steps.push_back(step);
        if (!succeeded(step)) {
            result.compare_leftover = false;
            return result;
        }
    }
    result.leftover = baseline.leftover;
    return result;
}

inline bool traces_match(const trace& expected, const trace& actual)
{
    return expected.steps == actual.steps &&
           (!expected.compare_leftover || expected.leftover == actual.leftover);
}

inline std::string show_trace(const trace& t)
{
    std::string text;
    for (const auto& step : t.steps) {
        text += "  [" + step + "]\n";
    }
    if (t.compare_leftover) {
        text += "  leftover '" + t.leftover + "'\n";
    }
    return text;
}

}  // namespace scn::test
