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

// The deprecated C FILE* sources are used on purpose.
// Must precede the library headers.
SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wdeprecated-declarations")

#include <scn/impl.h>

#include "../test_common.h"

#include "../../common/source_io.h"

#include <cstdio>
#include <optional>
#include <string>

namespace {

using namespace scn::test;

class FileRealTest : public testing::TestWithParam<std::size_t> {
protected:
    buffered_temporary_file make_file(const std::string& contents) const
    {
        return buffered_temporary_file{contents, GetParam()};
    }
};

// The numbers from 0 to `count - 1`, separated by spaces, and then "end"
std::string make_many_numbers(int count)
{
    std::string result{};
    for (int i = 0; i < count; ++i) {
        result += std::to_string(i) + ' ';
    }
    result += "end";
    return result;
}

using testing::FieldsAre;

TEST(FileTest, NonReadableFile)
{
    scn::scan_file file{stderr};
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, Failed());
}

TEST(FileTest, NonReadableFileKeepsUnsynced)
{
    scn::scan_file file{stderr};
    scn::detail::scan_file_access::get_unsynced(file) = "123";
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(file.unsynced(), "123");
}

TEST(FileTest, NullHandle)
{
    scn::scan_file file{nullptr};
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
}

TEST(FileTest, NullHandleKeepsUnsynced)
{
    scn::scan_file file{nullptr};
    scn::detail::scan_file_access::get_unsynced(file) = "123";
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(file.unsynced(), "123");
}

TEST(FileTest, NullCFile)
{
    std::FILE* file = nullptr;
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
}

TEST(FileTest, MovedFrom)
{
    buffered_temporary_file temporary{"", 0};
    ASSERT_NE(temporary.handle(), nullptr);
    scn::scan_file file{temporary.handle()};
    scn::scan_file moved{std::move(file)};

    EXPECT_EQ(moved.file(), std::optional<std::FILE*>{temporary.handle()});
    // The handle of a moved-from file is null, not UB
    EXPECT_EQ(file.file(), std::optional<std::FILE*>{nullptr});

    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
}

TEST(FileTest, SelfMoveAssignment)
{
    buffered_temporary_file temporary{"123", 0};
    ASSERT_NE(temporary.handle(), nullptr);

    scn::scan_file file{temporary.handle()};
    scn::detail::scan_file_access::get_unsynced(file) = "4";

    // Through a reference, so that `-Wself-move` doesn't fire
    auto& same_file = file;
    file = std::move(same_file);

    EXPECT_EQ(file.unsynced(), "4");
    EXPECT_EQ(scn::detail::scan_file_access::get_handle(file),
              temporary.handle());
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 4123);
    EXPECT_EQ(file.unsynced(), "");
    EXPECT_EQ(temporary.read_rest(), "");
}

TEST(FileTest, InitialValues)
{
    buffered_temporary_file temporary{"", 0};
    ASSERT_NE(temporary.handle(), nullptr);
    scn::scan_file file{temporary.handle()};
    scn::detail::scan_file_access::get_unsynced(file) = "123 456\n";

    auto result = scn::scan<int, std::string>(file, "{} {}", {1, "abc"});
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(123, "456"));
    EXPECT_EQ(&result->source(), &file);

    auto value = scn::scan_value(file, 42);
    ASSERT_THAT(value, FailedWith(scn::scan_error::end_of_input));
}

INSTANTIATE_TEST_SUITE_P(BufferSizes,
                         FileRealTest,
                         testing::Values(0, 2, 4, 5, 4096));

TEST_P(FileRealTest, SuccessfulScan)
{
    auto file = make_file("123 456 abc");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    auto result = scn::scan<int, int>(source, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(123, 456));
    EXPECT_EQ(
        scn::detail::scan_file_access::get_unsynced(source) + file.read_rest(),
        " abc");
}

TEST_P(FileRealTest, FailedScanLeavesFileIntact)
{
    auto file = make_file("123 456 abc\ndef");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    auto result = scn::scan<int, int, int>(source, "{} {} {}");
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(
        scn::detail::scan_file_access::get_unsynced(source) + file.read_rest(),
        "123 456 abc\ndef");
}

