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

#include <scn/impl.h>

#include "../test_common.h"
#include "../test_locale.h"

#include "../../common/source_io.h"

#include "file_buffer_mocks.h"

#include <cstring>
#include <locale>

#if SCN_POSIX
#include <unistd.h>
#endif

namespace {

using namespace scn::test;

struct custom_type {
    int a{}, b{};
};

#if SCN_TEST_HAS_FOPENCOOKIE
// A file that returns EOF or an error once in the middle of its contents,
// like a terminal receiving Ctrl-D
struct interrupted_contents {
    std::string before{"123"};
    std::string after{"456 rest"};
    bool fail_with_error{false};
    int interruptions{0};
};

ssize_t read_with_interruption(void* cookie, char* buf, std::size_t size)
{
    auto& state = *static_cast<interrupted_contents*>(cookie);
    if (!state.before.empty()) {
        const auto n = std::min(size, state.before.size());
        std::memcpy(buf, state.before.data(), n);
        state.before.erase(0, n);
        return static_cast<ssize_t>(n);
    }
    if (state.interruptions == 0) {
        ++state.interruptions;
        if (state.fail_with_error) {
            errno = EIO;
            return -1;
        }
        return 0;
    }
    const auto n = std::min(size, state.after.size());
    std::memcpy(buf, state.after.data(), n);
    state.after.erase(0, n);
    return static_cast<ssize_t>(n);
}

class InterruptedFileTest : public testing::Test {
protected:
    void open(bool fail_with_error)
    {
        m_state.fail_with_error = fail_with_error;
        // Only the read callback is set: no writing, seeking or closing
        cookie_io_functions_t functions{read_with_interruption, nullptr,
                                        nullptr, nullptr};
        m_handle = ::fopencookie(&m_state, "r", functions);
    }
    void TearDown() override
    {
        if (m_handle) {
            std::fclose(m_handle);
        }
    }

    interrupted_contents m_state;
    std::FILE* m_handle{nullptr};
};
#endif  // SCN_TEST_HAS_FOPENCOOKIE

}  // namespace

template <>
struct scn::scanner<custom_type> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> decltype(pctx.begin())
    {
        return pctx.begin();
    }

    template <typename Ctx>
    auto scan(custom_type& val, Ctx& ctx) const
        -> scn::scan_expected<typename Ctx::iterator>
    {
        auto res = scn::scan<int, int>(ctx.range(), "{} {}");
        if (!res) {
            return scn::unexpected(res.error());
        }
        std::tie(val.a, val.b) = res->values();
        return res->begin();
    }
};

#if !SCN_DISABLE_LOCALE
namespace {
// Records the decimal point of the locale it's scanned with, or `?` if the scan
// has no locale. It doesn't consume anything from the source.
struct decimal_point_probe {
    char decimal_point{};
};
}  // namespace

template <>
struct scn::scanner<decimal_point_probe> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> decltype(pctx.begin())
    {
        return pctx.begin();
    }

    template <typename Ctx>
    auto scan(decimal_point_probe& val, Ctx& ctx) const
        -> scn::scan_expected<typename Ctx::iterator>
    {
        if (!ctx.locale()) {
            val.decimal_point = '?';
        }
        else {
            val.decimal_point = std::use_facet<std::numpunct<char>>(
                                    ctx.locale().template get<std::locale>())
                                    .decimal_point();
        }
        return ctx.begin();
    }
};
#endif  // !SCN_DISABLE_LOCALE

namespace {
using testing::FieldsAre;

template <typename File, chunking_method Method>
struct param {
    using file_type = File;
    static constexpr chunking_method method = Method;
};

// Chunking doesn't affect unbuffered files: they're read one char at a time
using FileBufferTypes =
    ::testing::Types<param<unbuffered_mock_file, chunking_method::by_all>,
                     param<buffered_mock_file, chunking_method::by_all>,
                     param<buffered_mock_file, chunking_method::by_line>,
                     param<buffered_mock_file, chunking_method::by_word>,
                     param<buffered_mock_file, chunking_method::by_char>,
                     param<buffered_mock_file, chunking_method::by_8bytes>>;

template <typename T>
struct FileTestP : public testing::Test {
protected:
    using file_type = typename T::file_type;
    using buffer_type = mock_file_buffer<file_type>;
    using range_type = typename buffer_type::range_type;
    static constexpr chunking_method method = T::method;

