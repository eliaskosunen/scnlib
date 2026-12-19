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

#include <scn/fwd.h>

// The nested scan tests below use the deprecated `FILE*` overload on
// purpose. `scn/fwd.h` comes first, because it defines the macros that silence
// the deprecation warning.
SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wdeprecated-declarations")

#include <scn/scan.h>

#include "../../common/source_io.h"
#include "../test_common.h"

#include <atomic>
#include <chrono>
#include <locale>
#include <streambuf>
#include <thread>

#if !SCN_DISABLE_IOSTREAM
#include <iostream>
#endif

#if SCN_POSIX
#include <unistd.h>
#endif

namespace {

using namespace scn::test;

enum class outer_kind;
enum class nested_action;

class StdinFile : public testing::Test {
protected:
    void SetUp() override
    {
        static_cast<void>(scn::stdin_file()->release_unsynced());
    }

    void TearDown() override
    {
        remove_input();
    }

    void feed(const std::string& data)
    {
        remove_input();
        m_input.emplace(make_temporary_path("scn_stdin_file_test_input.txt"),
                        data);
        std::FILE* reopened =
            std::freopen(m_input->path().c_str(), "rb", stdin);
        ASSERT_NE(reopened, nullptr);
    }

    testing::AssertionResult check_nested_scan_refused(outer_kind kind,
                                                       nested_action action);

private:
    void remove_input()
    {
        if (!m_input) {
            return;
        }
        // Reopen stdin on the null device, because Windows can't remove a file
        // that is open as stdin.
        // `stdin` stays out of the gtest macro: glibc defines it as a macro
        // that expands to itself, which Clang flags inside another macro.
        std::FILE* const reopened = std::freopen(null_device(), "rb", stdin);
        EXPECT_NE(reopened, nullptr);
        m_input.reset();
    }

    static const char* null_device()
    {
#if SCN_WINDOWS
        return "NUL";
#else
        return "/dev/null";
#endif
    }