TEST_P(FileRealTest, ConsecutiveScans)
{
    auto file = make_file("123 abc\n456 def\n");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};

    auto first = scn::scan<int, std::string>(source, "{} {}");
    ASSERT_THAT(first, Succeeded());
    EXPECT_THAT(first->values(), FieldsAre(123, "abc"));

    auto failed = scn::scan<int, int>(source, "{} {}");
    ASSERT_THAT(failed, Failed());

    auto second = scn::scan<int, std::string>(source, "{} {}");
    ASSERT_THAT(second, Succeeded());
    EXPECT_THAT(second->values(), FieldsAre(456, "def"));

    auto end = scn::scan<int>(source, "{}");
    ASSERT_THAT(end, FailedWith(scn::scan_error::end_of_input));
}

TEST_P(FileRealTest, InputLongerThanBuffer)
{
    auto file = make_file(make_many_numbers(2000));
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    for (int i = 0; i < 2000; ++i) {
        auto result = scn::scan<int>(source, "{}");
        ASSERT_THAT(result, Succeeded()) << i;
        ASSERT_EQ(result->value(), i);
    }

    auto failed = scn::scan<std::string, int>(source, "{} {}");
    ASSERT_THAT(failed, Failed());
    EXPECT_EQ(
        scn::detail::scan_file_access::get_unsynced(source) + file.read_rest(),
        " end");
}

TEST_P(FileRealTest, Unsynced)
{
    auto file = make_file("34 56 abc");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    scn::detail::scan_file_access::get_unsynced(source) = "12 ";

    auto result = scn::scan<int, int, int>(source, "{} {} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, 34, 56));

    auto rest = scn::scan<std::string>(source, "{}");
    ASSERT_THAT(rest, Succeeded());
    EXPECT_EQ(rest->value(), "abc");
}

TEST_P(FileRealTest, UnsyncedWithFailedScan)
{
    auto file = make_file("34 56 abc");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    scn::detail::scan_file_access::get_unsynced(source) = "12 ";

    auto failed = scn::scan<int, int, int, int>(source, "{} {} {} {}");
    ASSERT_THAT(failed, Failed());

    auto result = scn::scan<int, int, int, std::string>(source, "{} {} {} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, 34, 56, "abc"));
}

TEST_P(FileRealTest, UnsyncedOnly)
{
    auto file = make_file("");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    scn::detail::scan_file_access::get_unsynced(source) = "123 456";

    auto first = scn::scan<int>(source, "{}");
    ASSERT_THAT(first, Succeeded());
    EXPECT_EQ(first->value(), 123);

    auto second = scn::scan<int>(source, "{}");
    ASSERT_THAT(second, Succeeded());
    EXPECT_EQ(second->value(), 456);
}

TEST_P(FileRealTest, ReleaseUnsynced)
{
    auto file = make_file("34");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    scn::detail::scan_file_access::get_unsynced(source) = "12 ";
    EXPECT_FALSE(source.file().has_value());

    EXPECT_EQ(source.release_unsynced(), "12 ");
    EXPECT_EQ(source.unsynced(), "");
    ASSERT_TRUE(source.file().has_value());
    EXPECT_EQ(*source.file(), file.handle());

    // The released characters are not read by the next scan
    auto result = scn::scan<int>(source, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 34);
}

TEST_P(FileRealTest, SyncGivesCharactersBack)
{
    auto file = make_file("12 34");
    ASSERT_TRUE(file.handle());
    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(std::fgetc(file.handle()), "12 "[i]);
    }
    scn::scan_file source{file.handle()};
    scn::detail::scan_file_access::get_unsynced(source) = "12 ";

    const auto all_given_back = source.sync();
    // Windows has no seek fallback, and the UCRT `ungetc` may not take back
    // all three characters
#if !SCN_WINDOWS
    EXPECT_TRUE(all_given_back);
#endif
    EXPECT_EQ(all_given_back, source.unsynced().empty());
    EXPECT_EQ(all_given_back, source.file().has_value());
    EXPECT_EQ(std::string{source.unsynced()} + file.read_rest(), "12 34");
}

TEST_P(FileRealTest, SyncWithNothingUnsynced)
{
    auto file = make_file("12 34");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};

    EXPECT_TRUE(source.sync());
    EXPECT_EQ(file.read_rest(), "12 34");
}

TEST_P(FileRealTest, SyncAfterFailedScan)
{
    auto file = make_file("12 34 abc");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};

    auto failed = scn::scan<int, int, int>(source, "{} {} {}");
    ASSERT_THAT(failed, Failed());
    const auto all_given_back = source.sync();