    range_type& get(const std::string& input)
    {
        m_file.emplace(chunk_up(input, method));
        return next_scan();
    }

    // Like a new call to `scn::scan` with the same file:
    // the old buffer is synced and destroyed, and a new one is created.
    // Characters that couldn't be put back would be lost.
    range_type& next_scan()
    {
        m_range.reset();
        m_buffer.reset();
        m_buffer = std::make_unique<buffer_type>(*m_file);
        m_range.emplace(m_buffer->get());
        return *m_range;
    }

    template <typename Res>
    std::string get_remainder(const Res& res)
    {
        std::string out{};
        for (char ch : res) {
            out.push_back(ch);
        }
        return out;
    }

    // What would be read next with this file,
    // including the characters that couldn't be put back into it
    std::string get_file_remainder() const
    {
        return m_buffer->unsynced() + m_file->remaining();
    }

    // How far the file was read.
    // A buffered file is read in whole chunks.
    testing::AssertionResult check_reached(const std::string& expected) const
    {
        if constexpr (file_type::is_buffered) {
            return scn::test::check_that(
                m_file->reached(),
                testing::Eq(m_file->chunks_covering(expected)));
        }
        else {
            return scn::test::check_that(m_file->reached(),
                                         testing::Eq(expected));
        }
    }
    // What couldn't be put back into the file.
    // A buffered file needs to put back less, depending on the chunking.
    testing::AssertionResult check_unsynced(const std::string& expected) const
    {
        if constexpr (file_type::is_buffered) {
            return scn::test::check_that(
                expected, testing::StartsWith(m_buffer->unsynced()));
        }
        else {
            return scn::test::check_that(m_buffer->unsynced(),
                                         testing::Eq(expected));
        }
    }

    std::optional<file_type> m_file;
    // Not std::optional: that triggers -Wmaybe-uninitialized false positives
    std::unique_ptr<buffer_type> m_buffer;
    std::optional<range_type> m_range;
};

TYPED_TEST_SUITE(FileTestP, FileBufferTypes);

TYPED_TEST(FileTestP, OneChar)
{
    auto& range = this->get("abc\ndef");
    auto result = scn::scan<char>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 'a');
    EXPECT_TRUE(this->check_reached("a"));
    EXPECT_EQ(this->get_file_remainder(), "bc\ndef");
    EXPECT_EQ(this->get_remainder(*result), "bc\ndef");
}

TYPED_TEST(FileTestP, OneInteger)
{
    auto& range = this->get("123\n");
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_TRUE(this->check_reached("123\n"));
    EXPECT_EQ(this->get_file_remainder(), "\n");
    EXPECT_EQ(this->get_remainder(*result), "\n");
}

TYPED_TEST(FileTestP, TwoIntegers)
{
    auto& range = this->get("123\n456");
    auto result = scn::scan<int, int>(range, "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [a, b] = result->values();
    EXPECT_EQ(a, 123);
    EXPECT_EQ(b, 456);
    EXPECT_TRUE(this->check_reached("123\n456"));
    EXPECT_EQ(result->begin(), result->end());
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, ThreeIntegers)
{
    auto& range = this->get("123 456\n789");
    auto result = scn::scan<int, int, int>(range, "{} {} {}");
    ASSERT_THAT(result, Succeeded());
    auto [a, b, c] = result->values();
    EXPECT_EQ(a, 123);
    EXPECT_EQ(b, 456);
    EXPECT_EQ(c, 789);
    EXPECT_TRUE(this->check_reached("123 456\n789"));
    EXPECT_EQ(result->begin(), result->end());
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, LeftoverString)
{
    auto& range = this->get("abc\ndef");
    auto result = scn::scan<std::string>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "abc");
    EXPECT_TRUE(this->check_reached("abc\n"));
    EXPECT_EQ(this->get_file_remainder(), "\ndef");
    EXPECT_EQ(this->get_remainder(*result), "\ndef");
}

TYPED_TEST(FileTestP, PutbackAll1)
{
    auto& range = this->get("abc");
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("a"));
    EXPECT_EQ(this->get_file_remainder(), "abc");
}

