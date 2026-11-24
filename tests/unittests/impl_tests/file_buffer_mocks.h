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

#include <scn/impl.h>

#include "../../common/source_io.h"

#include <cstddef>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>

namespace scn::test {

enum class mock_seek {
    none,
    correct,
    // Relative seeks report success, but don't move
    relative_doesnt_move,
    // Relative backward seeks report success, but stop one character short
    relative_one_short,
    // Like `relative_one_short`, but seeking to a saved position fails
    relative_one_short_no_restore,
};

// Common state of the mock files. The contents of the file are given as chunks,
// each of which is what one read from the underlying (OS-level) file returns.
struct mock_file_base {
    explicit mock_file_base(std::vector<std::string> chunks) noexcept
        : m_chunks(std::move(chunks))
    {
    }

    static void lock() {}
    static void unlock() {}

    SCN_NODISCARD static bool is_never_readable()
    {
        return false;
    }

    SCN_NODISCARD std::string contents() const
    {
        return std::accumulate(m_chunks.begin(), m_chunks.end(), std::string{});
    }

    // The shortest sequence of whole chunks that starts with `prefix`
    SCN_NODISCARD std::string chunks_covering(const std::string& prefix) const
    {
        std::string result;
        for (const auto& chunk : m_chunks) {
            if (result.size() >= prefix.size()) {
                break;
            }
            result += chunk;
        }
        return result;
    }

    bool fail_all_putbacks{false};
    // How many characters can be put back in a row, without a `read_one` or a
    // seek in between
    std::size_t putback_limit{std::numeric_limits<std::size_t>::max()};
    // Reaching the end of the file is reported as a read error, not as EOF
    bool read_error_at_end{false};
    // How seeking behaves. Seeking to a saved position (`seek_to`) works unless
    // this is `none` or `relative_one_short_no_restore`.
    mock_seek seek{mock_seek::none};

protected:
    // Returns whether `fail_all_putbacks` and `putback_limit` allow another
    // putback. If they do, the putback is counted toward `putback_limit`.
    SCN_NODISCARD bool try_count_putback()
    {
        if (fail_all_putbacks || m_putbacks_in_a_row >= putback_limit) {
            return false;
        }
        ++m_putbacks_in_a_row;
        return true;
    }
    void reset_putback_count()
    {
        m_putbacks_in_a_row = 0;
    }

    SCN_NODISCARD scn::impl::stdio_file_error end_of_file_error() const
    {
        return read_error_at_end ? scn::impl::stdio_file_error::error
                                 : scn::impl::stdio_file_error::eof;
    }

    std::vector<std::string> m_chunks;
    std::size_t m_putbacks_in_a_row{0};
};

// Adds `tell`, `seek_back` and `seek_to` to a mock file.
// `Derived` provides `logical_position`, the number of characters consumed from
// the file, and `set_logical_position`.
template <typename Derived>
struct seekable_mock_file : mock_file_base {
    using mock_file_base::mock_file_base;

    SCN_NODISCARD std::optional<std::size_t> tell() const
    {
        if (seek == mock_seek::none) {
            return std::nullopt;
        }
        return derived().logical_position();
    }

    SCN_NODISCARD std::optional<std::size_t> seek_back(std::ptrdiff_t n)
    {
        const auto count = static_cast<std::size_t>(n);
        const auto current = derived().logical_position();
        if (seek == mock_seek::none || count > current) {
            return std::nullopt;
        }
        const auto requested = current - count;
        if (seek == mock_seek::correct) {
            derived().set_logical_position(requested);
        }
        else if (seek == mock_seek::relative_one_short ||
                 seek == mock_seek::relative_one_short_no_restore) {
            derived().set_logical_position(requested + 1);
        }
        return requested;
    }

    SCN_NODISCARD bool seek_to(std::size_t pos)
    {
        if (seek == mock_seek::none ||
            seek == mock_seek::relative_one_short_no_restore) {
            return false;
        }
        derived().set_logical_position(pos);
        return true;
    }

private:
    Derived& derived()
    {
        return static_cast<Derived&>(*this);
    }
    const Derived& derived() const
    {
        return static_cast<const Derived&>(*this);
    }
};

// A file without a buffer. It's read one character at a time, and putback works
// like `ungetc`: only the previously read character can be put back.
struct unbuffered_mock_file : seekable_mock_file<unbuffered_mock_file> {
    static constexpr bool is_buffered = false;

    explicit unbuffered_mock_file(std::vector<std::string> chunks)
        : seekable_mock_file(std::move(chunks)), m_contents(contents())
    {
    }

    SCN_NODISCARD static bool has_buffering()
    {
        return false;
    }

    SCN_NODISCARD static std::string_view buffer()
    {
        return {};
    }
    [[noreturn]] static void unsafe_advance_n(std::ptrdiff_t)
    {
        SCN_UNREACHABLE;
    }
    [[noreturn]] static bool fill_buffer()
    {
        SCN_UNREACHABLE;
    }
    [[noreturn]] static bool has_error()
    {
        SCN_UNREACHABLE;
    }