    std::optional<temporary_file_path> m_input;
};

TEST_F(StdinFile, InputReadsFromStdin)
{
    feed("12 34");
    auto first = scn::input<int>("{}");
    ASSERT_TRUE(first);
    EXPECT_EQ(first->value(), 12);
    auto second = scn::input<int>("{}");
    ASSERT_TRUE(second);
    EXPECT_EQ(second->value(), 34);
}

#if !SCN_DISABLE_LOCALE
TEST_F(StdinFile, InputWithLocale)
{
    feed("1234 5");
    auto result = scn::input<int>(std::locale::classic(), "{:L}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 1234);
}
#endif

TEST_F(StdinFile, FailedInputGivesCharactersBack)
{
    feed("123abc");
    EXPECT_FALSE((scn::input<int, int>("{} {}")));

    auto result = scn::input<std::string>("{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), "123abc");
}

// The word is longer than what a C library is guaranteed to take back with
// `ungetc`. Characters that can't be given back stay in the `scan_file`,
// and the next input reads them first.
TEST_F(StdinFile, FailedInputWithLongReadAhead)
{
    const std::string word(20000, 'a');
    feed(word + " x y");
    EXPECT_FALSE((scn::input<std::string, int>("{} {}")));

    auto first = scn::input<std::string>("{}");
    ASSERT_TRUE(first);
    EXPECT_EQ(first->value(), word);
    auto second = scn::input<char>("{:c}");
    ASSERT_TRUE(second);
    EXPECT_EQ(second->value(), ' ');
}

TEST_F(StdinFile, UnsyncedCharactersCanBeReleased)
{
    feed(std::string(20000, 'a') + " x");
    EXPECT_FALSE((scn::input<std::string, int>("{} {}")));

    auto file = scn::stdin_file();
    if (file->unsynced().empty()) {
        // Everything was given back to the FILE, so there is nothing to release
        EXPECT_TRUE(file->release_unsynced().empty());
        return;
    }
    const std::string unsynced{file->unsynced()};
    EXPECT_FALSE(file->file().has_value());
    EXPECT_EQ(file->release_unsynced(), unsynced);
    EXPECT_TRUE(file->unsynced().empty());
    EXPECT_TRUE(file->file().has_value());
}

TEST_F(StdinFile, Accessors)
{
    feed("abc def");
    auto file = scn::stdin_file();
    EXPECT_TRUE(file->unsynced().empty());
    EXPECT_TRUE(file->sync());
    EXPECT_TRUE(file->release_unsynced().empty());
    ASSERT_TRUE(file->file().has_value());
    std::FILE* const stdin_handle = stdin;
    EXPECT_EQ(*file->file(), stdin_handle);
    EXPECT_EQ(&*file, file.operator->());

    scn::scan_file& underlying = *file;
    auto result = scn::scan<std::string>(underlying, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), "abc");
    EXPECT_EQ(&result->source(), &underlying);
}

TEST_F(StdinFile, MoveTransfersTheLock)
{
    feed("1 2");
    std::optional<scn::locked_stdin_file> first{scn::stdin_file()};
    scn::locked_stdin_file second{std::move(*first)};
    first.reset();

    auto result = scn::scan<int>(second, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 1);

    second = scn::stdin_file();
    result = scn::scan<int>(second, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 2);
}

TEST_F(StdinFile, InputWhileHoldingTheFile)
{
    feed("1 2 3");
    auto file = scn::stdin_file();

    auto first = scn::input<int>("{}");
    ASSERT_TRUE(first);
    EXPECT_EQ(first->value(), 1);

    auto second = scn::stdin_file();
    EXPECT_EQ(&*second, &*file);

    auto third = scn::scan<int>(file, "{}");
    ASSERT_TRUE(third);
    EXPECT_EQ(third->value(), 2);
}

TEST_F(StdinFile, ScanFromLockedStdinFile)
{
    feed("1 2 3 4");

    auto first = scn::scan<int>(scn::stdin_file(), "{}");
    ASSERT_TRUE(first);
    EXPECT_EQ(first->value(), 1);

    auto file = scn::stdin_file();
    auto second = scn::scan<int>(file, "{}");
    ASSERT_TRUE(second);
    EXPECT_EQ(second->value(), 2);

    auto third = scn::scan<int, int>(file, "{} {}");
    ASSERT_TRUE(third);
    EXPECT_EQ(std::get<0>(third->values()), 3);
    EXPECT_EQ(std::get<1>(third->values()), 4);

    static_assert(
        std::is_same_v<decltype(first), decltype(scn::input<int>("{}"))>);
}

TEST_F(StdinFile, ResultSource)
{
    feed("1 2");
    auto result = scn::input<int>("{}");
    ASSERT_TRUE(result);

    auto source = result->source();
    static_assert(std::is_same_v<decltype(source), scn::locked_stdin_file>);
    auto file = scn::stdin_file();
    EXPECT_EQ(&*source, &*file);

    auto locked_result = scn::scan<int>(file, "{}");
    ASSERT_TRUE(locked_result);
    EXPECT_EQ(locked_result->value(), 2);
    auto locked_source = locked_result->source();
    EXPECT_EQ(&*locked_source, &*file);
}

TEST_F(StdinFile, InputOnAnotherThreadWaitsForTheLock)
{
    feed("1 2");

    std::atomic<bool> done{false};
    std::optional<int> value{};
    std::thread other;
    {
        auto file = scn::stdin_file();
        other = std::thread{[&] {
            auto result = scn::input<int>("{}");
            if (result) {
                value = result->value();
            }
            done = true;
        }};
        // This thread holds the lock on stdin, so the other thread must wait.
        // It can only finish here if the lock isn't working.
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        EXPECT_FALSE(done);
    }
    other.join();
    EXPECT_TRUE(done);
    EXPECT_EQ(value, std::optional<int>{1});
}

#if !SCN_DISABLE_IOSTREAM
// Holds what is written to it until it is synced, and then writes it to
// `stdout`, like a buffered stream
class holding_streambuf : public std::streambuf {
protected:
    int_type overflow(int_type ch) override
    {
        if (!traits_type::eq_int_type(ch, traits_type::eof())) {
            m_held.push_back(traits_type::to_char_type(ch));
        }
        return traits_type::not_eof(ch);
    }

    std::streamsize xsputn(const char* data, std::streamsize count) override
    {
        m_held.append(data, static_cast<std::size_t>(count));
        return count;
    }

    int sync() override
    {
        std::fwrite(m_held.data(), 1, m_held.size(), stdout);
        m_held.clear();
        return 0;
    }

private:
    std::string m_held{};
};
#endif  // !SCN_DISABLE_IOSTREAM

#if SCN_POSIX
// Redirects the stdout file descriptor to a temporary file while alive
class stdout_capture {
public:
    stdout_capture()
    {
        std::fflush(stdout);
        m_saved = ::dup(STDOUT_FILENO);
        m_file = std::tmpfile();
        if (m_saved != -1 && m_file != nullptr) {
            ::dup2(fileno(m_file), STDOUT_FILENO);
        }
    }

    stdout_capture(const stdout_capture&) = delete;
    stdout_capture& operator=(const stdout_capture&) = delete;

    ~stdout_capture()
    {
        restore();
        if (m_file != nullptr) {
            std::fclose(m_file);
        }
    }

    bool valid() const
    {
        return m_saved != -1 && m_file != nullptr;
    }

    std::string finish()
    {
        std::fflush(stdout);
        restore();
        std::rewind(m_file);
        std::string output(4096, '\0');
        output.resize(std::fread(output.data(), 1, output.size(), m_file));
        return output;
    }

private:
    void restore()
    {
        if (m_saved != -1) {
            ::dup2(m_saved, STDOUT_FILENO);
            ::close(m_saved);
            m_saved = -1;
        }
    }

    int m_saved{-1};
    std::FILE* m_file{nullptr};
};
#endif  // SCN_POSIX

#if SCN_POSIX && !SCN_DISABLE_IOSTREAM
// The prompt must flush `std::cout` itself. With the streams synchronized with
// stdio, `cout` would be unbuffered, so this test replaces its buffer with one
// that holds the output.
TEST_F(StdinFile, PromptWritesAfterCout)
{
    feed("42");

    stdout_capture capture;
    ASSERT_TRUE(capture.valid());

    holding_streambuf holder;
    auto* const original = std::cout.rdbuf(&holder);
    std::cout << "a";
    auto result = scn::prompt<int>("b", "{}");
    std::cout << "c" << std::flush;
    std::cout.rdbuf(original);

    const auto output = capture.finish();

    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 42);
    EXPECT_EQ(output, "abc");
}
#endif  // SCN_POSIX && !SCN_DISABLE_IOSTREAM

TEST_F(StdinFile, MovedFromLockedStdinFileCannotBeScanned)
{
    feed("1 2");
    auto lock = scn::stdin_file();
    auto other = std::move(lock);

    auto moved_from = scn::scan<int>(lock, "{}");
    ASSERT_FALSE(moved_from);
    EXPECT_EQ(moved_from.error().code(), scn::scan_error::invalid_source_state);

    auto result = scn::scan<int>(other, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 1);
}

// A scanner that runs a scan of stdin from inside the scan it is a part of
struct nested_probe {};

enum class nested_action {
    input,
    prompt,
    scan_locked,
    scan_file,
    raw_file,
};

const char* name(nested_action action)
{
    switch (action) {
        case nested_action::input:
            return "input";
        case nested_action::prompt:
            return "prompt";
        case nested_action::scan_locked:
            return "scan_locked";
        case nested_action::scan_file:
            return "scan_file";
        case nested_action::raw_file:
            return "raw_file";

            SCN_CLANG_PUSH
            SCN_CLANG_IGNORE("-Wcovered-switch-default")
        default:
            SCN_UNREACHABLE;
            SCN_CLANG_POP
    }
    SCN_UNREACHABLE;
}

struct nested_state {
    nested_action action{nested_action::input};
    bool ran{false};
    std::optional<scn::scan_error> error{};
};

nested_state& nested()
{
    static nested_state state;
    return state;
}

template <typename Result>
void record_nested(const Result& result)
{
    nested().ran = true;
    nested().error.reset();
    if (!result) {
        nested().error = result.error();
    }
}

}  // namespace

