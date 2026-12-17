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

#include "test_common.h"

#include <scn/xchar.h>

#include <cwchar>

namespace {

using namespace scn::test;

// Doesn't assign to the value, so that a default value stays visible
struct unassigned_int {
    int value{};
};
}  // namespace

template <>
struct scn::scanner<unassigned_int, wchar_t> {
    template <typename ParseCtx>
    constexpr auto parse(ParseCtx& pctx) -> typename ParseCtx::iterator
    {
        return pctx.begin();
    }

    template <typename Context>
    auto scan(unassigned_int&, Context& ctx) const
        -> scn::scan_expected<typename Context::iterator>
    {
        return ctx.begin();
    }
};

namespace {
TEST(XCharTest, ScanWideCharArrayStopsAtFirstNullInPaddedBuffer)
{
    wchar_t buffer[16];
    std::wmemset(buffer, L'X', 16);
    std::wcscpy(buffer, L"hi");

    auto result = scn::scan<std::wstring>(buffer, L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), L"hi");
    EXPECT_EQ(result->begin(), buffer + 2);
}

TEST(XCharTest, ScanWideCharArrayWithoutNullTerminator)
{
    const wchar_t no_null[3] = {L'1', L'2', L'3'};
    auto result = scn::scan<int>(no_null, L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 123);
    EXPECT_EQ(result->begin(), no_null + 3);
}

TEST(XCharTest, ScanWideLiteralStopsAtEmbeddedNull)
{
    auto result = scn::scan<std::wstring>(L"hi\0garbage", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), L"hi");
}

TEST(XCharTest, ScanValueWide)
{
    auto result = scn::scan_value<int>(L"555");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 555);
}

TEST(XCharTest, ScanWideWithDefault)
{
    auto result = scn::scan<unassigned_int>(L"abc", L"{}",
                                            std::tuple{unassigned_int{123}});
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().value, 123);

    auto value = scn::scan_value<unassigned_int>(L"abc", unassigned_int{456});
    ASSERT_THAT(value, Succeeded());
    EXPECT_EQ(value->value().value, 456);
}
}  // namespace
