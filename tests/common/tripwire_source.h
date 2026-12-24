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

// Mock sources for detecting a scan that would wait for input on an interactive
// source. Each source is constructed from the data that is available (what a
// user has typed so far). A read past it would wait for input: the source
// records it and behaves as end of input, so the scan can finish.

#include <scn/scan.h>

#include <algorithm>

#if !SCN_DISABLE_IOSTREAM
#include <streambuf>
#endif

#if defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L
// GCC 16 gives a false -Wnull-dereference in <coroutine> and <generator>
// with optimizations, for any std::generator
SCN_GCC_PUSH
SCN_GCC_IGNORE("-Wnull-dereference")
#include <generator>
SCN_GCC_POP
#define SCN_TEST_HAS_GENERATOR 1
#else
#define SCN_TEST_HAS_GENERATOR 0
#endif  // defined(__cpp_lib_generator) && __cpp_lib_generator >= 202207L

// Clang before 16 can't compile the views of libstdc++'s <ranges>,
// even though __cpp_lib_ranges is defined
#if !SCN_DISABLE_IOSTREAM && SCN_STD >= SCN_STD_20 &&           \
    defined(__cpp_lib_ranges) && __cpp_lib_ranges >= 201911L && \
    !(SCN_STDLIB_GLIBCXX && SCN_CLANG && SCN_CLANG < SCN_COMPILER(16, 0, 0))
#include <ranges>
#define SCN_TEST_HAS_ISTREAM_VIEW 1
#else
#define SCN_TEST_HAS_ISTREAM_VIEW 0
#endif

namespace scn::test {

// The data shared by a tripwire source and its test: the available data, how
// far the source read into it, and how many reads went past it.
template <typename CharT>
class tripwire_state {
public:
    explicit tripwire_state(std::basic_string<CharT> available)
        : m_available(std::move(available))
    {
    }

    const std::basic_string<CharT>& available() const
    {
        return m_available;
    }

    // Records a read of the unit at `index`. Returns `false` if that unit isn't
    // available, so that an interactive source would wait for it.
    bool pull(std::size_t index)
    {
        if (index >= m_available.size()) {
            ++m_trips;
            return false;
        }
        m_extent = (std::max)(m_extent, index + 1);
        return true;
    }

    CharT unit(std::size_t index) const
    {
        return m_available[index];
    }

    bool tripped() const
    {
        return m_trips != 0;
    }
    std::size_t trips() const
    {
        return m_trips;
    }
    // The number of units from the beginning of the data up to the furthest
    // one that was pulled
    std::size_t extent() const
    {
        return m_extent;
    }

    // The number of units that an input-only range has consumed
    std::size_t position{0};

private:
    std::basic_string<CharT> m_available;
    std::size_t m_extent{0};
    std::size_t m_trips{0};
};

#if !SCN_DISABLE_IOSTREAM
// Models a pipe: it reads one unit at a time, and `showmanyc` (and so
// `in_avail`) reports only the data that is available.
// With `report_available == false`, `showmanyc` reports zero instead, like for
// an unbuffered stream.
template <typename CharT>
class tripwire_streambuf : public std::basic_streambuf<CharT> {
    using base = std::basic_streambuf<CharT>;

public:
    using typename base::int_type;
    using typename base::traits_type;

    explicit tripwire_streambuf(std::basic_string<CharT> available,
                                bool report_available = true)
        : m_state(std::move(available)), m_report_available(report_available)
    {
    }

    tripwire_state<CharT>& state()
    {
        return m_state;
    }

protected:
    int_type underflow() override
    {
        if (!m_state.pull(m_state.position)) {
            return traits_type::eof();
        }
        return traits_type::to_int_type(m_state.unit(m_state.position));
    }

    int_type uflow() override
    {
        const auto ch = underflow();
        if (!traits_type::eq_int_type(ch, traits_type::eof())) {
            ++m_state.position;
        }
        return ch;
    }

    std::streamsize showmanyc() override
    {
        if (!m_report_available) {
            return 0;
        }
        return static_cast<std::streamsize>(m_state.available().size() -
                                            m_state.position);
    }

    int_type pbackfail(int_type ch) override
    {
        if (m_state.position == 0) {
            return traits_type::eof();
        }
        const auto prev = m_state.unit(m_state.position - 1);
        if (!traits_type::eq_int_type(ch, traits_type::eof()) &&
            !traits_type::eq(traits_type::to_char_type(ch), prev)) {
            return traits_type::eof();
        }
        --m_state.position;
        return traits_type::to_int_type(prev);
    }

private:
    tripwire_state<CharT> m_state;
    bool m_report_available;
};
#endif  // !SCN_DISABLE_IOSTREAM

// A view whose iterator reads from the state in `operator*`
// and in the comparison with the end, and consumes a unit in
// `operator++`, like `std::istreambuf_iterator`.
template <typename CharT>
class lazy_tripwire_view {
public:
    class iterator {
    public:
        using value_type = CharT;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::input_iterator_tag;
        using iterator_category = std::input_iterator_tag;
        using pointer = void;
        using reference = CharT;

