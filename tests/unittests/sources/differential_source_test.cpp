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

// The differential source suite over a `std::string_view`, other ranges,
// streams, and files.

// GCC with -Wnoexcept warns about `owning_view<std::string>::size()` when the
// result range of a copyable input range is scanned
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wnoexcept"
#endif

// `cfile_raw_source` scans a raw `std::FILE*`, which is deprecated.
// `scn/fwd.h` comes first, because it defines the macros that silence the
// deprecation warning.
#include <scn/fwd.h>

SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wdeprecated-declarations")

#include "differential_source_suite.h"

#include "../../common/source_io.h"
#include "../../common/tripwire_source.h"

#if !SCN_DISABLE_IOSTREAM
#include <scn/istream.h>
#endif

#include <deque>
#include <forward_list>
#include <list>
#include <optional>
#include <sstream>

namespace {

using scn::test::read_rest;
using scn::test::tripwire_state;

// Scans a range, and continues from `result->range()` after each scan.
// `Storage` owns the input, and has `range()`, which returns the range to scan.
template <typename Storage>
class range_source {
public:
    static constexpr bool single_pass = false;
    static constexpr bool contiguous = false;

    explicit range_source(const std::string& input) : m_storage(input) {}

    range_source(const range_source&) = delete;
    range_source(range_source&&) = delete;
    range_source& operator=(const range_source&) = delete;
    range_source& operator=(range_source&&) = delete;

    bool ok() const
    {
        return true;
    }

    template <typename... Ts>
    scn::scan_expected<std::tuple<Ts...>> scan(std::string_view format)
    {
        if (m_range) {
            return scan_from<Ts...>(*m_range, format);
        }
        return scan_from<Ts...>(m_storage.range(), format);
    }

    std::string rest()
    {
        if (m_range) {
            return scn::test::collect(*m_range);
        }
        return scn::test::collect(m_storage.range());
    }

private:
    template <typename Range>
    using range_after =
        std::decay_t<decltype(scn::scan<int>(std::declval<Range&>(),
                                             scn::runtime_format(""))
                                  ->range())>;
    using storage_range =
        std::remove_reference_t<decltype(std::declval<Storage&>().range())>;
    using range_type = range_after<storage_range>;
    // A scan from the range a scan returns gives a range of the same type, so
    // one `std::optional` can hold it between scans
    static_assert(std::is_same_v<range_type, range_after<range_type>>);

    template <typename... Ts, typename Range>
    scn::scan_expected<std::tuple<Ts...>> scan_from(Range& range,
                                                    std::string_view format)
    {
        auto result = scn::scan<Ts...>(range, scn::runtime_format(format));
        if (!result) {
            return scn::unexpected(result.error());
        }
        std::tuple<Ts...> values = result->values();
        m_range.emplace(std::move(*result).range());
        return scn::scan_expected<std::tuple<Ts...>>{std::move(values)};
    }

    Storage m_storage;
    std::optional<range_type> m_range;
};

// Scans a stream or file wrapper again for each scan.
// `Storage` owns the input, and has `ok()` and `handle()`, which returns what
// the wrapper is made from (a `std::istream&` or a `std::FILE*`).
template <typename Wrapper, typename Storage>
class wrapper_source {
public:
    static constexpr bool single_pass = false;
    static constexpr bool contiguous = false;

    explicit wrapper_source(const std::string& input)
        : m_storage(input), m_wrapper(m_storage.handle())
    {
    }

    wrapper_source(const wrapper_source&) = delete;
    wrapper_source(wrapper_source&&) = delete;
    wrapper_source& operator=(const wrapper_source&) = delete;
    wrapper_source& operator=(wrapper_source&&) = delete;

    bool ok() const
    {
        return m_storage.ok();
    }

    template <typename... Ts>
    scn::scan_expected<std::tuple<Ts...>> scan(std::string_view format)
    {
        auto result = scn::scan<Ts...>(m_wrapper, scn::runtime_format(format));
        if (!result) {
            return scn::unexpected(result.error());
        }
        return result->values();
    }

    std::string rest()
    {
        return std::string{m_wrapper.unsynced()} +
               read_rest(m_storage.handle());
    }

private:
    Storage m_storage;
    Wrapper m_wrapper;
};

class string_view_storage {
public:
    explicit string_view_storage(const std::string& input)
        : m_text(input), m_view(m_text)
    {
    }

