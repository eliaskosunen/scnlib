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

#include <scn/fwd.h>

#if !SCN_DISABLE_IOSTREAM

#include <scn/istream.h>

#include "source_io.h"

#include <cwchar>
#include <locale>
#include <stdexcept>
#include <streambuf>

// The unit tests disable this warning for the whole build, but the fuzzers
// don't, so it's ignored here.
SCN_CLANG_PUSH
SCN_CLANG_IGNORE("-Wweak-vtables")

namespace scn::test {
// A streambuf over a string with only the bare minimum of functions.
// It has no get area, so it doesn't support putback.
class string_streambuf : public std::streambuf {
public:
    explicit string_streambuf(std::string data) : m_data(std::move(data)) {}

protected:
    int_type underflow() override
    {
        if (m_pos == m_data.size()) {
            return traits_type::eof();
        }
        return traits_type::to_int_type(m_data[m_pos]);
    }
    int_type uflow() override
    {
        auto ch = underflow();
        if (!traits_type::eq_int_type(ch, traits_type::eof())) {
            ++m_pos;
        }
        return ch;
    }

    std::string m_data;
    std::size_t m_pos{0};
};

// A `string_streambuf` whose `showmanyc` returns `available`
class unbuffered_streambuf : public string_streambuf {
public:
    explicit unbuffered_streambuf(std::string data,
                                  std::streamsize available = 0)
        : string_streambuf(std::move(data)), m_available(available)
    {
    }

private:
    std::streamsize showmanyc() override
    {
        return m_available;
    }

    std::streamsize m_available;
};

// Records the furthest position `underflow` was called at, i.e., how far the
// stream tried to read
class tracking_streambuf : public unbuffered_streambuf {
public:
    using unbuffered_streambuf::unbuffered_streambuf;

    std::size_t furthest_read() const
    {
        return m_furthest;
    }

private:
    int_type underflow() override
    {
        m_furthest = std::max(m_furthest, m_pos);
        return unbuffered_streambuf::underflow();
    }

    std::size_t m_furthest{0};
};

// Claims through `showmanyc` that `available` characters (100 by default) can
// be read without blocking, which is more than the contents have
class overpromising_streambuf : public string_streambuf {
public:
    explicit overpromising_streambuf(std::string data,
                                     std::streamsize available = 100)
        : string_streambuf(std::move(data)), m_available(available)
    {
    }

protected:
    std::streamsize showmanyc() override
    {
        return m_available;
    }
    std::streamsize xsgetn(char* s, std::streamsize n) override
    {
        const auto count =
            std::min(static_cast<std::size_t>(n), m_data.size() - m_pos);
        std::copy_n(m_data.data() + m_pos, count, s);
        m_pos += count;
        return static_cast<std::streamsize>(count);
    }

private:
    std::streamsize m_available;
};

// Like `overpromising_streambuf`, but `xsgetn` never reads anything, so a bulk
// read gets nothing even though characters were promised
class no_bulk_read_streambuf : public overpromising_streambuf {
public:
    explicit no_bulk_read_streambuf(std::string data)
        : overpromising_streambuf(std::move(data))
    {
    }

private:
    std::streamsize xsgetn(char*, std::streamsize) override
    {
        return 0;
    }
};

// Has no get area, so putting a character back goes through `pbackfail`.
// That fails until `putback_budget` is above zero, and each successful putback
// uses up one unit of it.
class gated_putback_streambuf : public unbuffered_streambuf {
public:
    using unbuffered_streambuf::unbuffered_streambuf;

    std::size_t putback_budget{0};

private:
    int_type pbackfail(int_type ch) override
    {
        if (putback_budget == 0 || m_pos == 0) {
            return traits_type::eof();
        }
        if (!traits_type::eq_int_type(ch, traits_type::eof()) &&
            !traits_type::eq(traits_type::to_char_type(ch),
                             m_data[m_pos - 1])) {
            return traits_type::eof();
        }
        --putback_budget;
        --m_pos;
        return traits_type::to_int_type(m_data[m_pos]);
    }
};

// Reads its contents through a get area of at most `chunk_size` characters.
// Like libc++'s `filebuf`, only `putback_limit` characters before the get area
// can be put back after a refill. This also applies at the end of the contents.
template <typename CharT>
class limited_putback_streambuf : public std::basic_streambuf<CharT> {
    using base = std::basic_streambuf<CharT>;

public:
    using typename base::int_type;
    using typename base::off_type;
    using typename base::pos_type;
    using typename base::traits_type;

    limited_putback_streambuf(std::basic_string<CharT> data,
                              std::size_t putback_limit,
                              seek_behavior seek,
                              std::size_t chunk_size = 4096)
        : m_data(std::move(data)),
          m_putback_limit(putback_limit),
          m_chunk_size(chunk_size),
          m_seek(seek)
    {
        set_position(0);
    }

    int seekoff_calls{0};
    // If true, `seekpos` fails
    bool seekpos_fails{false};

protected:
    int_type underflow() override
    {
        const auto pos = position();
        const auto begin = pos - std::min(pos, m_putback_limit);
        const auto end = std::min(m_data.size(), pos + m_chunk_size);
        this->setg(m_data.data() + begin, m_data.data() + pos,
                   m_data.data() + end);
        if (pos == m_data.size()) {
            return traits_type::eof();
        }
        return traits_type::to_int_type(m_data[pos]);
    }

