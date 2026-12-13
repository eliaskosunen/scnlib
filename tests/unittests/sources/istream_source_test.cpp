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
#include <sstream>

namespace {

using namespace scn::test;

using testing::FieldsAre;

TEST(IstreamSourceTest, Stringstream)
{
    std::istringstream ss{"123 abc"};
    auto res = scn::scan<int, std::string>(ss, "{} {}");
    ASSERT_THAT(res, Succeeded());
    EXPECT_THAT(res->values(), FieldsAre(123, "abc"));
    EXPECT_EQ(&res->source(), &ss);
}

TEST(IstreamSourceTest, StringstreamMultiline)
{
    std::istringstream ss{"123\n456\n789"};
    auto res1 = scn::scan<int>(ss, "{}");
    ASSERT_THAT(res1, Succeeded());
    EXPECT_EQ(res1->value(), 123);

    auto res2 = scn::scan<int>(ss, "{}");
    ASSERT_THAT(res2, Succeeded());
    EXPECT_EQ(res2->value(), 456);

    auto res3 = scn::scan<int>(ss, "{}");
    ASSERT_THAT(res3, Succeeded());
    EXPECT_EQ(res3->value(), 789);
}

TEST(IstreamSourceTest, StringstreamEOF)
{
    std::istringstream ss{"42"};
    auto res1 = scn::scan<int>(ss, "{}");
    ASSERT_THAT(res1, Succeeded());
    EXPECT_EQ(res1->value(), 42);

    auto res2 = scn::scan<int>(ss, "{}");
    ASSERT_THAT(res2, FailedWith(scn::scan_error::end_of_input));
}

TEST(IstreamSourceTest, StringstreamWithWhitespace)
{
    std::istringstream ss{"  42  "};
    auto res = scn::scan<int>(ss, "{}");
    ASSERT_THAT(res, Succeeded());
    EXPECT_EQ(res->value(), 42);
}

// The scan reads to the end of the file and fails. libc++'s `filebuf` can put
// back only one character after reaching the end, so the rest has to be
// restored by seeking back.
TEST(IstreamSourceTest, IfstreamFailedScanAtEnd)
{
#if SCN_WINDOWS
    GTEST_SKIP() << "No seeking on Windows, and putback is limited there";
#else
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_ifstream.txt"), "12"};
    std::ifstream stream{file.path(), std::ios::binary};
    ASSERT_TRUE(stream.is_open());
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
    EXPECT_TRUE(wrapper.unsynced().empty());

    std::string rest = read_rest(stream);
    EXPECT_EQ(rest, "12");
#endif
}

// The scan fails after reading across several refills of the tiny `filebuf`
// buffer, so it has to put back characters from before the latest refill
TEST(IstreamSourceTest, IfstreamFailedScanAcrossBufferRefill)
{
#if SCN_WINDOWS
    GTEST_SKIP() << "No seeking on Windows, and putback is limited there";
#else
    const std::string input = "1234567890 abcdefghijklmnop";
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_refill.txt"), input};
    std::ifstream stream;
    char buffer[4];
    stream.rdbuf()->pubsetbuf(buffer, sizeof(buffer));
    stream.open(file.path(), std::ios::binary);
    ASSERT_TRUE(stream.is_open());
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_TRUE(wrapper.unsynced().empty());

    std::string rest = read_rest(stream);
    EXPECT_EQ(rest, input);
#endif
}

// A width ends the field, and the scan must not read past it, because that
// could wait for more input from an interactive source such as stdin
TEST(IstreamSourceTest, WidthDoesntReadPastTheField)
{
    for (auto fmt : {"{:3}", "{:.3}", "{:3c}"}) {
        tracking_streambuf buf{"abcdef"};
        std::istream stream{&buf};
        scn::scan_istream wrapper{stream};
        auto result = scn::scan<std::string>(wrapper, scn::runtime_format(fmt));
        ASSERT_THAT(result, Succeeded()) << fmt;
        EXPECT_EQ(result->value(), "abc") << fmt;
        EXPECT_EQ(buf.furthest_read(), 2u) << fmt;
    }

    // U+00E4 is two bytes in UTF-8, but counts as one character toward the
    // width, so the field ends after the third byte
    tracking_streambuf buf{"a\xc3\xa4zz"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<std::string>(wrapper, "{:2}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), "a\xc3\xa4");
    EXPECT_EQ(buf.furthest_read(), 2u);
}

TEST(IstreamSourceTest, SequentialSingleFieldsWithSpecs)
{
    // "{:...}" takes the single-field fast path, "{0:...}" never does.
    // Both must leave the stream at the same position after each scan.
    constexpr std::array<const char*, 2> field_prefixes{"{:", "{0:"};
    for (auto field_prefix : field_prefixes) {
        std::istringstream ss{"ff 12abc  777 xyz"};
        auto format = [&](std::string_view specs) {
            return std::string{field_prefix} + std::string{specs} + "}";
        };

        auto hex = scn::scan<int>(ss, scn::runtime_format(format("x")));
        ASSERT_THAT(hex, Succeeded()) << field_prefix;
        EXPECT_EQ(hex->value(), 0xff);

        auto dec = scn::scan<int>(ss, scn::runtime_format(format(".3d")));
        ASSERT_THAT(dec, Succeeded()) << field_prefix;
        EXPECT_EQ(dec->value(), 12);

        auto str =
            scn::scan<std::string>(ss, scn::runtime_format(format("[a-c]")));
        ASSERT_THAT(str, Succeeded()) << field_prefix;
        EXPECT_EQ(str->value(), "abc");

        auto oct = scn::scan<int>(ss, scn::runtime_format(format("o")));
        ASSERT_THAT(oct, Succeeded()) << field_prefix;
        EXPECT_EQ(oct->value(), 0777);

        auto failed = scn::scan<int>(ss, scn::runtime_format(format("d")));
        EXPECT_THAT(failed, FailedWith(scn::scan_error::invalid_scanned_value))
            << field_prefix;

        std::string rest;
        std::getline(ss, rest);
        EXPECT_EQ(rest, " xyz") << field_prefix;
    }
}

TEST(IstreamSourceTest, UnsyncedCharactersAreReadByTheNextScan)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    auto failed = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(failed, FailedWith(scn::scan_error::invalid_scanned_value));
    ASSERT_FALSE(wrapper.unsynced().empty());

    auto result = scn::scan<int, std::string>(wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, "x"));
    EXPECT_EQ(&result->source(), &wrapper);
}

TEST(IstreamSourceTest, SyncGivesTheUnsyncedCharactersBack)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    EXPECT_TRUE(wrapper.sync());