    std::string_view& range()
    {
        return m_view;
    }

private:
    std::string m_text;
    std::string_view m_view;
};

template <typename Container>
class container_storage {
public:
    explicit container_storage(const std::string& input)
        : m_container(input.begin(), input.end())
    {
    }

    Container& range()
    {
        return m_container;
    }

private:
    Container m_container;
};

// A range that reads from a `tripwire_state`
template <template <typename> class View>
class tripwire_view_storage {
public:
    explicit tripwire_view_storage(const std::string& input)
        : m_state(input), m_view(m_state)
    {
    }

    View<char>& range()
    {
        return m_view;
    }

private:
    tripwire_state<char> m_state;
    View<char> m_view;
};

struct string_view_source : range_source<string_view_storage> {
    using range_source::range_source;
    static constexpr const char* name = "string_view";
    static constexpr bool contiguous = true;
};

struct deque_source : range_source<container_storage<std::deque<char>>> {
    using range_source::range_source;
    static constexpr const char* name = "deque";
};

struct list_source : range_source<container_storage<std::list<char>>> {
    using range_source::range_source;
    static constexpr const char* name = "list";
};

struct forward_list_source
    : range_source<container_storage<std::forward_list<char>>> {
    using range_source::range_source;
    static constexpr const char* name = "forward_list";
};

// An input-only range that reads a unit in `operator++`
struct lazy_view_source
    : range_source<tripwire_view_storage<scn::test::lazy_tripwire_view>> {
    using range_source::range_source;
    static constexpr const char* name = "lazy_view";
    static constexpr bool single_pass = true;
};

// An input-only range that also reads a unit when `begin()` creates the
// iterator
struct eager_view_source
    : range_source<tripwire_view_storage<scn::test::eager_tripwire_view>> {
    using range_source::range_source;
    static constexpr const char* name = "eager_view";
    static constexpr bool single_pass = true;
};

#if !SCN_DISABLE_IOSTREAM

class istreambuf_view_storage {
public:
    explicit istreambuf_view_storage(const std::string& input)
        : m_buffer(input), m_view(scn::ranges::views::istreambuf(m_buffer))
    {
    }

    auto& range()
    {
        return m_view;
    }

private:
    scn::test::tripwire_streambuf<char> m_buffer;
    decltype(scn::ranges::views::istreambuf(m_buffer)) m_view;
};

struct istreambuf_view_source : range_source<istreambuf_view_storage> {
    using range_source::range_source;
    static constexpr const char* name = "istreambuf_view";
    static constexpr bool single_pass = true;
};

class tripwire_stream_storage {
public:
    explicit tripwire_stream_storage(const std::string& input)
        : m_buffer(input), m_stream(&m_buffer)
    {
    }

    bool ok() const
    {
        return true;
    }

    std::istream& handle()
    {
        return m_stream;
    }

private:
    scn::test::tripwire_streambuf<char> m_buffer;
    std::istream m_stream;
};

class string_stream_storage {
public:
    explicit string_stream_storage(const std::string& input) : m_stream(input)
    {
    }

    bool ok() const
    {
        return true;
    }

    std::istream& handle()
    {
        return m_stream;
    }

private:
    std::istringstream m_stream;
};

struct istream_tripwire_source
    : wrapper_source<scn::scan_istream, tripwire_stream_storage> {
    using wrapper_source::wrapper_source;
    static constexpr const char* name = "istream_tripwire";
};

struct istream_sstream_source
    : wrapper_source<scn::scan_istream, string_stream_storage> {
    using wrapper_source::wrapper_source;
    static constexpr const char* name = "istream_sstream";
};

#endif  // !SCN_DISABLE_IOSTREAM

#if SCN_TEST_HAS_ISTREAM_VIEW

class istream_view_storage {
public:
    explicit istream_view_storage(const std::string& input)
        : m_stream(input), m_view(m_stream)
    {
        m_stream >> std::noskipws;
    }

