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

TEST(XCharTest, ScanWideInt)
{
    auto result = scn::scan<int>(L"42", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 42);
}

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

TEST(XCharTest, ScanWideString)
{
    auto result = scn::scan<std::wstring>(L"hello world", L"{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), L"hello");
}

TEST(XCharTest, ScanWideWithDefault)
{
    auto result = scn::scan<int>(L"789", L"{}", {123});
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 789);
}

TEST(XCharTest, ScanValueWide)
{
    auto result = scn::scan_value<int>(L"555");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 555);
}

TEST(XCharTest, ScanValueWideWithDefault)
{
    auto result = scn::scan_value<int>(L"777", 111);
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 777);
}