    ASSERT_THAT((scn::scan<int, int>(wrapper, "{} {}")), Failed());
    const std::string unsynced{wrapper.unsynced()};
    ASSERT_FALSE(unsynced.empty());

    // The streambuf doesn't allow putting back yet, so syncing fails and the
    // characters stay unsynced
    EXPECT_FALSE(wrapper.sync());
    EXPECT_EQ(wrapper.unsynced(), unsynced);
    EXPECT_FALSE(wrapper.stream().has_value());

    buf.putback_budget = 100;
    EXPECT_TRUE(wrapper.sync());
    EXPECT_TRUE(wrapper.unsynced().empty());
    ASSERT_TRUE(wrapper.stream().has_value());
    EXPECT_EQ(*wrapper.stream(), &stream);
    EXPECT_EQ(read_rest(buf), "12 x tail");
}

TEST(IstreamSourceTest, SyncPartially)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    ASSERT_THAT((scn::scan<int, int>(wrapper, "{} {}")), Failed());
    const auto n_unsynced = wrapper.unsynced().size();
    ASSERT_GE(n_unsynced, 2u);

    // With room for only one character, the character that was read last is
    // put back, and the earlier ones stay unsynced
    buf.putback_budget = 1;
    EXPECT_FALSE(wrapper.sync());
    EXPECT_EQ(wrapper.unsynced().size(), n_unsynced - 1);
    EXPECT_FALSE(wrapper.stream().has_value());
    EXPECT_EQ(read_rest(wrapper, buf), "12 x tail");
}