    SCN_NODISCARD scn::expected<char, scn::impl::stdio_file_error> read_one()
    {
        if (m_position == m_contents.size()) {
            return scn::unexpected(end_of_file_error());
        }
        ++m_position;
        m_furthest_position = std::max(m_furthest_position, m_position);
        reset_putback_count();
        return m_contents[m_position - 1];
    }

    SCN_NODISCARD bool putback(char ch)
    {
        if (m_position == 0 || m_contents[m_position - 1] != ch ||
            !try_count_putback()) {
            return false;
        }
        --m_position;
        return true;
    }

    SCN_NODISCARD std::string remaining() const
    {
        return m_contents.substr(m_position);
    }

    // The part of the contents that was read at some point, even if some of it
    // was later put back
    SCN_NODISCARD std::string reached() const
    {
        return m_contents.substr(0, m_furthest_position);
    }

    SCN_NODISCARD std::size_t logical_position() const
    {
        return m_position;
    }
    void set_logical_position(std::size_t pos)
    {
        m_position = pos;
        reset_putback_count();
    }

    std::string m_contents;
    std::size_t m_position{0};
    std::size_t m_furthest_position{0};
};

// A file with a buffer, modeled after glibc:
//  - every refill of the buffer gets the next chunk
//  - characters that match what was previously read from the buffer
//    are put back into it
//  - put-back characters that don't match go into a separate backup area,
//    which is read before the main buffer
struct buffered_mock_file : seekable_mock_file<buffered_mock_file> {
    static constexpr bool is_buffered = true;

    using seekable_mock_file::seekable_mock_file;

    SCN_NODISCARD static bool has_buffering()
    {
        return true;
    }

    SCN_NODISCARD std::string_view buffer() const
    {
        if (!m_backup.empty()) {
            return m_backup;
        }
        return std::string_view(m_buffer).substr(m_buffer_position);
    }

    void unsafe_advance_n(std::ptrdiff_t n)
    {
        auto count = static_cast<std::size_t>(n);
        SCN_EXPECT(count <= buffer().size());
        if (!m_backup.empty()) {
            m_backup.erase(0, count);
        }
        else {
            m_buffer_position += count;
        }
    }

    SCN_NODISCARD bool fill_buffer()
    {
        SCN_EXPECT(buffer().empty());
        if (m_next_chunk == m_chunks.size()) {
            return false;
        }
        m_buffer = m_chunks[m_next_chunk++];
        m_buffer_position = 0;
        return !m_buffer.empty() || fill_buffer();
    }

    SCN_NODISCARD bool has_error() const
    {
        return read_error_at_end;
    }

    SCN_NODISCARD scn::expected<char, scn::impl::stdio_file_error> read_one()
    {
        ++read_one_calls;
        if (buffer().empty() && !fill_buffer()) {
            return scn::unexpected(end_of_file_error());
        }
        const auto ch = buffer().front();
        unsafe_advance_n(1);
        reset_putback_count();
        return ch;
    }

    SCN_NODISCARD bool putback(char ch)
    {
        if (!try_count_putback()) {
            return false;
        }
        if (m_backup.empty() && m_buffer_position > 0 &&
            m_buffer[m_buffer_position - 1] == ch) {
            --m_buffer_position;
            return true;
        }
        m_backup.insert(m_backup.begin(), ch);
        return true;
    }

    // Counts calls to `read_one`.
    // The buffered scanning code reads through the buffer, so this stays zero.
    int read_one_calls{0};

    // The whole chunks that have been read from the underlying file so far,
    // even if their contents were later put back
    SCN_NODISCARD std::string reached() const
    {
        return std::accumulate(
            m_chunks.begin(),
            m_chunks.begin() + static_cast<std::ptrdiff_t>(m_next_chunk),
            std::string{});
    }

    SCN_NODISCARD std::string remaining() const
    {
        std::string result{m_backup};
        result.append(m_buffer, m_buffer_position);
        for (auto i = m_next_chunk; i < m_chunks.size(); ++i) {
            result.append(m_chunks[i]);
        }
        return result;
    }

    SCN_NODISCARD std::size_t logical_position() const
    {
        return reached().size() - (m_buffer.size() - m_buffer_position) -
               m_backup.size();
    }
    // Like `fseek`, discards the backup area and the buffer
    void set_logical_position(std::size_t pos)
    {
        m_backup.clear();
        m_buffer.clear();
        m_buffer_position = 0;
        m_next_chunk = 0;
        std::size_t chunk_begin = 0;
        while (m_next_chunk < m_chunks.size() &&
               chunk_begin + m_chunks[m_next_chunk].size() <= pos) {
            chunk_begin += m_chunks[m_next_chunk++].size();
        }
        if (m_next_chunk < m_chunks.size()) {
            m_buffer = m_chunks[m_next_chunk++];
            m_buffer_position = pos - chunk_begin;
        }
        reset_putback_count();
    }