#if !SCN_WINDOWS
    EXPECT_TRUE(all_given_back);
#endif
    EXPECT_EQ(all_given_back, source.unsynced().empty());
    EXPECT_EQ(std::string{source.unsynced()} + file.read_rest(), "12 34 abc");
}

// The failed scan reads more characters than musl's `ungetc` takes back on an
// unbuffered file, so syncing there depends on seeking back
TEST_P(FileRealTest, SyncAfterFailedScanOfLongToken)
{
    const std::string input = std::string(40, 'a') + " " + std::string(30, 'b');
    auto file = make_file(input);
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};

    auto failed = scn::scan<std::string, int>(source, "{} {}");
    ASSERT_THAT(failed, Failed());
    const auto all_given_back = source.sync();
#if !SCN_WINDOWS
    EXPECT_TRUE(all_given_back);
    EXPECT_TRUE(source.unsynced().empty());
#endif
    EXPECT_EQ(all_given_back, source.unsynced().empty());
    EXPECT_EQ(std::string{source.unsynced()} + file.read_rest(), input);
}

TEST(FileTest, SyncWithNullHandleKeepsUnsynced)
{
    scn::scan_file file{nullptr};
    scn::detail::scan_file_access::get_unsynced(file) = "123";

    EXPECT_FALSE(file.sync());
    EXPECT_EQ(file.unsynced(), "123");
    EXPECT_FALSE(file.file().has_value());
}

TEST(FileTest, SyncWithNullHandleAndNothingUnsynced)
{
    scn::scan_file file{nullptr};
    EXPECT_TRUE(file.sync());
}

#if SCN_POSIX || SCN_WINDOWS
// A pipe is not seekable, so the characters that `ungetc` can't take back
// stay unsynced. How many that is depends on the C library.
TEST(FileTest, SyncWithNonSeekableFile)
{
    const std::string input(10000, 'a');
    const std::string unsynced(5000, 'b');
    pipe_with_contents pipe{input};
    ASSERT_TRUE(pipe.valid());
    const unique_file read_end = open_read_end(pipe.release_read_fd());
    ASSERT_NE(read_end, nullptr);

    scn::scan_file file{read_end.get()};
    scn::detail::scan_file_access::get_unsynced(file) = unsynced;
    const auto all_given_back = file.sync();
    EXPECT_EQ(all_given_back, file.unsynced().empty());
    EXPECT_EQ(all_given_back, file.file().has_value());

    const std::string rest = read_rest(read_end.get());
    // What stays in `unsynced()` precedes what was given back
    EXPECT_EQ(std::string{file.unsynced()} + rest, unsynced + input);
}
#endif  // SCN_POSIX || SCN_WINDOWS

#if SCN_POSIX
// A write-only file, from which reading fails
unique_file open_write_only_file()
{
    return unique_file{std::fopen("/dev/null", "w")};
}

// Opening a directory for reading succeeds, but reading from it fails
unique_file open_directory_file()
{
    return unique_file{std::fopen("/", "r")};
}