TYPED_TEST(FileTestP, PutbackAll2)
{
    auto& range = this->get("123 abc");
    auto result = scn::scan<int, int>(range, "{} {}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("123 a"));
    EXPECT_EQ(this->get_file_remainder(), "123 abc");
}

TYPED_TEST(FileTestP, PutbackAll3)
{
    auto& range = this->get("123 456 abc\ndef");
    auto result = scn::scan<int, int, int>(range, "{} {} {}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("123 456 a"));
    EXPECT_EQ(this->get_file_remainder(), "123 456 abc\ndef");
}

TYPED_TEST(FileTestP, CustomType)
{
    auto& range = this->get("123 456");
    auto result = scn::scan<custom_type>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), FieldsAre(123, 456));
    EXPECT_TRUE(this->check_reached("123 456"));
    EXPECT_EQ(result->begin(), result->end());
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, CustomTypeFail1)
{
    auto& range = this->get("123 abc");
    auto result = scn::scan<custom_type>(range, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("123 a"));
    EXPECT_EQ(this->get_file_remainder(), "123 abc");
}

TYPED_TEST(FileTestP, CustomTypeFail2)
{
    auto& range = this->get("abc def");
    auto result = scn::scan<custom_type>(range, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("a"));
    EXPECT_EQ(this->get_file_remainder(), "abc def");
}

TYPED_TEST(FileTestP, EmptyFile)
{
    auto& range = this->get("");
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, EndOfFileBeforeAllValues)
{
    auto& range = this->get("123 456");
    auto result = scn::scan<int, int, int>(range, "{} {} {}");
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(this->get_file_remainder(), "123 456");
}

TYPED_TEST(FileTestP, ConsecutiveScans)
{
    auto& first_range = this->get("123 abc\n456 def");
    auto first = scn::scan<int, std::string>(first_range, "{} {}");
    ASSERT_THAT(first, Succeeded());
    EXPECT_THAT(first->values(), FieldsAre(123, "abc"));

    auto& second_range = this->next_scan();
    auto second = scn::scan<int, std::string>(second_range, "{} {}");
    ASSERT_THAT(second, Succeeded());
    EXPECT_THAT(second->values(), FieldsAre(456, "def"));
    EXPECT_EQ(this->get_file_remainder(), "");

    auto& third_range = this->next_scan();
    auto third = scn::scan<int>(third_range, "{}");
    ASSERT_THAT(third, FailedWith(scn::scan_error::end_of_input));
}

TYPED_TEST(FileTestP, ConsecutiveScansAfterFailure)
{
    auto& first_range = this->get("123 abc 456");
    auto first = scn::scan<int, int>(first_range, "{} {}");
    ASSERT_THAT(first, Failed());

    auto& second_range = this->next_scan();
    auto second = scn::scan<int, std::string, int>(second_range, "{} {} {}");
    ASSERT_THAT(second, Succeeded());
    EXPECT_THAT(second->values(), FieldsAre(123, "abc", 456));
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, ManyValues)
{
    std::string input{};
    for (int i = 0; i < 200; ++i) {
        input += std::to_string(i * 37) + (i % 10 == 9 ? "\n" : " ");
    }
    input += "end";

    auto* range = &this->get(input);
    for (int i = 0; i < 200; ++i) {
        auto result = scn::scan<int>(*range, "{}");
        ASSERT_THAT(result, Succeeded()) << i;
        EXPECT_EQ(result->value(), i * 37);
        range = &this->next_scan();
    }
    auto end = scn::scan<std::string>(*range, "{}");
    ASSERT_THAT(end, Succeeded());
    EXPECT_EQ(end->value(), "end");
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, PutbackFail1)
{
    auto& range = this->get("123");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_TRUE(this->check_reached("123"));
    EXPECT_TRUE(this->check_unsynced(""));
    EXPECT_EQ(this->get_file_remainder(), "");
    EXPECT_EQ(this->get_remainder(*result), "");
}

TYPED_TEST(FileTestP, PutbackFail2)
{
    auto& range = this->get("123\n456");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<int, int>(range, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(123, 456));
    EXPECT_TRUE(this->check_reached("123\n456"));
    EXPECT_TRUE(this->check_unsynced(""));
    EXPECT_EQ(this->get_file_remainder(), "");
    EXPECT_EQ(this->get_remainder(*result), "");
}