    std::ranges::istream_view<char>& range()
    {
        return m_view;
    }

private:
    std::istringstream m_stream;
    std::ranges::istream_view<char> m_view;
};

struct istream_view_source : range_source<istream_view_storage> {
    using range_source::range_source;
    static constexpr const char* name = "istream_view";
    static constexpr bool single_pass = true;
};

#endif  // SCN_TEST_HAS_ISTREAM_VIEW

#if SCN_TEST_HAS_GENERATOR

class generator_storage {
public:
    explicit generator_storage(const std::string& input)
        : m_state(input), m_generator(scn::test::tripwire_generator(m_state))
    {
    }

    std::generator<char>& range()
    {
        return m_generator;
    }

private:
    tripwire_state<char> m_state;
    std::generator<char> m_generator;
};

struct generator_source : range_source<generator_storage> {
    using range_source::range_source;
    static constexpr const char* name = "generator";
    static constexpr bool single_pass = true;
};

#endif  // SCN_TEST_HAS_GENERATOR

#if SCN_POSIX || SCN_WINDOWS

class file_storage {
public:
    bool ok() const
    {
        return m_file != nullptr;
    }

    std::FILE* handle()
    {
        return m_file.get();
    }

protected:
    explicit file_storage(scn::test::unique_file file) : m_file(std::move(file))
    {
    }

private:
    scn::test::unique_file m_file;
};

class temporary_file_storage : public file_storage {
public:
    explicit temporary_file_storage(const std::string& input)
        : file_storage(scn::test::make_temporary_file(input))
    {
    }
};

class pipe_storage : public file_storage {
public:
    explicit pipe_storage(const std::string& input)
        : file_storage(open_pipe(input))
    {
    }

private:
    static scn::test::unique_file open_pipe(const std::string& input)
    {
        scn::test::pipe_with_contents pipe{input};
        if (!pipe.valid()) {
            return nullptr;
        }
        return scn::test::open_read_end(pipe.release_read_fd());
    }
};

struct cfile_tmp_source
    : wrapper_source<scn::scan_file, temporary_file_storage> {
    using wrapper_source::wrapper_source;
    static constexpr const char* name = "cfile_tmp";
};

struct cfile_pipe_source : wrapper_source<scn::scan_file, pipe_storage> {
    using wrapper_source::wrapper_source;
    static constexpr const char* name = "cfile_pipe";
};

#endif  // SCN_POSIX || SCN_WINDOWS

#if SCN_POSIX

// A `std::FILE*` scanned directly, without a `scan_file`.
// Not available on Windows, where `ungetc` takes back only one character,
// and a raw `std::FILE*` has no `scan_file` to keep the rest of what a scan
// read ahead.
class cfile_raw_source {
public:
    static constexpr const char* name = "cfile_raw";
    static constexpr bool single_pass = false;
    static constexpr bool contiguous = false;

    explicit cfile_raw_source(const std::string& input) : m_storage(input) {}

    bool ok() const
    {
        return m_storage.ok();
    }

    template <typename... Ts>
    scn::scan_expected<std::tuple<Ts...>> scan(std::string_view format)
    {
        auto result =
            scn::scan<Ts...>(m_storage.handle(), scn::runtime_format(format));
        if (!result) {
            return scn::unexpected(result.error());
        }
        return result->values();
    }

    std::string rest()
    {
        return read_rest(m_storage.handle());
    }

private:
    temporary_file_storage m_storage;
};

#endif  // SCN_POSIX

struct source_name {
    template <typename Source>
    static std::string GetName(int)
    {
        return Source::name;
    }
};

using sources = testing::Types<
#if !SCN_DISABLE_IOSTREAM
    istreambuf_view_source,
    istream_tripwire_source,
    istream_sstream_source,
#endif
#if SCN_TEST_HAS_ISTREAM_VIEW
    istream_view_source,
#endif
#if SCN_TEST_HAS_GENERATOR
    generator_source,
#endif
#if SCN_POSIX || SCN_WINDOWS
    cfile_tmp_source,
    cfile_pipe_source,
#endif
#if SCN_POSIX
    cfile_raw_source,
#endif
    string_view_source,
    deque_source,
    list_source,
    forward_list_source,
    lazy_view_source,
    eager_view_source>;
INSTANTIATE_TYPED_TEST_SUITE_P(Narrow,
                               DifferentialSourceTest,
                               sources,
                               source_name);

}  // namespace

SCN_GCC_COMPAT_POP
