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

// Helpers for the tests and fuzzers that read from `FILE*`s, streams,
// and pipes. Free of gtest, so the fuzzers can use them: failures are reported
// with a null handle, an empty path, or `false`, and the callers check.

#pragma once

#include <scn/scan.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ios>
#include <istream>
#include <memory>
#include <streambuf>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#if SCN_POSIX
#include <unistd.h>
#elif SCN_WINDOWS
#include <fcntl.h>
#include <io.h>
#endif

namespace scn::test {

enum class seek_behavior {
    none,
    correct,
    // Relative seeks report success, but don't move
    relative_doesnt_move,
    // Relative backward seeks report success, but stop one character short
    relative_one_short,
    // Like `relative_one_short`, but seeking to a saved position fails
    relative_one_short_no_restore,
};

inline const char* name(seek_behavior seek)
{
    switch (seek) {
        case seek_behavior::none:
            return "none";
        case seek_behavior::correct:
            return "correct";
        case seek_behavior::relative_doesnt_move:
            return "relative_doesnt_move";
        case seek_behavior::relative_one_short:
            return "relative_one_short";
        case seek_behavior::relative_one_short_no_restore:
            return "relative_one_short_no_restore";

            SCN_CLANG_PUSH
            SCN_CLANG_IGNORE("-Wcovered-switch-default")
        default:
            SCN_UNREACHABLE;
            SCN_CLANG_POP
    }
    SCN_UNREACHABLE;
}

struct file_closer {
    void operator()(std::FILE* file) const
    {
        std::fclose(file);
    }
};

using unique_file = std::unique_ptr<std::FILE, file_closer>;

inline void write_and_rewind(std::FILE* file, std::string_view contents)
{
    std::fwrite(contents.data(), 1, contents.size(), file);
    std::rewind(file);
}

// `std::tmpfile`, but not on Windows, where `std::tmpfile` creates the file
// in the root directory, which needs administrator rights.
// Null if the file can't be created.
inline unique_file open_temporary_file()
{
#if SCN_WINDOWS
    // `_tempnam` names a file in the directory given by `TMP`,
    // and the "D" mode removes the file when it's closed
    const std::unique_ptr<char, decltype(&std::free)> path{
        ::_tempnam(nullptr, "scn"), &std::free};
    if (!path) {
        return nullptr;
    }
    return unique_file{std::fopen(path.get(), "w+bD")};
#else
    return unique_file{std::tmpfile()};
#endif  // SCN_WINDOWS
}

// Null if the file can't be created
inline unique_file make_temporary_file(std::string_view contents)
{
    unique_file file = open_temporary_file();
    if (file) {
        write_and_rewind(file.get(), contents);
    }
    return file;
}

#if SCN_POSIX
// A read-only file over `storage`, which must outlive the file.
// Null if the file can't be opened.
inline unique_file make_memory_file(std::string& storage)
{
    // `fmemopen` may reject a size of zero, so use an empty temporary file
    // for empty `storage` instead.
    if (storage.empty()) {
        return make_temporary_file("");
    }
    return unique_file{::fmemopen(&storage[0], storage.size(), "r")};
}
#endif  // SCN_POSIX

// Removes the file when destroyed
class temporary_file_path {
public:
    explicit temporary_file_path(std::string path) : m_path(std::move(path)) {}

    temporary_file_path(std::string path, std::string_view contents)
        : m_path(std::move(path))
    {
        std::ofstream out{m_path, std::ios::binary};
        out << contents;
    }

    ~temporary_file_path()
    {
        std::remove(m_path.c_str());
    }

    temporary_file_path(const temporary_file_path&) = delete;
    temporary_file_path(temporary_file_path&&) = delete;
    temporary_file_path& operator=(const temporary_file_path&) = delete;
    temporary_file_path& operator=(temporary_file_path&&) = delete;