        iterator() = default;
        explicit iterator(tripwire_state<CharT>& state) : m_state(&state) {}

        CharT operator*() const
        {
            if (!m_state->pull(m_state->position)) {
                return CharT{};
            }
            return m_state->unit(m_state->position);
        }

        iterator& operator++()
        {
            ++m_state->position;
            return *this;
        }
        iterator operator++(int)
        {
            auto copy = *this;
            ++*this;
            return copy;
        }

        friend bool operator==(const iterator& it,
                               scn::ranges::default_sentinel_t)
        {
            return !it.m_state->pull(it.m_state->position);
        }
        friend bool operator!=(const iterator& it,
                               scn::ranges::default_sentinel_t s)
        {
            return !(it == s);
        }
        friend bool operator==(scn::ranges::default_sentinel_t s,
                               const iterator& it)
        {
            return it == s;
        }
        friend bool operator!=(scn::ranges::default_sentinel_t s,
                               const iterator& it)
        {
            return !(it == s);
        }

    private:
        tripwire_state<CharT>* m_state{nullptr};
    };

    explicit lazy_tripwire_view(tripwire_state<CharT>& state) : m_state(&state)
    {
    }

    iterator begin()
    {
        return iterator{*m_state};
    }
    scn::ranges::default_sentinel_t end() noexcept
    {
        return {};
    }

private:
    tripwire_state<CharT>* m_state;
};

// A view whose iterator reads from the state when `begin()` creates it and in
// `operator++`, like `std::ranges::istream_view`. The iterator is move-only.
template <typename CharT>
class eager_tripwire_view {
public:
    class iterator {
    public:
        using value_type = CharT;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::input_iterator_tag;

        iterator() = default;
        explicit iterator(tripwire_state<CharT>& state) : m_state(&state)
        {
            read();
        }

        iterator(const iterator&) = delete;
        iterator& operator=(const iterator&) = delete;
        iterator(iterator&&) = default;
        iterator& operator=(iterator&&) = default;
        ~iterator() = default;

        CharT operator*() const
        {
            return *m_current;
        }

        iterator& operator++()
        {
            ++m_state->position;
            read();
            return *this;
        }
        void operator++(int)
        {
            ++*this;
        }

        friend bool operator==(const iterator& it,
                               scn::ranges::default_sentinel_t)
        {
            return !it.m_current.has_value();
        }
        friend bool operator!=(const iterator& it,
                               scn::ranges::default_sentinel_t s)
        {
            return !(it == s);
        }
        friend bool operator==(scn::ranges::default_sentinel_t s,
                               const iterator& it)
        {
            return it == s;
        }
        friend bool operator!=(scn::ranges::default_sentinel_t s,
                               const iterator& it)
        {
            return !(it == s);
        }

    private:
        void read()
        {
            if (m_state->pull(m_state->position)) {
                m_current = m_state->unit(m_state->position);
            }
            else {
                m_current.reset();
            }
        }

        tripwire_state<CharT>* m_state{nullptr};
        std::optional<CharT> m_current{};
    };

    explicit eager_tripwire_view(tripwire_state<CharT>& state) : m_state(&state)
    {
    }

    iterator begin()
    {
        return iterator{*m_state};
    }
    scn::ranges::default_sentinel_t end() noexcept
    {
        return {};
    }

private:
    tripwire_state<CharT>* m_state;
};

#if SCN_TEST_HAS_GENERATOR
// GCC before 15 gives false -Wswitch-default warnings for coroutines
// (GCC bug 109867)
SCN_GCC_PUSH
SCN_GCC_IGNORE("-Wswitch-default")
// A generator that reads a unit from the state each time it is resumed, so it
// reads eagerly like `eager_tripwire_view`.
template <typename CharT>
std::generator<CharT> tripwire_generator(tripwire_state<CharT>& state)
{
    while (true) {
        if (!state.pull(state.position)) {
            co_return;
        }
        const CharT ch = state.unit(state.position);
        co_yield ch;
        ++state.position;
    }
}
SCN_GCC_POP
#endif  // SCN_TEST_HAS_GENERATOR

}  // namespace scn::test