template <>
struct scn::scanner<nested_probe, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(nested_probe&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        switch (nested().action) {
            case nested_action::input:
                record_nested(scn::input<int>("{}"));
                break;
            case nested_action::prompt:
                record_nested(scn::prompt<int>("nested prompt", "{}"));
                break;
            case nested_action::scan_locked:
                record_nested(scn::scan<int>(scn::stdin_file(), "{}"));
                break;
            case nested_action::scan_file: {
                auto file = scn::stdin_file();
                record_nested(scn::scan<int>(*file, "{}"));
                break;
            }
            case nested_action::raw_file:
                record_nested(scn::scan<int>(stdin, "{}"));
                break;

                SCN_CLANG_PUSH
                SCN_CLANG_IGNORE("-Wcovered-switch-default")
            default:
                SCN_UNREACHABLE;
                SCN_CLANG_POP
        }
        return ctx.begin();
    }
};

namespace {

enum class outer_kind {
    input,
    locked,
    raw_file,
};

const char* name(outer_kind kind)
{
    switch (kind) {
        case outer_kind::input:
            return "input";
        case outer_kind::locked:
            return "locked";
        case outer_kind::raw_file:
            return "raw_file";

            SCN_CLANG_PUSH
            SCN_CLANG_IGNORE("-Wcovered-switch-default")
        default:
            SCN_UNREACHABLE;
            SCN_CLANG_POP
    }
    SCN_UNREACHABLE;
}

// Scans "{} {} {}" from stdin as `kind`, where the second field runs the nested
// action. Returns the error of the nested scan, if it failed.
std::optional<scn::scan_error::code_t> run_nested(outer_kind kind,
                                                  nested_action action)
{
    nested() = nested_state{};
    nested().action = action;

    auto check = [](const auto& result) {
        EXPECT_TRUE(result);
        if (result) {
            EXPECT_EQ(std::get<0>(result->values()), 1);
            EXPECT_EQ(std::get<2>(result->values()), 2);
        }
    };
    switch (kind) {
        case outer_kind::input:
            check(scn::input<int, nested_probe, int>("{} {} {}"));
            break;
        case outer_kind::locked: {
            auto lock = scn::stdin_file();
            check(scn::scan<int, nested_probe, int>(lock, "{} {} {}"));
            break;
        }
        case outer_kind::raw_file:
            check(scn::scan<int, nested_probe, int>(stdin, "{} {} {}"));
            break;

            SCN_CLANG_PUSH
            SCN_CLANG_IGNORE("-Wcovered-switch-default")
        default:
            SCN_UNREACHABLE;
            SCN_CLANG_POP
    }

    EXPECT_TRUE(nested().ran);
    if (!nested().error) {
        return std::nullopt;
    }
    return nested().error->code();
}

testing::AssertionResult StdinFile::check_nested_scan_refused(
    outer_kind kind,
    nested_action action)
{
    SCOPED_TRACE(testing::Message()
                 << "outer " << name(kind) << ", nested " << name(action));
    feed("1 2 3");
    if (HasFatalFailure()) {
        return testing::AssertionFailure() << "Feeding stdin failed";
    }

#if SCN_POSIX
    // A refused nested prompt must not print
    stdout_capture capture;
    if (!capture.valid()) {
        return testing::AssertionFailure() << "Capturing stdout failed";
    }
#endif
    const auto error = run_nested(kind, action);
#if SCN_POSIX
    // Checked first, because the failures in `run_nested` are captured, too
    if (auto result = check_that(capture.finish(), testing::IsEmpty());
        !result) {
        return result << "\n  In the output printed by the scans";
    }
#endif
    if (auto result = check_that(
            error,
            testing::Eq(std::optional{scn::scan_error::invalid_source_state}));
        !result) {
        return result;
    }

    // The outer scan consumed 1 and 2, and the refused nested scan
    // consumed nothing, so 3 is next
    auto rest = scn::input<int>("{}");
    if (!rest) {
        return testing::AssertionFailure() << "Scanning the rest failed";
    }
    return check_that(rest->value(), testing::Eq(3));
}

TEST_F(StdinFile, NestedStdinScanFails)
{
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::input, nested_action::input));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::input, nested_action::prompt));
    EXPECT_TRUE(check_nested_scan_refused(outer_kind::input,
                                          nested_action::scan_locked));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::input, nested_action::scan_file));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::locked, nested_action::input));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::locked, nested_action::prompt));
    EXPECT_TRUE(check_nested_scan_refused(outer_kind::locked,
                                          nested_action::scan_locked));
}