TYPED_TEST(FileTestP, PutbackFailWithError1)
{
    auto& range = this->get("abc");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("a"));
    EXPECT_TRUE(this->check_unsynced("a"));
    EXPECT_EQ(this->get_file_remainder(), "abc");
}

TYPED_TEST(FileTestP, PutbackFailWithError2)
{
    auto& range = this->get("123\nabc");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<int, int>(range, "{} {}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("123\na"));
    EXPECT_TRUE(this->check_unsynced("123\na"));
    EXPECT_EQ(this->get_file_remainder(), "123\nabc");
}

TYPED_TEST(FileTestP, PutbackFailWithCustomType)
{
    auto& range = this->get("123 456");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<custom_type>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->value(), FieldsAre(123, 456));
    EXPECT_TRUE(this->check_reached("123 456"));
    EXPECT_TRUE(this->check_unsynced(""));
    EXPECT_EQ(this->get_file_remainder(), "");
    EXPECT_EQ(this->get_remainder(*result), "");
}

TYPED_TEST(FileTestP, PutbackFailWithCustomTypeFail1)
{
    auto& range = this->get("123 abc");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<custom_type>(range, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("123 a"));
    EXPECT_TRUE(this->check_unsynced("123 a"));
    EXPECT_EQ(this->get_file_remainder(), "123 abc");
}

TYPED_TEST(FileTestP, PutbackFailWithCustomTypeFail2)
{
    auto& range = this->get("abc def");
    this->m_file->fail_all_putbacks = true;

    auto result = scn::scan<custom_type>(range, "{}");
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("a"));
    EXPECT_TRUE(this->check_unsynced("a"));
    EXPECT_EQ(this->get_file_remainder(), "abc def");
}

#if !SCN_DISABLE_LOCALE
TYPED_TEST(FileTestP, LocaleWithSingleArgument)
{
    auto& range = this->get("abc");
    auto result = scn::scan<decimal_point_probe>(
        make_decimal_comma_locale<char>(), range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().decimal_point, ',');
    EXPECT_EQ(this->get_file_remainder(), "abc");
}

TYPED_TEST(FileTestP, NoLocaleWithSingleArgument)
{
    auto& range = this->get("abc");
    auto result = scn::scan<decimal_point_probe>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().decimal_point, '?');
    EXPECT_EQ(this->get_file_remainder(), "abc");
}
#endif  // !SCN_DISABLE_LOCALE

TYPED_TEST(FileTestP, ScanValue)
{
    auto& range = this->get("123 456");
    auto result = scn::scan_value<int>(range);
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_TRUE(this->check_reached("123 "));
    EXPECT_EQ(this->get_file_remainder(), " 456");
    EXPECT_EQ(this->get_remainder(*result), " 456");
}

TYPED_TEST(FileTestP, ScanValueToEnd)
{
    auto& range = this->get("123");
    auto result = scn::scan_value<int>(range);
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_TRUE(this->check_reached("123"));
    EXPECT_EQ(this->get_file_remainder(), "");
}

TYPED_TEST(FileTestP, ScanValueFail)
{
    auto& range = this->get("abc 123");
    auto result = scn::scan_value<int>(range);
    ASSERT_THAT(result, Failed());
    EXPECT_TRUE(this->check_reached("a"));
    EXPECT_EQ(this->get_file_remainder(), "abc 123");
}

TYPED_TEST(FileTestP, ScanValueFailWithPutbackFailure)
{
    auto& range = this->get("abc 123");
    this->m_file->fail_all_putbacks = true;
    auto result = scn::scan_value<int>(range);
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(this->get_file_remainder(), "abc 123");
}

TYPED_TEST(FileTestP, ConsecutiveScanValues)
{
    auto& first_range = this->get("123 abc 456");
    auto first = scn::scan_value<int>(first_range);
    ASSERT_THAT(first, Succeeded());
    EXPECT_EQ(first->value(), 123);

    auto& failed_range = this->next_scan();
    auto failed = scn::scan_value<int>(failed_range);
    ASSERT_THAT(failed, Failed());
    EXPECT_EQ(this->get_file_remainder(), " abc 456");

    auto& word_range = this->next_scan();
    auto word = scn::scan_value<std::string>(word_range);
    ASSERT_THAT(word, Succeeded());
    EXPECT_EQ(word->value(), "abc");

    auto& last_range = this->next_scan();
    auto last = scn::scan_value<int>(last_range);
    ASSERT_THAT(last, Succeeded());
    EXPECT_EQ(last->value(), 456);
    EXPECT_EQ(this->get_file_remainder(), "");

    auto& end_range = this->next_scan();
    auto end = scn::scan_value<int>(end_range);
    ASSERT_THAT(end, FailedWith(scn::scan_error::end_of_input));
}