    std::string m_buffer;
    std::size_t m_buffer_position{0};
    std::size_t m_next_chunk{0};
    std::string m_backup;
};

// A scan buffer that reads from `MockFile` through the library's
// `file_buffer_interface`. If syncing can't put all characters back into the
// file, the behavior depends on `HasUnsynced`. If it's true, the characters go
// into `unsynced()`, like with `scan_file`. Otherwise, syncing fails, like
// with a `FILE*`.
template <typename MockFile, bool HasUnsynced = true>
class mock_file_buffer : public scn::detail::basic_scan_buffer<char> {
    using base = scn::detail::basic_scan_buffer<char>;
    using interface = scn::impl::file_buffer_interface<char, MockFile>;

public:
    mock_file_buffer(MockFile& file)
        : base(base::non_contiguous_tag{}), m_file(file)
    {
        interface::construct(m_file, m_source_error);
    }

    ~mock_file_buffer() override
    {
        interface::destruct(m_file);
    }

    mock_file_buffer(const mock_file_buffer&) = delete;
    mock_file_buffer(mock_file_buffer&&) = delete;
    mock_file_buffer& operator=(const mock_file_buffer&) = delete;
    mock_file_buffer& operator=(mock_file_buffer&&) = delete;

    bool do_fill() override
    {
        return interface::fill(m_file, this->m_current_view,
                               this->m_putback_buffer, this->m_source_error,
                               m_latest);
    }

    bool do_sync(std::ptrdiff_t pos) override
    {
        const auto i = interface::sync(m_file, pos, this->m_current_view,
                                       this->m_putback_buffer);
        if constexpr (HasUnsynced) {
            if (i == pos) {
                return true;
            }
            const bool position_known = i != scn::impl::sync_position_unknown;
            scn::detail::set_unsynced_after_sync(
                m_unsynced, pos, position_known ? i : chars_available(),
                m_current_view, m_putback_buffer);
            return position_known;
        }
        else {
            return i == pos;
        }
    }

    std::string& unsynced()
    {
        return m_unsynced;
    }
    const std::string& unsynced() const
    {
        return m_unsynced;
    }

private:
    MockFile& m_file;
    std::string m_unsynced{};
    std::optional<char> m_latest{std::nullopt};
};

template <typename MockFile>
mock_file_buffer(MockFile&) -> mock_file_buffer<MockFile>;

enum class chunking_method {
    by_char,
    by_word,
    by_line,
    by_8bytes,
    by_all,
};

inline std::vector<std::string> chunk_up(const std::string& input,
                                         chunking_method method)
{
    SCN_GCC_PUSH
    SCN_GCC_IGNORE("-Wswitch-default")

    SCN_CLANG_PUSH
    SCN_CLANG_IGNORE("-Wswitch-default")

    switch (method) {
        case chunking_method::by_char: {
            std::vector<std::string> result;
            result.reserve(input.size());
            std::transform(input.begin(), input.end(),
                           std::back_inserter(result),
                           [](char ch) { return std::string{ch}; });
            return result;
        }
        case chunking_method::by_word: {
            std::vector<std::string> result;
            for (std::size_t i = 0; i < input.size();) {
                // A chunk is a word and the whitespace that follows it
                const auto word_end = input.find_first_of(" \n", i);
                auto chunk_end = input.size();
                if (word_end != std::string::npos) {
                    chunk_end = input.find_first_not_of(" \n", word_end);
                    if (chunk_end == std::string::npos) {
                        chunk_end = input.size();
                    }
                }
                result.emplace_back(input.substr(i, chunk_end - i));
                i = chunk_end;
            }
            return result;
        }
        case chunking_method::by_line: {
            std::vector<std::string> result;
            for (std::size_t i = 0; i < input.size();) {
                const auto line_end = input.find('\n', i);
                auto chunk_end = input.size();
                if (line_end != std::string::npos) {
                    chunk_end = line_end + 1;
                }
                result.emplace_back(input.substr(i, chunk_end - i));
                i = chunk_end;
            }
            return result;
        }
        case chunking_method::by_8bytes: {
            std::vector<std::string> result;
            for (std::size_t i = 0; i < input.size();) {
                if (input.size() - i >= 8) {
                    result.emplace_back(input.substr(i, 8));
                    i += 8;
                }
                else {
                    result.emplace_back(input.substr(i));
                    i = input.size();
                }
            }
            return result;
        }
        case chunking_method::by_all:
            return {input};
    }
    std::vector<std::string> result;
    result.reserve(input.size());
    std::transform(input.begin(), input.end(), std::back_inserter(result),
                   [](char ch) { return std::string{ch}; });
    return result;
}

}  // namespace scn::test
