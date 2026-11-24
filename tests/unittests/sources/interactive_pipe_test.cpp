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

// The interactive source suite over the real stdio backends, with pipes in
// place of an interactive source.
// The data that is available is written to a non-blocking pipe whose write end
// stays open. A read past the data makes `read(2)` fail with `EAGAIN`, which
// sets `ferror`, instead of blocking.
// The deprecated `scn::scan(std::FILE*, ...)` isn't run: it fills its buffer
// like `scn::scan_file`, and differs only in syncing.

#include <scn/fwd.h>

#if SCN_POSIX

#include "interactive_source_suite.h"

#include "../../common/source_io.h"

#include <cstdio>
#include <string>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {

using scn::test::pipe_with_contents;
using scn::test::pipe_write_end;

void make_nonblocking(int fd)
{
    // A read from an empty non-blocking pipe fails with `EAGAIN` instead of
    // waiting for data
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
}

std::size_t drain(std::FILE* file)
{
    std::clearerr(file);
    return scn::test::read_rest(file).size();
}

// `scan_file` over a non-blocking pipe, with the default buffering or none.
// A buffered scan reads the pipe in chunks, so how far it read can only be told
// without a buffer. A read past the available data makes `read(2)` fail, which
// fails the scan, so the values of such a scan aren't reliable.
template <bool Unbuffered>
struct cfile_source {
    using char_type = char;
    static constexpr bool measures_read = Unbuffered;
    static constexpr bool detects_trips = true;
    static constexpr bool reads_one_unit_more = false;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        scan_report<Ts...> report;
        pipe_with_contents source{input, pipe_write_end::keep_open};
        if (!source.valid()) {
            ADD_FAILURE() << "Failed to create a pipe";
            return report;
        }
        make_nonblocking(source.read_fd());
        const auto file = scn::test::open_read_end(source.release_read_fd());
        if (!file) {
            ADD_FAILURE() << "fdopen failed";
            return report;
        }
        if (Unbuffered) {
            std::setvbuf(file.get(), nullptr, _IONBF, 0);
        }

        scn::scan_file wrapper{file.get()};
        const auto result = scan(wrapper);
        report.values = values_of(result);
        report.read_past_input = std::ferror(file.get()) != 0;
        report.values_reliable = !report.read_past_input;
        if (Unbuffered) {
            // An unbuffered FILE reads from the pipe one byte at a time, so the
            // bytes that are no longer in the pipe are what the scan read.
            // `FIONREAD` gives the number of bytes still in the pipe.
            int left = 0;
            ::ioctl(::fileno(file.get()), FIONREAD, &left);
            report.read = input.size() - static_cast<unsigned>(left);
        }
        if (result) {
            const auto unread = wrapper.unsynced().size() + drain(file.get());
            report.consumed = input.size() - unread;
        }
        return report;
    }
};

// `stdin` as a non-blocking pipe, like the buffered `cfile_source`
struct stdin_source {
    using char_type = char;
    static constexpr bool measures_read = false;
    static constexpr bool detects_trips = true;
    static constexpr bool reads_one_unit_more = false;

    template <typename... Ts, typename Scan>
    static scan_report<Ts...> run(std::string_view input, Scan scan)
    {
        scan_report<Ts...> report;
        pipe_with_contents source{input, pipe_write_end::keep_open};
        if (!source.valid()) {
            ADD_FAILURE() << "Failed to create a pipe";
            return report;
        }
        make_nonblocking(source.read_fd());

        // Make the pipe the standard input for the duration of the scan
        const int saved_stdin = ::dup(STDIN_FILENO);
        if (saved_stdin == -1 ||
            ::dup2(source.read_fd(), STDIN_FILENO) != STDIN_FILENO) {
            ADD_FAILURE() << "Failed to replace stdin";
            return report;
        }
        std::clearerr(stdin);
        {
            auto stdin_wrapper = scn::stdin_file();
            const auto result = scan(stdin_wrapper);
            report.values = values_of(result);
            report.read_past_input = std::ferror(stdin) != 0;
            report.values_reliable = !report.read_past_input;
            // Also empties `stdin` and its wrapper for the next scan
            const auto unread =
                stdin_wrapper->release_unsynced().size() + drain(stdin);
            if (result) {
                report.consumed = input.size() - unread;
            }
        }
        std::clearerr(stdin);
        ::dup2(saved_stdin, STDIN_FILENO);
        ::close(saved_stdin);
        return report;
    }
};

INSTANTIATE_TYPED_TEST_SUITE_P(CFile,
                               InteractiveSourceTest,
                               testing::Types<cfile_source<false>>);
INSTANTIATE_TYPED_TEST_SUITE_P(CFileUnbuffered,
                               InteractiveSourceTest,
                               testing::Types<cfile_source<true>>);
INSTANTIATE_TYPED_TEST_SUITE_P(Stdin,
                               InteractiveSourceTest,
                               testing::Types<stdin_source>);

}  // namespace

#endif  // SCN_POSIX