TYPED_TEST(FileTestP, ReadErrorOnEmptyFile)
{
    auto& range = this->get("");
    this->m_file->read_error_at_end = true;
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
}

TYPED_TEST(FileTestP, ReadErrorWhenScanEndsBeforeEnd)
{
    auto& range = this->get("123 456");
    this->m_file->read_error_at_end = true;
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_EQ(this->get_file_remainder(), " 456");
}

// The end of an integer is only known after reading past it, so a read error at
// the end of the file fails the scan, even though all the digits were read.
TYPED_TEST(FileTestP, ReadErrorWhenScanReachesEnd)
{
    auto& range = this->get("123");
    this->m_file->read_error_at_end = true;
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_EQ(this->get_file_remainder(), "123");
}

// If the file is seekable, what couldn't be put back after a failed scan is
// restored by seeking back
template <typename T>
struct FileSeekTestP : public testing::Test {
protected:
    using file_type = typename T::file_type;

    struct outcome {
        scn::scan_error::code_t error;
        std::string unsynced;
        std::string remaining;
    };

    // Scans two integers from `input`, which must fail
    template <bool HasUnsynced>
    outcome failed_scan(const std::string& input,
                        std::size_t putback_limit,
                        seek_behavior seek)
    {
        file_type file{chunk_up(input, T::method)};
        file.putback_limit = putback_limit;
        file.seek = seek;
        mock_file_buffer<file_type, HasUnsynced> buffer{file};
        auto range = buffer.get();
        auto result = scn::scan<int, int>(range, "{} {}");
        auto error = scn::scan_error::max_error;
        if (!result) {
            error = result.error().code();
        }
        return {error, buffer.unsynced(), file.remaining()};
    }
};

TYPED_TEST_SUITE(FileSeekTestP, FileBufferTypes);

constexpr std::size_t putback_limits[] = {0, 1};

TYPED_TEST(FileSeekTestP, SeekableWithUnsynced)
{
    const std::string input{"123 abc def"};
    for (std::size_t limit : putback_limits) {
        auto out = this->template failed_scan<true>(input, limit,
                                                    seek_behavior::correct);
        EXPECT_EQ(out.error, scn::scan_error::invalid_scanned_value) << limit;
        EXPECT_EQ(out.unsynced, "") << limit;
        EXPECT_EQ(out.remaining, input) << limit;
    }
}

TYPED_TEST(FileSeekTestP, SeekableWithoutUnsynced)
{
    const std::string input{"123 abc def"};
    for (std::size_t limit : putback_limits) {
        auto out = this->template failed_scan<false>(input, limit,
                                                     seek_behavior::correct);
        EXPECT_EQ(out.error, scn::scan_error::invalid_scanned_value) << limit;
        EXPECT_EQ(out.remaining, input) << limit;
    }
}

TYPED_TEST(FileSeekTestP, NonSeekableWithUnsynced)
{
    const std::string input{"123 abc def"};
    for (std::size_t limit : putback_limits) {
        auto out =
            this->template failed_scan<true>(input, limit, seek_behavior::none);
        EXPECT_EQ(out.error, scn::scan_error::invalid_scanned_value) << limit;
        EXPECT_EQ(out.unsynced + out.remaining, input) << limit;
        if constexpr (!TestFixture::file_type::is_buffered) {
            EXPECT_NE(out.unsynced, "") << limit;
        }
    }
}