    pos_type seekoff(off_type off,
                     std::ios_base::seekdir dir,
                     std::ios_base::openmode which) override
    {
        ++seekoff_calls;
        if (m_seek == seek_behavior::none || dir != std::ios_base::cur ||
            (which & std::ios_base::in) == 0) {
            return pos_type(off_type(-1));
        }
        const auto current = static_cast<off_type>(position());
        const auto requested = current + off;
        if (requested < 0 || requested > static_cast<off_type>(m_data.size())) {
            return pos_type(off_type(-1));
        }
        auto actual = requested;
        if (m_seek == seek_behavior::relative_doesnt_move) {
            actual = current;
        }
        else if (m_seek == seek_behavior::relative_one_short && off < 0) {
            actual = requested + 1;
        }
        set_position(static_cast<std::size_t>(actual));
        return pos_type(requested);
    }

    pos_type seekpos(pos_type pos, std::ios_base::openmode which) override
    {
        const auto offset = static_cast<off_type>(pos);
        if (seekpos_fails || m_seek == seek_behavior::none ||
            (which & std::ios_base::in) == 0 || offset < 0 ||
            offset > static_cast<off_type>(m_data.size())) {
            return pos_type(off_type(-1));
        }
        set_position(static_cast<std::size_t>(offset));
        return pos;
    }

private:
    std::size_t position() const
    {
        return static_cast<std::size_t>(this->gptr() - m_data.data());
    }
    void set_position(std::size_t pos)
    {
        auto* ptr = m_data.data() + pos;
        this->setg(ptr, ptr, ptr);
    }

    std::basic_string<CharT> m_data;
    std::size_t m_putback_limit;
    std::size_t m_chunk_size;
    seek_behavior m_seek;
};

#if SCN_HAS_EXCEPTIONS
// Has no get area, and throws from the calls named by its members.
// `showmanyc` reports 100 characters unless given another count, so that bulk
// reads are attempted.
class throwing_streambuf : public overpromising_streambuf {
public:
    using overpromising_streambuf::overpromising_streambuf;

    // For the members below that count characters: never throw
    static constexpr std::size_t never = static_cast<std::size_t>(-1);

    // `underflow` and `uflow` throw once this many characters have been read
    std::size_t throw_from_underflow_at{never};
    std::size_t throw_from_uflow_at{never};
    bool throw_from_xsgetn{false};

    void stop_throwing()
    {
        throw_from_underflow_at = never;
        throw_from_uflow_at = never;
        throw_from_xsgetn = false;
    }

protected:
    int_type underflow() override
    {
        if (m_pos >= throw_from_underflow_at) {
            throw std::runtime_error{"from underflow"};
        }
        return overpromising_streambuf::underflow();
    }

    int_type uflow() override
    {
        if (m_pos >= throw_from_uflow_at) {
            throw std::runtime_error{"from uflow"};
        }
        return overpromising_streambuf::uflow();
    }

    std::streamsize xsgetn(char* s, std::streamsize n) override
    {
        if (throw_from_xsgetn) {
            throw std::runtime_error{"from xsgetn"};
        }
        return overpromising_streambuf::xsgetn(s, n);
    }
};
#endif  // SCN_HAS_EXCEPTIONS

// `xsgetn` returns the number of characters read plus `extra`, which is out of
// range unless `extra` is zero. `showmanyc` reports exactly the contents, so a
// count clamped to the request is still valid.
class bad_count_streambuf : public unbuffered_streambuf {
public:
    bad_count_streambuf(std::string data, std::streamsize extra)
        : unbuffered_streambuf(data, static_cast<std::streamsize>(data.size())),
          m_extra(extra)
    {
    }

protected:
    std::streamsize xsgetn(char* s, std::streamsize n) override
    {
        // A negative count is reported without reading anything
        if (m_extra < 0) {
            return m_extra;
        }
        return unbuffered_streambuf::xsgetn(s, n) + m_extra;
    }

private:
    std::streamsize m_extra;
};

// A wide-to-narrow conversion with the given `encoding()`.
// An encoding of 0 means variable-width, like UTF-8.
class codecvt_with_encoding
    : public std::codecvt<wchar_t, char, std::mbstate_t> {
public:
    explicit codecvt_with_encoding(int encoding) : m_encoding(encoding) {}

protected:
    int do_encoding() const noexcept override
    {
        return m_encoding;
    }

private:
    int m_encoding;
};

// The characters that haven't been scanned: the unsynced ones in the wrapper,
// and the rest of the stream buffer
template <typename CharT>
std::basic_string<CharT> read_rest(scn::basic_scan_istream<CharT>& wrapper,
                                   std::basic_streambuf<CharT>& buf)
{
    return std::basic_string<CharT>{wrapper.unsynced()} + read_rest(buf);
}
}  // namespace scn::test

SCN_CLANG_POP

#endif  // !SCN_DISABLE_IOSTREAM
