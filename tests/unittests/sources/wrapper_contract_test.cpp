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

// Behavior that `scan_file` and `scan_istream` share, mostly as typed suites
// over the wrapper kinds. Each kind owns a source with the given contents,
// and has:
//  - `name()`: the name of the kind, for the test names
//  - `ok()`: whether the source could be set up
//  - `wrapper`: the `scan_file` or `scan_istream` over the source
//  - `raw()` (file kinds only): the `FILE*`, for the overloads that scan it
//    without a wrapper
//  - `rest()`: what the source has not given out yet: `wrapper.unsynced()`
//    and whatever is left in the underlying file or stream
//  - `raw_restores_all` (file kinds only): whether a scan of `raw()` can
//    always restore the characters it read but did not use

// The deprecated `FILE*` overloads are used on purpose.
// `scn/fwd.h` comes first, because it defines the macros that silence
// the deprecation warning.
#include <scn/fwd.h>

SCN_GCC_COMPAT_PUSH
SCN_GCC_COMPAT_IGNORE("-Wdeprecated-declarations")

#include <scn/istream.h>
#include <scn/scan.h>

#include "../test_common.h"

#include "../../common/fake_streambufs.h"
#include "../../common/source_io.h"

#include <sstream>
#include <stdexcept>

namespace {

using namespace scn::test;

using testing::FieldsAre;

#if SCN_POSIX
constexpr bool file_raw_restores_all = true;
#else
// Without POSIX, a scan of a `FILE*` can't seek back, so the characters that
// `ungetc` can't put back are lost
constexpr bool file_raw_restores_all = false;
#endif

// A `scan_file` over a temporary file that is read with a stdio buffer of the
// given size (0 for unbuffered)
template <std::size_t BufferSize>
struct file_kind {
    // `wrapper` is made from `file`, so it comes first
    buffered_temporary_file file;
    scn::scan_file wrapper;

    static constexpr bool raw_restores_all = file_raw_restores_all;

    static std::string name()
    {
        return "File" + std::to_string(BufferSize);
    }

    explicit file_kind(const std::string& contents)
        : file(contents, BufferSize), wrapper(file.handle())
    {
    }

    bool ok() const
    {
        return file.handle() != nullptr;
    }

    std::FILE* raw() const
    {
        return file.handle();
    }

    std::string rest()
    {
        return std::string{wrapper.unsynced()} + file.read_rest();
    }
};

#if !SCN_DISABLE_IOSTREAM
// A `scan_istream` over a stream with an unbuffered stream buffer
struct istream_kind {
    // `wrapper` is made from `stream`, and `stream` from `buf`
    unbuffered_streambuf buf;
    std::istream stream;
    scn::scan_istream wrapper;

    static std::string name()
    {
        return "Istream";
    }

    explicit istream_kind(const std::string& contents)
        : buf(contents), stream(&buf), wrapper(stream)
    {
    }

    bool ok() const
    {
        return true;
    }

    std::string rest()
    {
        return read_rest(wrapper, buf);
    }
};
#endif  // !SCN_DISABLE_IOSTREAM

struct kind_names {
    template <typename Kind>
    static std::string GetName(int)
    {
        return Kind::name();
    }
};

using FileKindTypes =
    testing::Types<file_kind<0>, file_kind<5>, file_kind<4096>>;

using WrapperKindTypes = testing::Types<file_kind<0>,
                                        file_kind<5>,
                                        file_kind<4096>
#if !SCN_DISABLE_IOSTREAM
                                        ,
                                        istream_kind
#endif
                                        >;

// Scans a `double` from the range of the scan that it is part of, like a
// scanner that delegates to another one
struct delegating_double {
    double value{};
};

// Scans a word from `*source` while being scanned, and consumes nothing
// itself. A test gives it `source` as an initial value.
template <typename Source>
struct nested_word_probe {
    Source* source{nullptr};
    scn::scan_expected<std::string> inner{};
};

#if SCN_HAS_EXCEPTIONS
struct throwing_reader {};
#endif
}  // namespace

template <typename Source>
struct scn::scanner<nested_word_probe<Source>> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> decltype(pctx.begin())
    {
        return pctx.begin();
    }

    template <typename Ctx>
    auto scan(nested_word_probe<Source>& val, Ctx& ctx) const
        -> scn::scan_expected<typename Ctx::iterator>
    {
        auto result = scn::scan<std::string>(*val.source, "{}");
        if (result) {
            val.inner = result->value();
        }
        else {
            val.inner = scn::unexpected(result.error());
        }
        return ctx.begin();
    }
};