TYPED_TEST(FileSeekTestP, NonSeekableWithoutUnsynced)
{
    const std::string input{"123 abc def"};
    for (std::size_t limit : putback_limits) {
        // Depending on the chunking, a buffered file may not need putback
        const auto with_unsynced =
            this->template failed_scan<true>(input, limit, seek_behavior::none);
        auto out = this->template failed_scan<false>(input, limit,
                                                     seek_behavior::none);
        if (with_unsynced.unsynced.empty()) {
            EXPECT_EQ(out.error, scn::scan_error::invalid_scanned_value)
                << limit;
            EXPECT_EQ(out.remaining, input) << limit;
        }
        else {
            EXPECT_EQ(out.error, scn::scan_error::invalid_source_state)
                << limit;
        }
    }
}

// A seek that doesn't end up where it should is undone
TYPED_TEST(FileSeekTestP, LyingSeek)
{
    // After a seek one character short, the characters read again are the same
    // as the ones that should be put back. Only the position after reading them
    // tells the difference.
    const std::string input{"1111111"};
    const auto expected_with_unsynced =
        this->template failed_scan<true>(input, 1, seek_behavior::none);
    const auto expected_without_unsynced =
        this->template failed_scan<false>(input, 1, seek_behavior::none);
    EXPECT_EQ(
        expected_with_unsynced.unsynced + expected_with_unsynced.remaining,
        input);

    for (auto seek : {seek_behavior::relative_doesnt_move,
                      seek_behavior::relative_one_short}) {
        SCOPED_TRACE(name(seek));
        const auto with_unsynced =
            this->template failed_scan<true>(input, 1, seek);
        EXPECT_EQ(with_unsynced.error, expected_with_unsynced.error);
        EXPECT_EQ(with_unsynced.unsynced, expected_with_unsynced.unsynced);
        EXPECT_EQ(with_unsynced.remaining, expected_with_unsynced.remaining);

        const auto without_unsynced =
            this->template failed_scan<false>(input, 1, seek);
        EXPECT_EQ(without_unsynced.error, expected_without_unsynced.error);
        EXPECT_EQ(without_unsynced.remaining,
                  expected_without_unsynced.remaining);
    }
}

// If the seek is wrong and undoing it fails too, the position in the file is
// unknown, so the scan fails with an invalid source state
TYPED_TEST(FileSeekTestP, UndoSeekFails)
{
    const std::string input{"1111111"};
    const auto out = this->template failed_scan<true>(
        input, 1, seek_behavior::relative_one_short_no_restore);
    EXPECT_EQ(out.error, scn::scan_error::invalid_source_state);
    // The characters that couldn't be put back are kept, so that the next scan
    // can read them
    EXPECT_NE(out.unsynced, "");
}

struct fake_seek_source {
    std::string contents;
    std::size_t position;
    bool seek_back_works{true};
    bool seek_to_works{true};
    bool lies{false};

    std::optional<std::size_t> tell() const
    {
        return position;
    }
    std::optional<std::size_t> seek_back(std::ptrdiff_t n)
    {
        if (!seek_back_works) {
            return std::nullopt;
        }
        const auto target = position - static_cast<std::size_t>(n);
        position = lies ? target + 1 : target;
        return target;
    }
    bool seek_to(std::size_t pos)
    {
        if (!seek_to_works) {
            return false;
        }
        position = pos;
        return true;
    }
    std::optional<char> read_one()
    {
        if (position >= contents.size()) {
            return std::nullopt;
        }
        return contents[position++];
    }
};

// The buffer has read 6 characters, but the scan consumed only the first 4.
// The last 2 are owed to the source, which is seeked back over them.
TEST(BufferSyncSeekFallbackTest, Outcomes)
{
    const auto run = [](fake_seek_source& source) {
        std::string view_storage{"abcdef"};
        std::string_view view{view_storage.data(), view_storage.size()};
        std::string putback_buffer;
        const auto result = scn::impl::buffer_sync_seek_fallback<char>(
            4, 6, view, putback_buffer, source);
        // The view is only trimmed to the synced position if the seek is kept
        if (result != 4) {
            EXPECT_EQ(view, "abcdef");
        }
        else {
            EXPECT_EQ(view, "abcd");
        }
        return result;
    };

    fake_seek_source ok{"abcdef", 6};
    EXPECT_EQ(run(ok), 4);
    EXPECT_EQ(ok.position, 4u);

    fake_seek_source lying{"abcdef", 6};
    lying.lies = true;
    EXPECT_EQ(run(lying), 6);
    EXPECT_EQ(lying.position, 6u);

    fake_seek_source lying_no_restore{"abcdef", 6};
    lying_no_restore.lies = true;
    lying_no_restore.seek_to_works = false;
    EXPECT_EQ(run(lying_no_restore), scn::impl::sync_position_unknown);

    fake_seek_source no_seek_back_no_restore{"abcdef", 6};
    no_seek_back_no_restore.seek_back_works = false;
    no_seek_back_no_restore.seek_to_works = false;
    EXPECT_EQ(run(no_seek_back_no_restore), scn::impl::sync_position_unknown);

    // Seeking back fails, so the source stays at position 6
    fake_seek_source no_seek_back{"abcdef", 6};
    no_seek_back.seek_back_works = false;
    EXPECT_EQ(run(no_seek_back), 6);
}