TEST(IstreamSourceTest, ReleaseUnsynced)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};

    EXPECT_TRUE(wrapper.release_unsynced().empty());

    ASSERT_THAT((scn::scan<int, int>(wrapper, "{} {}")), Failed());
    const std::string unsynced{wrapper.unsynced()};
    ASSERT_FALSE(unsynced.empty());

    EXPECT_EQ(wrapper.release_unsynced(), unsynced);
    EXPECT_TRUE(wrapper.unsynced().empty());
    ASSERT_TRUE(wrapper.stream().has_value());
    EXPECT_EQ(*wrapper.stream(), &stream);
    EXPECT_EQ(unsynced + read_rest(buf), "12 x tail");
}

TEST(IstreamSourceTest, MovedFromWrapperHasNoStream)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    ASSERT_THAT((scn::scan<int, int>(wrapper, "{} {}")), Failed());
    const std::string unsynced{wrapper.unsynced()};
    ASSERT_FALSE(unsynced.empty());

    scn::scan_istream moved{std::move(wrapper)};
    EXPECT_EQ(moved.unsynced(), unsynced);
    EXPECT_FALSE(moved.stream().has_value());
    EXPECT_TRUE(wrapper.unsynced().empty());
    ASSERT_TRUE(wrapper.stream().has_value());
    EXPECT_EQ(*wrapper.stream(), nullptr);

    scn::scan_istream assigned{stream};
    assigned = std::move(moved);
    EXPECT_EQ(assigned.unsynced(), unsynced);
    EXPECT_TRUE(moved.unsynced().empty());
    ASSERT_TRUE(moved.stream().has_value());
    EXPECT_EQ(*moved.stream(), nullptr);

    auto result = scn::scan<int>(wrapper, "{}");
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    // The moved-from wrapper has no unsynced characters to give back,
    // so syncing succeeds
    EXPECT_TRUE(wrapper.sync());
}

TEST(IstreamSourceTest, SelfMove)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    ASSERT_THAT((scn::scan<int, int>(wrapper, "{} {}")), Failed());
    const std::string unsynced{wrapper.unsynced()};

    // Through a reference, so that `-Wself-move` doesn't fire
    auto& alias = wrapper;
    wrapper = std::move(alias);
    EXPECT_EQ(wrapper.unsynced(), unsynced);
    EXPECT_FALSE(wrapper.stream().has_value());
}

TEST(IstreamSourceTest, NullStreambufKeepsTheUnsyncedCharacters)
{
    gated_putback_streambuf buf{"12 x tail"};
    std::istream stream{&buf};
    scn::scan_istream wrapper{stream};
    ASSERT_THAT((scn::scan<int, int>(wrapper, "{} {}")), Failed());
    const std::string unsynced{wrapper.unsynced()};
    ASSERT_FALSE(unsynced.empty());

    stream.rdbuf(nullptr);
    auto result = scn::scan<int>(wrapper, "{}");
    EXPECT_THAT(result, FailedWith(scn::scan_error::invalid_source_state));
    EXPECT_EQ(wrapper.unsynced(), unsynced);
    EXPECT_FALSE(wrapper.sync());
    EXPECT_EQ(wrapper.unsynced(), unsynced);

    stream.rdbuf(&buf);
    auto success = scn::scan<int, std::string>(wrapper, "{} {}");
    ASSERT_THAT(success, Succeeded());
    EXPECT_THAT(success->values(), FieldsAre(12, "x"));
}

