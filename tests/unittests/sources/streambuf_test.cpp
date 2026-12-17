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

// Scans two integers from `data`, which fails with `error`. The streambuf can
// put back only one character, so the rest of what the scan read is
// restored by seeking back.
testing::AssertionResult check_limited_putback_failed_scan(
    const std::string& data,
    std::size_t chunk_size,
    scn::scan_error::code_t error)
{
    limited_putback_streambuf<char> buf{data, 1, seek_behavior::correct,
                                        chunk_size};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    if (result || result.error().code() != error) {
        return testing::AssertionFailure()
               << "Scanning " << testing::PrintToString(data)
               << " didn't fail with the expected error";
    }
#if !SCN_WINDOWS
    if (!wrapper.unsynced().empty()) {
        return testing::AssertionFailure()
               << "Scanning " << testing::PrintToString(data)
               << " left characters unsynced";
    }
#endif
    if (read_rest(wrapper, buf) != data) {
        return testing::AssertionFailure()
               << "Scanning " << testing::PrintToString(data)
               << " lost characters from the stream";
    }
    return testing::AssertionSuccess();
}

// Reads to the end: only one character can be put back
TEST(StreambufTest, SeekableStreambufWithLimitedPutbackFailedScanAtEnd)
{
    EXPECT_TRUE(check_limited_putback_failed_scan(
        "12", 4096, scn::scan_error::end_of_input));
}

// A refill in the middle: the first character can't be put back
TEST(StreambufTest, SeekableStreambufWithLimitedPutbackFailedScanAfterRefill)
{
    EXPECT_TRUE(check_limited_putback_failed_scan(
        "12 x tail", 2, scn::scan_error::invalid_scanned_value));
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

TEST(StreambufTest,
     StreambufOverpromisingAvailableCharactersAndWithoutBulkReads)
{
    overpromising_streambuf overpromising{"12 34"};
    std::istream stream{&overpromising};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, 34));

    no_bulk_read_streambuf no_bulk{"12 34"};
    std::istream other_stream{&no_bulk};
    scn::scan_istream other_wrapper{other_stream};
    auto other_result = scn::scan<int, int>(other_wrapper, "{} {}");
    ASSERT_THAT(other_result, Succeeded());
    EXPECT_THAT(other_result->values(), FieldsAre(12, 34));
}

// Checks that scanning "12 34" succeeds,
// and that " rest" is left in the source
testing::AssertionResult check_scan_succeeds(scn::scan_istream& wrapper,
                                             std::streambuf& buf)
{
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    if (!result) {
        return testing::AssertionFailure()
               << "Scanning failed with error code " << result.error().code();
    }
    if (auto values_result = check_that(result->values(), FieldsAre(12, 34));
        !values_result) {
        return values_result;
    }
    return check_that(read_rest(wrapper, buf), testing::Eq(" rest"));
}

testing::AssertionResult check_scan_with_bad_count(std::streamsize count)
{
    bad_count_streambuf buf{"12 34 rest", count};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    return check_scan_succeeds(wrapper, buf) << "\n  Count: " << count;
}

TEST(StreambufTest, StreambufBulkReadWithBadCount)
{
    EXPECT_TRUE(check_scan_with_bad_count(1000));
    EXPECT_TRUE(check_scan_with_bad_count(-1));
}

#if SCN_HAS_EXCEPTIONS
// The wrapper reports an exception from the streambuf as a source error, like
// `std::istream`, which sets `badbit`
TEST(StreambufTest, StreambufExceptionIsSourceError)
{
    throwing_streambuf buf{"12 34 rest", 0};
    buf.throw_from_underflow_at = 3;
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    auto failed = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(failed, FailedWith(scn::scan_error::invalid_source_state));

    buf.stop_throwing();
    EXPECT_TRUE(check_scan_succeeds(wrapper, buf));
}

TEST(StreambufTest, StreambufExceptionFromBulkReadIsSourceError)
{
    throwing_streambuf buf{"12 34 rest"};
    buf.throw_from_xsgetn = true;
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    auto failed = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(failed, FailedWith(scn::scan_error::invalid_source_state));

    buf.stop_throwing();
    EXPECT_TRUE(check_scan_succeeds(wrapper, buf));
}

// The scan ends on the peeked character, which syncing consumes from the
// stream. An exception from that keeps the characters in the source.
TEST(StreambufTest, StreambufExceptionWhileSyncingKeepsCharacters)
{
    throwing_streambuf buf{"x rest", 0};
    buf.throw_from_uflow_at = 0;
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    auto failed = scn::scan<char>(wrapper, "{}");
    ASSERT_THAT(failed, FailedWith(scn::scan_error::invalid_source_state));

    buf.stop_throwing();
    EXPECT_EQ(read_rest(wrapper, buf), "x rest");
}
#endif  // SCN_HAS_EXCEPTIONS
}  // namespace

#endif  // !SCN_DISABLE_IOSTREAM