    const std::string& path() const
    {
        return m_path;
    }

private:
    std::string m_path;
};

inline std::string read_rest(std::FILE* file)
{
    std::string result;
    for (int ch = std::fgetc(file); ch != EOF; ch = std::fgetc(file)) {
        result.push_back(static_cast<char>(ch));
    }
    return result;
}

// Reads the rest of the stream buffer.
template <typename CharT>
std::basic_string<CharT> read_rest(std::basic_streambuf<CharT>& buffer)
{
    // Not constructing the string from an `istreambuf_iterator` range, because
    // that triggers a bogus `-Wnull-dereference` in libstdc++ with some GCC
    // versions (GCC bug 105580).
    using traits = std::char_traits<CharT>;
    std::basic_string<CharT> rest;
    for (auto ch = buffer.sbumpc(); !traits::eq_int_type(ch, traits::eof());
         ch = buffer.sbumpc()) {
        rest.push_back(traits::to_char_type(ch));
    }
    return rest;
}

// Reads the rest of the stream from its streambuf directly, ignoring the
// state of the stream, like `std::istreambuf_iterator`.
template <typename CharT>
std::basic_string<CharT> read_rest(std::basic_istream<CharT>& stream)
{
    return read_rest(*stream.rdbuf());
}

template <typename Range>
auto collect(Range&& range)
{
    using char_type = std::decay_t<decltype(*scn::ranges::begin(range))>;
    std::basic_string<char_type> result;
    for (auto it = scn::ranges::begin(range); it != scn::ranges::end(range);
         ++it) {
        result.push_back(*it);
    }
    return result;
}

// A temporary file with the given contents, read with a stdio buffer of the
// given size (0 for unbuffered). Callers must not pass 1, because MSVC requires
// buffer sizes of at least 2. The handle is null if the file can't be created.
class buffered_temporary_file {
public:
    buffered_temporary_file(std::string_view contents, std::size_t buffer_size)
        : m_buffer(std::max(buffer_size, std::size_t{1})),
          m_file(open_temporary_file())
    {
        if (!m_file) {
            return;
        }
        // `setvbuf` must be called before any other operation on the file.
        std::setvbuf(m_file.get(), m_buffer.data(),
                     buffer_size == 0 ? _IONBF : _IOFBF, buffer_size);
        write_and_rewind(m_file.get(), contents);
    }

    std::FILE* handle() const
    {
        return m_file.get();
    }

    std::string read_rest() const
    {
        return test::read_rest(m_file.get());
    }

private:
    // Declared first, so that the file is closed before the buffer is freed
    std::vector<char> m_buffer;
    unique_file m_file;
};

#if SCN_POSIX || SCN_WINDOWS
enum class pipe_write_end { close, keep_open };

// A pipe with the contents already written and the write end closed.
// The read end can be opened with `path()`, or taken with `release_read_fd()`.
// With `pipe_write_end::keep_open`, the write end stays open until the
// destructor, so that a read past the contents blocks, or fails with `EAGAIN`
// if the read end is non-blocking.
class pipe_with_contents {
public:
    explicit pipe_with_contents(
        std::string_view contents,
        pipe_write_end write_end = pipe_write_end::close)
    {
        int pipe_fds[2];
#if SCN_WINDOWS
        const auto buffer_size = static_cast<unsigned>(
            std::max(contents.size(), std::size_t{65536}));
        if (::_pipe(pipe_fds, buffer_size, _O_BINARY) != 0) {
            return;
        }
#else   // SCN_WINDOWS
        if (::pipe(pipe_fds) != 0) {
            return;
        }
#endif  // SCN_WINDOWS
        m_read_fd = pipe_fds[0];
        m_write_fd = pipe_fds[1];
        // Nothing reads from the pipe yet, so the write would block if the
        // contents didn't fit in the pipe's buffer (16 KiB on macOS).
        if (write_fd(m_write_fd, contents) !=
            static_cast<std::ptrdiff_t>(contents.size())) {
            close_fd(m_read_fd);
            close_fd(m_write_fd);
            return;
        }
        if (write_end == pipe_write_end::close) {
            close_fd(m_write_fd);
        }
    }

    ~pipe_with_contents()
    {
        close_fd(m_read_fd);
        close_fd(m_write_fd);
    }

    pipe_with_contents(const pipe_with_contents&) = delete;
    pipe_with_contents(pipe_with_contents&&) = delete;
    pipe_with_contents& operator=(const pipe_with_contents&) = delete;
    pipe_with_contents& operator=(pipe_with_contents&&) = delete;

#if SCN_POSIX
    // The path of the read end under `/dev/fd`, for opening it
    // with a `std::basic_ifstream`.
    std::string path() const
    {
        return "/dev/fd/" + std::to_string(m_read_fd);
    }
#endif

    bool valid() const
    {
        return m_read_fd != -1;
    }

    int read_fd() const
    {
        return m_read_fd;
    }

    // The caller closes the descriptor
    int release_read_fd()
    {
        return std::exchange(m_read_fd, -1);
    }

private:
    static std::ptrdiff_t write_fd(int fd, std::string_view contents)
    {
#if SCN_WINDOWS
        return ::_write(fd, contents.data(),
                        static_cast<unsigned>(contents.size()));
#else
        return ::write(fd, contents.data(), contents.size());
#endif
    }

    static void close_fd(int& fd)
    {
        if (fd != -1) {
#if SCN_WINDOWS
            ::_close(fd);
#else
            ::close(fd);
#endif
            fd = -1;
        }
    }

    int m_read_fd{-1};
    int m_write_fd{-1};
};

// Takes ownership of `fd`.
// Null if it can't be opened.
inline unique_file open_read_end(int fd)
{
#if SCN_WINDOWS
    return unique_file{::_fdopen(fd, "rb")};
#else
    return unique_file{::fdopen(fd, "r")};
#endif
}
#endif  // SCN_POSIX || SCN_WINDOWS

}  // namespace scn::test
