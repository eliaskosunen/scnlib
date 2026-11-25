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

#include <scn/istream.h>
#include <scn/xchar.h>

#include "../test_common.h"

#include "../../common/fake_streambufs.h"
#include "../../common/source_io.h"

#if !SCN_DISABLE_IOSTREAM

#include <array>
#include <limits>

namespace {

using namespace scn::test;

using testing::FieldsAre;

TEST(StreambufTest, NullStreambuf)
{
    std::istream stream{nullptr};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int>(wrapper, "{}");
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
}

TEST(StreambufTest, StreambufWithHugeAvailableCount)
{
    unbuffered_streambuf buf{"12 34",
                             std::numeric_limits<std::streamsize>::max()};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [a, b] = result->values();
    EXPECT_EQ(a, 12);
    EXPECT_EQ(b, 34);
}

TEST(StreambufTest, StreambufWithHugeAvailableCountLongInput)
{
    const std::string word(10000, 'a');
    unbuffered_streambuf buf{word + " 34",
                             std::numeric_limits<std::streamsize>::max()};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<std::string, int>(wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [str, num] = result->values();
    EXPECT_EQ(str, word);
    EXPECT_EQ(num, 34);
}

TEST(StreambufTest, StreambufWithoutPutbackConsecutiveScans)
{
    unbuffered_streambuf buf{"12 34"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    auto first = scn::scan<int>(wrapper, "{}");
    ASSERT_THAT(first, Succeeded());
    EXPECT_EQ(first->value(), 12);

    auto second = scn::scan<int>(wrapper, "{}");
    ASSERT_THAT(second, Succeeded());
    EXPECT_EQ(second->value(), 34);
}

TEST(StreambufTest, StreambufWithoutPutbackFailedScan)
{
    unbuffered_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    // The characters read by the failed scan can't be put back,
    // so they are stored in the wrapper
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_FALSE(wrapper.unsynced().empty());
    EXPECT_FALSE(wrapper.stream().has_value());
    EXPECT_EQ(read_rest(wrapper, buf), "12 x tail");
}

// The streambuf can put back only one character, so the rest of what a failed
// scan read is restored by seeking back.
TEST(StreambufTest, SeekableStreambufWithLimitedPutbackFailedScan)
{
    struct test_case {
        std::string data;
        std::size_t chunk_size;
        scn::scan_error::code_t error;
    };
    const std::array<test_case, 2> test_cases{{
        // Reads to the end: only one character can be put back
        {"12", 4096, scn::scan_error::end_of_input},
        // A refill in the middle: the first character can't be put back
        {"12 x tail", 2, scn::scan_error::invalid_scanned_value},
    }};
    for (const auto& [data, chunk_size, error] : test_cases) {
        limited_putback_streambuf<char> buf{data, 1, seek_behavior::correct,
                                            chunk_size};
        std::istream stream{&buf};
        scn::scan_istream wrapper{stream};
        auto result = scn::scan<int, int>(wrapper, "{} {}");
        ASSERT_THAT(result, FailedWith(error)) << data;
#if !SCN_WINDOWS
        EXPECT_TRUE(wrapper.unsynced().empty()) << data;
#endif
        EXPECT_EQ(read_rest(wrapper, buf), data);
    }
}

TEST(StreambufTest, NonSeekableStreambufWithLimitedPutbackFailedScan)
{
    limited_putback_streambuf<char> buf{"12", 1, seek_behavior::none};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
    EXPECT_EQ(wrapper.unsynced(), "1");
    EXPECT_EQ(read_rest(buf), "2");
}

// A seek that doesn't end up where it should is undone, and the wrapper keeps
// the characters that couldn't be put back
TEST(StreambufTest, LyingSeekableStreambufWithLimitedPutbackFailedScan)
{
    for (auto seek : {seek_behavior::relative_doesnt_move,
                      seek_behavior::relative_one_short}) {
        // After a seek one character short, the characters read again are the
        // same ones ('1') that should have been put back.
        // Only the position after reading them tells that the seek went wrong.
        SCOPED_TRACE(name(seek));
        limited_putback_streambuf<char> buf{"1111111", 1, seek};
        std::istream stream{&buf};
        scn::scan_istream wrapper{stream};
        auto result = scn::scan<int, int>(wrapper, "{} {}");
        ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
        // The same characters as with a streambuf that can't seek
        EXPECT_EQ(wrapper.unsynced(), "111111");
        EXPECT_EQ(read_rest(buf), "1");
    }
}

// If undoing a seek that ended up in the wrong place fails, the position in
// the stream is unknown, so syncing fails
TEST(StreambufTest, SeekableStreambufWithFailingUndoSeek)
{
#if SCN_WINDOWS
    GTEST_SKIP() << "No seeking on Windows";
#else
    limited_putback_streambuf<char> buf{"1111111", 1,
                                        seek_behavior::relative_one_short};
    buf.seekpos_fails = true;
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_FALSE(wrapper.unsynced().empty());
    EXPECT_FALSE(wrapper.sync());
    EXPECT_FALSE(wrapper.unsynced().empty());
#endif
}

// Positions in a variable-width encoding (`encoding() == 0`) aren't
// character counts, so no seek is attempted
TEST(StreambufTest, WideStreambufWithVariableWidthEncoding)
{
    limited_putback_streambuf<wchar_t> buf{L"12", 1, seek_behavior::correct};
    buf.pubimbue(
        std::locale(std::locale::classic(), new codecvt_with_encoding{0}));
    std::wistream stream{&buf};
    scn::wscan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, L"{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
    EXPECT_EQ(buf.seekoff_calls, 0);
    EXPECT_EQ(wrapper.unsynced(), L"1");
    EXPECT_EQ(read_rest(buf), L"2");
}

TEST(StreambufTest, WideStreambufWithFixedWidthEncoding)
{
    limited_putback_streambuf<wchar_t> buf{L"12", 1, seek_behavior::correct};
    buf.pubimbue(
        std::locale(std::locale::classic(), new codecvt_with_encoding{1}));
    std::wistream stream{&buf};
    scn::wscan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, L"{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
#if !SCN_WINDOWS
    EXPECT_TRUE(wrapper.unsynced().empty());
#endif
    EXPECT_EQ(read_rest(wrapper, buf), L"12");
}

TEST(StreambufTest, StreambufOverpromisingAvailableCharacters)
{
    overpromising_streambuf buf{"12 34"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [a, b] = result->values();
    EXPECT_EQ(a, 12);
    EXPECT_EQ(b, 34);
}

TEST(StreambufTest, StreambufWithoutBulkReads)
{
    no_bulk_read_streambuf buf{"12 34"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [a, b] = result->values();
    EXPECT_EQ(a, 12);
    EXPECT_EQ(b, 34);
}
}  // namespace

#endif  // !SCN_DISABLE_IOSTREAM