template <>
struct scn::scanner<delegating_double> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> decltype(pctx.begin())
    {
        return pctx.begin();
    }

    template <typename Ctx>
    auto scan(delegating_double& val, Ctx& ctx) const
        -> scn::scan_expected<typename Ctx::iterator>
    {
        auto result = scn::scan<double>(ctx.range(), "{}");
        if (!result) {
            return scn::unexpected(result.error());
        }
        val.value = result->value();
        return result->begin();
    }
};

#if SCN_HAS_EXCEPTIONS
// Reads up to 8 characters from the range, and then throws
template <>
struct scn::scanner<throwing_reader> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> decltype(pctx.begin())
    {
        return pctx.begin();
    }

    template <typename Ctx>
    auto scan(throwing_reader&, Ctx& ctx) const
        -> scn::scan_expected<typename Ctx::iterator>
    {
        auto range = ctx.range();
        auto it = range.begin();
        for (int i = 0; i < 8 && it != range.end(); ++i, ++it) {
            static_cast<void>(*it);
        }
        throw std::runtime_error{"from scanner"};
    }
};
#endif  // SCN_HAS_EXCEPTIONS

namespace {
template <typename Kind>
class WrapperContractTest : public testing::Test {};
TYPED_TEST_SUITE(WrapperContractTest, WrapperKindTypes, kind_names);

// The kinds that can be scanned without a wrapper.
// A `std::istream` can't be: only string streams can.
template <typename Kind>
class RawSourceContractTest : public testing::Test {};
TYPED_TEST_SUITE(RawSourceContractTest, FileKindTypes, kind_names);

// Scans `outer` with "{} {}{}" over "abc def ...", with a nested scan
// between the two strings that reads a word from `nested`
template <typename Outer, typename Nested>
auto scan_around_nested(Outer&& outer, Nested& nested)
{
    using probe = nested_word_probe<Nested>;
    return scn::scan<std::string, probe, std::string>(
        std::forward<Outer>(outer), "{} {}{}",
        {std::string{}, probe{&nested, {}}, std::string{}});
}

// Checks that a scan nested in a scan of the same FILE or stream buffer was
// refused. A second buffer over the source would miss the characters that the
// running scan has read ahead.
template <typename Outer, typename Nested>
testing::AssertionResult nested_scan_refused(Outer&& outer, Nested& nested)
{
    auto result = scan_around_nested(std::forward<Outer>(outer), nested);
    if (!result) {
        return testing::AssertionFailure()
               << "outer scan failed: " << result.error().msg();
    }
    const auto& [first, probe, second] = result->values();
    if (first != "abc" || second != "def") {
        return testing::AssertionFailure() << "outer scan gave \"" << first
                                           << "\" and \"" << second << "\"";
    }
    if (probe.inner) {
        return testing::AssertionFailure()
               << "nested scan succeeded with \"" << *probe.inner << "\"";
    }
    if (probe.inner.error().code() != scn::scan_error::invalid_source_state) {
        return testing::AssertionFailure()
               << "nested scan failed with: " << probe.inner.error().msg();
    }
    return testing::AssertionSuccess();
}

// The nested scan of a `double` reads "e+" past "1", looking for an exponent.
// The outer scan scans those characters next, so the nested scan must not
// leave them unsynced in the wrapper, as it would if it synced the source.
TYPED_TEST(WrapperContractTest, NestedScanLeavesNothingUnsynced)
{
    TypeParam source{"a00 1e+q a02 a03"};
    ASSERT_TRUE(source.ok());

    auto result = scn::scan<std::string, delegating_double, std::string>(
        source.wrapper, "{} {}{}");
    ASSERT_THAT(result, Succeeded());
    const auto& [first, nested, last] = result->values();
    EXPECT_EQ(first, "a00");
    EXPECT_EQ(nested.value, 1.0);
    EXPECT_EQ(last, "e+q");
    EXPECT_EQ(source.wrapper.unsynced(), "");

    auto next = scn::scan<std::string>(source.wrapper, "{}");
    ASSERT_THAT(next, Succeeded());
    EXPECT_EQ(next->value(), "a02");
    EXPECT_EQ(source.rest(), " a03");
}

// Without exceptions, a nested scan of the same source isn't refused
#if SCN_HAS_EXCEPTIONS
TYPED_TEST(WrapperContractTest, NestedScanOfSameWrapperFails)
{
    TypeParam source{"abc def ghi jkl"};
    ASSERT_TRUE(source.ok());

    EXPECT_TRUE(nested_scan_refused(source.wrapper, source.wrapper));

    auto next = scn::scan<std::string>(source.wrapper, "{}");
    ASSERT_THAT(next, Succeeded());
    EXPECT_EQ(next->value(), "ghi");
    EXPECT_EQ(source.rest(), " jkl");
}
#endif  // SCN_HAS_EXCEPTIONS

TYPED_TEST(WrapperContractTest, NestedScanOfAnotherSourceSucceeds)
{
    TypeParam source{"abc def"};
    TypeParam other_source{"inner"};
    ASSERT_TRUE(source.ok());
    ASSERT_TRUE(other_source.ok());

    auto result = scan_around_nested(source.wrapper, other_source.wrapper);
    ASSERT_THAT(result, Succeeded());
    const auto& [first, probe, second] = result->values();
    EXPECT_EQ(first, "abc");
    ASSERT_THAT(probe.inner, Succeeded());
    EXPECT_EQ(*probe.inner, "inner");
    EXPECT_EQ(second, "def");
}

#if SCN_HAS_EXCEPTIONS
TYPED_TEST(RawSourceContractTest, NestedScanOfSameRawFileFails)
{
    TypeParam source{"abc def ghi jkl"};
    ASSERT_TRUE(source.ok());
    std::FILE* handle = source.raw();

    EXPECT_TRUE(nested_scan_refused(source.raw(), handle));

    // After a nested scan was refused, the same FILE can be scanned again
    auto next = scn::scan<std::string>(source.raw(), "{}");
    ASSERT_THAT(next, Succeeded());
    EXPECT_EQ(next->value(), "ghi");
    EXPECT_EQ(source.rest(), " jkl");
}
#endif  // SCN_HAS_EXCEPTIONS

#if SCN_HAS_EXCEPTIONS && !SCN_DISABLE_IOSTREAM
TEST(RawStringstreamContractTest, NestedScanOfSameStreamFails)
{
    std::stringstream stream{"abc def ghi"};

    EXPECT_TRUE(nested_scan_refused(stream, stream));
    EXPECT_EQ(read_rest(stream), " ghi");
    EXPECT_EQ(stream.str(), "abc def ghi");
}
#endif  // SCN_HAS_EXCEPTIONS && !SCN_DISABLE_IOSTREAM

#if SCN_HAS_EXCEPTIONS
// After a scanner throws, the wrapper isn't left marked as being scanned, and
// all of the characters, including those of the fields scanned before the
// throw, are still there for the next scan
TYPED_TEST(WrapperContractTest,
           ScannerExceptionAfterFieldGivesAllCharactersBack)
{
    TypeParam source{"abcdefghij 42 99"};
    ASSERT_TRUE(source.ok());
    EXPECT_THROW(static_cast<void>(scn::scan<std::string, throwing_reader>(
                     source.wrapper, "{} {}")),
                 std::runtime_error);

    auto result = scn::scan<std::string, int>(source.wrapper, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre("abcdefghij", 42));
    EXPECT_EQ(source.rest(), " 99");
}

// After a scanner throws, the FILE isn't left marked as being scanned, and
// the characters are given back
TYPED_TEST(RawSourceContractTest, RawScannerExceptionGivesCharactersBack)
{
    TypeParam source{"abcdefghij 42 99"};
    ASSERT_TRUE(source.ok());
    EXPECT_THROW(
        static_cast<void>(scn::scan<throwing_reader>(source.raw(), "{}")),
        std::runtime_error);

    auto result = scn::scan<std::string, int>(source.raw(), "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(std::get<1>(result->values()), 42);

    if (!TypeParam::raw_restores_all) {
        GTEST_SKIP() << "ungetc can't put back all of the characters";
    }
    EXPECT_THAT(result->values(), FieldsAre("abcdefghij", 42));
    EXPECT_EQ(source.rest(), " 99");
}

#if !SCN_DISABLE_IOSTREAM
// The stream counterpart of `RawScannerExceptionGivesCharactersBack`
TEST(RawStringstreamContractTest, RescanStreamAfterScannerException)
{
    std::istringstream stream{"abcdefghij 42"};

    EXPECT_THROW(static_cast<void>(scn::scan<throwing_reader>(stream, "{}")),
                 std::runtime_error);

    auto result = scn::scan<std::string, int>(stream, "{} {}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->values(), FieldsAre("abcdefghij", 42));
}
#endif  // !SCN_DISABLE_IOSTREAM
#endif  // SCN_HAS_EXCEPTIONS
}  // namespace

SCN_GCC_COMPAT_POP