TEST(IstreamSourceTest, WideWrapperSync)
{
    limited_putback_streambuf<wchar_t> buf{L"12", 1, seek_behavior::none};
    std::wistream stream{&buf};
    scn::wscan_istream wrapper{stream};
    EXPECT_TRUE(wrapper.sync());

    auto result = scn::scan<int, int>(wrapper, L"{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
    EXPECT_EQ(wrapper.unsynced(), L"1");

    // Can't put back, since there's no room before the get area
    EXPECT_FALSE(wrapper.sync());
    EXPECT_EQ(wrapper.unsynced(), L"1");
    EXPECT_EQ(wrapper.release_unsynced(), L"1");
    EXPECT_EQ(read_rest(buf), L"2");
}

TEST(IstreamSourceTest, WrapperResultSource)
{
    std::istringstream ss{"12 34"};
    scn::scan_istream wrapper{ss};
    auto result = scn::scan<int>(wrapper, "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(&result->source(), &wrapper);
    static_assert(
        std::is_same_v<decltype(result->source()), scn::scan_istream&>);

    // `vscan_result` is the same for a wrapper passed as an lvalue and
    // as an rvalue
    static_assert(std::is_same_v<scn::vscan_result<scn::scan_istream&>,
                                 scn::vscan_result<scn::scan_istream>>);
}

TEST(IstreamSourceTest, WideStringstreamResultSource)
{
    std::wistringstream ss{L"12 34"};
    auto result = scn::scan<int>(ss, L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(&result->source(), &ss);
    static_assert(
        std::is_same_v<decltype(result->source()), std::wistringstream&>);
}

TEST(IstreamSourceTest, FailedStringstreamScanLosesNothing)
{
    std::istringstream ss{"12 x tail"};
    auto result = scn::scan<int, int>(ss, "{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_EQ(ss.str(), "12 x tail");
    std::string rest;
    std::getline(ss, rest);
    EXPECT_EQ(rest, "12 x tail");
}

struct derived_stringstream : std::istringstream {
    using std::istringstream::istringstream;
};

TEST(IstreamSourceTest, DerivedStringstream)
{
    derived_stringstream ss{"12 34"};
    auto result = scn::scan<int, int>(ss, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, 34));
    EXPECT_EQ(&result->source(), &ss);
    static_assert(
        std::is_same_v<decltype(result->source()), derived_stringstream&>);
}

// A string stream is read through its own `std::stringbuf`, even when the
// buffer of its `std::istream` base class has been replaced
TEST(IstreamSourceTest, StringstreamWithReplacedBuffer)
{
    std::istringstream ss{"12 34"};
    std::istringstream other{"56 78"};
    // Replaces only the buffer seen by the `std::istream` base class.
    // `ss.rdbuf()` is still the `std::stringbuf`.
    ss.std::ios::rdbuf(other.rdbuf());
    auto result = scn::scan<int, int>(ss, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, 34));
}

#if defined(__cpp_lib_spanstream)
TEST(IstreamSourceTest, Spanstream)
{
    const char data[] = "12 34 56";
    std::ispanstream in{std::span<const char>{data, sizeof(data) - 1}};
    auto result = scn::scan<int, int>(in, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre(12, 34));
    EXPECT_EQ(&result->source(), &in);

    char buffer[] = "78 90";
    std::spanstream both{std::span<char>{buffer, sizeof(buffer) - 1}};
    auto both_result = scn::scan<int, int>(both, "{} {}");
    ASSERT_THAT(both_result, Succeeded());
    EXPECT_THAT(both_result->values(), FieldsAre(78, 90));
}
#endif

// With the Microsoft standard library, a `std::basic_filebuf` opened for
// writing only can't be told apart from an empty one, so the error is the end
// of input. MinGW uses libstdc++, where the two can be told apart.
constexpr scn::scan_error::code_t write_only_filebuf_error =
#if SCN_WINDOWS && !SCN_STDLIB_GLIBCXX
    scn::scan_error::end_of_input;
#else
    scn::scan_error::invalid_source_state;
#endif

TEST(IstreamSourceTest, WriteOnlyFstreamIsNotReadable)
{
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_writeonly.txt"), "12"};
    std::fstream stream{file.path(), std::ios::out | std::ios::app};
    ASSERT_TRUE(stream.is_open());
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int>(wrapper, "{}");
    EXPECT_THAT(result, FailedWith(write_only_filebuf_error));

    // An empty file opened for reading fails with the end of input instead
    temporary_file_path empty_file{
        make_temporary_path("scn_istream_source_test_empty.txt"), ""};
    std::fstream empty_stream{empty_file.path(), std::ios::in};
    ASSERT_TRUE(empty_stream.is_open());
    scn::scan_istream empty_wrapper{empty_stream};
    auto empty_result = scn::scan<int>(empty_wrapper, "{}");
    EXPECT_THAT(empty_result, FailedWith(scn::scan_error::end_of_input));
}

#if SCN_POSIX
// Whether the file descriptor of a `std::basic_filebuf` is accessible
constexpr bool has_filebuf_descriptor =
#if defined(__cpp_lib_fstream_native_handle) || SCN_STDLIB_LIBCPP
    true;
#else
    false;
#endif

template <typename CharT>
testing::AssertionResult check_filebuf_seekability(
    const std::basic_filebuf<CharT>& filebuf,
    bool expected)
{
    const auto result = scn::detail::is_seekable_filebuf(filebuf);
    if (has_filebuf_descriptor && !result) {
        return testing::AssertionFailure()
               << "Seekability of the filebuf couldn't be determined";
    }
    if (result && *result != expected) {
        return testing::AssertionFailure()
               << "Expected seekability " << expected << ", got " << *result;
    }
    return testing::AssertionSuccess();
}

class derived_ifstream : public std::ifstream {
public:
    using std::ifstream::ifstream;
};

TEST(IstreamSourceTest, SeekableFilebufRegularFile)
{
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_seekable.txt"), "12"};
    std::ifstream stream{file.path(), std::ios::binary};
    ASSERT_TRUE(stream.is_open());
    EXPECT_TRUE(check_filebuf_seekability(*stream.rdbuf(), true));

    std::wifstream wstream{file.path(), std::ios::binary};
    ASSERT_TRUE(wstream.is_open());
    EXPECT_TRUE(check_filebuf_seekability(*wstream.rdbuf(), true));
}

TEST(IstreamSourceTest, SeekableFilebufCharacterDevice)
{
    std::ifstream stream{"/dev/null", std::ios::binary};
    if (!stream.is_open()) {
        GTEST_SKIP() << "Can't open /dev/null";
    }
    EXPECT_TRUE(check_filebuf_seekability(*stream.rdbuf(), false));

    std::wifstream wstream{"/dev/null", std::ios::binary};
    ASSERT_TRUE(wstream.is_open());
    EXPECT_TRUE(check_filebuf_seekability(*wstream.rdbuf(), false));
}

TEST(IstreamSourceTest, SeekableFilebufPipe)
{
    pipe_with_contents pipe{"12"};
    ASSERT_TRUE(pipe.valid());
    std::ifstream stream{pipe.path(), std::ios::binary};
    if (!stream.is_open()) {
        GTEST_SKIP() << "Can't open " << pipe.path();
    }
    EXPECT_TRUE(check_filebuf_seekability(*stream.rdbuf(), false));
}

TEST(IstreamSourceTest, SeekableFilebufClosed)
{
    std::ifstream stream;
    auto result = scn::detail::is_seekable_filebuf(*stream.rdbuf());
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(*result);

    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_closed.txt"), "12"};
    stream.open(file.path(), std::ios::binary);
    ASSERT_TRUE(stream.is_open());
    stream.close();
    result = scn::detail::is_seekable_filebuf(*stream.rdbuf());
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(*result);
}

// Nothing is lost or repeated when the filebuf can't put back everything
// it has read, and the file isn't seekable
TEST(IstreamSourceTest, IfstreamOnPipeFailedScan)
{
    const std::string input = "1234567890 abcdefghijklmnop";
    pipe_with_contents pipe{input};
    ASSERT_TRUE(pipe.valid());
    std::ifstream stream;
    char buffer[4];
    stream.rdbuf()->pubsetbuf(buffer, sizeof(buffer));
    stream.open(pipe.path(), std::ios::binary);
    if (!stream.is_open()) {
        GTEST_SKIP() << "Can't open " << pipe.path();
    }
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, "{} {}");
    ASSERT_THAT(result, Failed());

    const std::string unsynced{wrapper.unsynced()};
    const std::string rest = read_rest(stream);
    EXPECT_EQ(unsynced + rest, input);
}

TEST(IstreamSourceTest, WideIfstreamFailedScanAtEnd)
{
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_wifstream.txt"), "12"};
    std::wifstream stream{file.path(), std::ios::binary};
    ASSERT_TRUE(stream.is_open());
    scn::wscan_istream wrapper{stream};
    auto result = scn::scan<int, int>(wrapper, L"{} {}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));

    // The wide filebuf of some standard libraries has a variable-width
    // encoding. In that case, no seek is attempted, and characters stay
    // unsynced.
    const std::wstring rest = read_rest(stream);
    EXPECT_EQ(std::wstring{wrapper.unsynced()} + rest, L"12");
}

TEST(IstreamSourceTest, Fstream)
{
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_fstream.txt"), "12 34"};
    std::fstream stream{file.path(), std::ios::in | std::ios::binary};
    ASSERT_TRUE(stream.is_open());
    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int>(wrapper, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 12);
    EXPECT_TRUE(wrapper.sync());

    std::string rest = read_rest(stream);
    EXPECT_EQ(rest, " 34");
}

TEST(IstreamSourceTest, DerivedIfstreamIsReadThroughItsFilebuf)
{
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_derived.txt"), "12 34"};
    derived_ifstream stream{file.path(), std::ios::binary};
    ASSERT_TRUE(stream.is_open());
    std::stringbuf other{"99 99"};
    static_cast<std::istream&>(stream).rdbuf(&other);

    scn::scan_istream wrapper{stream};
    auto result = scn::scan<int>(wrapper, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 12);

    // A wrapper over the plain `std::istream` can't see the filebuf, so it
    // reads the replaced stream buffer
    scn::scan_istream plain{static_cast<std::istream&>(stream)};
    auto plain_result = scn::scan<int>(plain, "{}");
    ASSERT_TRUE(plain_result);
    EXPECT_EQ(plain_result->value(), 99);
}

TEST(IstreamSourceTest, MoveCarriesTheFilebuf)
{
    temporary_file_path file{
        make_temporary_path("scn_istream_source_test_move.txt"), "12 34 56"};
    std::ifstream stream{file.path(), std::ios::binary};
    ASSERT_TRUE(stream.is_open());
    std::stringbuf other{"99 99"};
    static_cast<std::istream&>(stream).rdbuf(&other);

    scn::scan_istream wrapper{stream};
    scn::scan_istream moved{std::move(wrapper)};
    auto result = scn::scan<int>(moved, "{}");
    ASSERT_TRUE(result);
    EXPECT_EQ(result->value(), 12);

    scn::scan_istream assigned{static_cast<std::istream&>(stream)};
    assigned = std::move(moved);
    auto assigned_result = scn::scan<int>(assigned, " {}");
    ASSERT_TRUE(assigned_result);
    EXPECT_EQ(assigned_result->value(), 34);

    auto moved_from = scn::scan<int>(moved, "{}");
    EXPECT_THAT(moved_from, FailedWith(scn::scan_error::invalid_source_state));
}
#endif  // SCN_POSIX
}  // namespace

#endif  // !SCN_DISABLE_IOSTREAM