#if SCN_POSIX
TEST(StdioFileInterfaceTest, SeekInRegularFile)
{
    const auto temporary_file = make_temporary_file("abcdef");
    ASSERT_TRUE(temporary_file);
    {
        scn::impl::stdio_file_interface file{temporary_file.get()};
        file.lock();
        EXPECT_EQ(file.read_one().value_or('\0'), 'a');
        EXPECT_EQ(file.read_one().value_or('\0'), 'b');
        EXPECT_EQ(file.read_one().value_or('\0'), 'c');
        const auto now = file.tell();
        ASSERT_TRUE(now);
        EXPECT_EQ(*now, 3);
        const auto target = file.seek_back(2);
        ASSERT_TRUE(target);
        EXPECT_EQ(*target, 1);
        EXPECT_EQ(file.read_one().value_or('\0'), 'b');
        EXPECT_TRUE(file.seek_to(*now));
        EXPECT_EQ(file.read_one().value_or('\0'), 'd');
        file.unlock();
    }
}

// A seek on a character device like /dev/null succeeds without doing anything,
// so `tell` has to report the file as not seekable
TEST(StdioFileInterfaceTest, CharacterDeviceIsNotSeekable)
{
    std::FILE* handle = std::fopen("/dev/null", "r");
    ASSERT_TRUE(handle);
    {
        scn::impl::stdio_file_interface file{handle};
        file.lock();
        EXPECT_FALSE(file.tell());
        file.unlock();
    }
    std::fclose(handle);
}

TEST(StdioFileInterfaceTest, PipeIsNotSeekable)
{
    pipe_with_contents pipe{""};
    ASSERT_TRUE(pipe.valid());
    const auto handle = open_read_end(pipe.release_read_fd());
    ASSERT_TRUE(handle);
    scn::impl::stdio_file_interface file{handle.get()};
    file.lock();
    EXPECT_FALSE(file.tell());
    file.unlock();
}
#endif  // SCN_POSIX

// `read_one` clears the EOF and error flags before it reads, so the buffer
// must not use it to retry a refill that just failed
TEST(BufferedFileTest, NoReadOneAfterFailedRefill)
{
    buffered_mock_file file{{"123"}};
    mock_file_buffer buffer{file};
    auto range = buffer.get();
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_EQ(file.remaining(), "");
    EXPECT_EQ(file.read_one_calls, 0);
}

TEST(BufferedFileTest, NoReadOneAfterFailedRefillWithError)
{
    buffered_mock_file file{{"123"}};
    file.read_error_at_end = true;
    mock_file_buffer buffer{file};
    auto range = buffer.get();
    auto result = scn::scan<int>(range, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_EQ(file.read_one_calls, 0);
}

#if SCN_TEST_HAS_FOPENCOOKIE
TEST_F(InterruptedFileTest, DataAfterEofIsNotJoined)
{
    open(/*fail_with_error=*/false);
    ASSERT_TRUE(m_handle);
    scn::scan_file source{m_handle};
    auto result = scn::scan<int>(source, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_NE(std::feof(m_handle), 0);
}

TEST_F(InterruptedFileTest, DataAfterErrorIsNotJoined)
{
    open(/*fail_with_error=*/true);
    ASSERT_TRUE(m_handle);
    scn::scan_file source{m_handle};
    auto result = scn::scan<int>(source, "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_NE(std::ferror(m_handle), 0);
}
#endif  // SCN_TEST_HAS_FOPENCOOKIE

}  // namespace