// Scans of a `FILE*` are only tracked with exceptions
#if SCN_HAS_EXCEPTIONS
TEST_F(StdinFile, NestedStdinScanFailsWithRawFile)
{
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::input, nested_action::raw_file));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::locked, nested_action::raw_file));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::raw_file, nested_action::input));
    EXPECT_TRUE(
        check_nested_scan_refused(outer_kind::raw_file, nested_action::prompt));
    EXPECT_TRUE(check_nested_scan_refused(outer_kind::raw_file,
                                          nested_action::scan_locked));
    EXPECT_TRUE(check_nested_scan_refused(outer_kind::raw_file,
                                          nested_action::raw_file));
}

// A scanner that runs while the outer scan holds the lock on `stdin`. It starts
// a thread that calls `scn::input`, and then calls `scn::input` itself.
struct blocked_nested_probe {};

struct blocked_nested_state {
    std::thread other_thread{};
    std::optional<int> other_thread_value{};
    std::optional<scn::scan_error::code_t> error{};
};

blocked_nested_state& blocked_nested()
{
    static blocked_nested_state state;
    return state;
}
}  // namespace

template <>
struct scn::scanner<blocked_nested_probe, char> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(blocked_nested_probe&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        blocked_nested().other_thread = std::thread{[] {
            auto result = scn::input<int>("{}");
            if (result) {
                blocked_nested().other_thread_value = result->value();
            }
        }};
        // The other thread takes the stdin mutex, and then waits for the lock
        // on `stdin`, which this thread holds until the outer scan ends.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        auto result = scn::input<int>("{}");
        if (!result) {
            blocked_nested().error = result.error().code();
        }
        return ctx.begin();
    }
};

namespace {

// A nested `scn::input` inside a scan of `stdin` as a FILE has to fail without
// waiting for the stdin mutex. Another thread may hold the mutex while it waits
// for the lock on `stdin`, which the outer scan holds, so waiting deadlocks.
TEST_F(StdinFile, NestedStdinScanDoesNotDeadlockWithAnotherThread)
{
    feed("1 2 3");
    blocked_nested() = blocked_nested_state{};

    auto outer = scn::scan<int, blocked_nested_probe, int>(stdin, "{} {} {}");
    blocked_nested().other_thread.join();

    ASSERT_TRUE(outer);
    EXPECT_EQ(std::get<0>(outer->values()), 1);
    EXPECT_EQ(std::get<2>(outer->values()), 2);
    EXPECT_EQ(blocked_nested().other_thread_value, std::optional<int>{3});
    EXPECT_EQ(blocked_nested().error,
              std::optional{scn::scan_error::invalid_source_state});
}
#endif  // SCN_HAS_EXCEPTIONS

SCN_GCC_COMPAT_POP
}  // namespace