TEST(FileTest, ScanFromWriteOnlyRawFileFails)
{
    const auto handle = open_write_only_file();
    ASSERT_NE(handle, nullptr);

    auto result = scn::scan<int>(handle.get(), "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_STREQ(result.error().msg(), scn::impl::file_not_readable_message);
}

TEST(FileTest, ScanFileFromWriteOnlyFileFails)
{
    const auto handle = open_write_only_file();
    ASSERT_NE(handle, nullptr);

    scn::scan_file file{handle.get()};
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_STREQ(result.error().msg(), scn::impl::file_not_readable_message);
    EXPECT_TRUE(file.unsynced().empty());
}

// Reading from a directory fails with EISDIR, which sets the error flag
TEST(FileTest, ScanFromRawFileWithReadErrorReportsFerror)
{
    const auto handle = open_directory_file();
    ASSERT_NE(handle, nullptr);

    auto result = scn::scan<int>(handle.get(), "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_STREQ(result.error().msg(), "Failed to read FILE, ferror true");
}

TEST(FileTest, ScanFileWithReadErrorReportsFerror)
{
    const auto handle = open_directory_file();
    ASSERT_NE(handle, nullptr);

    scn::scan_file file{handle.get()};
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_STREQ(result.error().msg(), "Failed to read FILE, ferror true");
}
#endif  // SCN_POSIX

TEST(FileTest, ResultSource)
{
    buffered_temporary_file temporary{"12 34", 0};
    ASSERT_NE(temporary.handle(), nullptr);

    scn::scan_file file{temporary.handle()};
    auto result = scn::scan<int>(file, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(&result->source(), &file);

    auto raw_result = scn::scan<int>(temporary.handle(), "{}");
    ASSERT_THAT(raw_result, Succeeded());
    EXPECT_EQ(raw_result->source(), temporary.handle());
    EXPECT_EQ(raw_result->file(), temporary.handle());
}

TEST_P(FileRealTest, ScanValue)
{
    auto file = make_file("123 456 abc");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};

    auto first = scn::scan_value<int>(source);
    ASSERT_THAT(first, Succeeded());
    EXPECT_EQ(first->value(), 123);

    auto second = scn::scan_value<int>(source);
    ASSERT_THAT(second, Succeeded());
    EXPECT_EQ(second->value(), 456);

    auto failed = scn::scan_value<int>(source);
    ASSERT_THAT(failed, Failed());

    auto rest = scn::scan_value<std::string>(source);
    ASSERT_THAT(rest, Succeeded());
    EXPECT_EQ(rest->value(), "abc");
}

TEST_P(FileRealTest, ScanValueWithUnsynced)
{
    auto file = make_file("456");
    ASSERT_TRUE(file.handle());
    scn::scan_file source{file.handle()};
    scn::detail::scan_file_access::get_unsynced(source) = "123 ";

    auto first = scn::scan_value<int>(source);
    ASSERT_THAT(first, Succeeded());
    EXPECT_EQ(first->value(), 123);

    auto second = scn::scan_value<int>(source);
    ASSERT_THAT(second, Succeeded());
    EXPECT_EQ(second->value(), 456);
}

TEST_P(FileRealTest, RawFileSuccessfulScan)
{
    auto file = make_file("123 456 abc");
    ASSERT_TRUE(file.handle());
    auto result = scn::scan<int, int>(file.handle(), "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(123, 456));
    EXPECT_EQ(file.read_rest(), " abc");
}

TEST_P(FileRealTest, RawFileConsecutiveScans)
{
    auto file = make_file("123 abc\n456 def\n");
    ASSERT_TRUE(file.handle());

    auto first = scn::scan<int, std::string>(file.handle(), "{} {}");
    ASSERT_THAT(first, Succeeded());
    EXPECT_THAT(first->values(), FieldsAre(123, "abc"));

    auto second = scn::scan<int, std::string>(file.handle(), "{} {}");
    ASSERT_THAT(second, Succeeded());
    EXPECT_THAT(second->values(), FieldsAre(456, "def"));

    auto end = scn::scan<int>(file.handle(), "{}");
    ASSERT_THAT(end, FailedWith(scn::scan_error::end_of_input));
}

TEST_P(FileRealTest, RawFileFailedScan)
{
    auto file = make_file("123 456 abc\ndef");
    ASSERT_TRUE(file.handle());
    auto result = scn::scan<int, int, int>(file.handle(), "{} {} {}");
    ASSERT_THAT(result, Failed());
    // Without the unsynced buffer of `scan_file`, the characters that `ungetc`
    // can't put back are lost, and the scan fails because the sync failed.
    // Which characters can be put back depends on the C library and the buffer
    // size. On POSIX, the rest is restored by seeking back in the file.
    if (result.error().code() == scn::scan_error::invalid_source_state) {
#if SCN_POSIX
        FAIL() << "seeking back in a regular file restores the characters";
#else
        GTEST_SKIP() << "ungetc can't put back all of the characters";
#endif
    }
    EXPECT_EQ(result.error().code(), scn::scan_error::invalid_scanned_value);
    EXPECT_EQ(file.read_rest(), "123 456 abc\ndef");
}

TEST_P(FileRealTest, RawFileInputLongerThanBuffer)
{
    auto file = make_file(make_many_numbers(2000));
    ASSERT_TRUE(file.handle());
    for (int i = 0; i < 2000; ++i) {
        auto result = scn::scan<int>(file.handle(), "{}");
        ASSERT_THAT(result, Succeeded()) << i;
        ASSERT_EQ(result->value(), i);
    }
    EXPECT_EQ(file.read_rest(), " end");
}

}  // namespace

SCN_GCC_COMPAT_POP
