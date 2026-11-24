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

#include "chrono_test_common.h"

#include <scn/scan.h>

#if !SCN_DISABLE_CHRONO

#include <scn/chrono.h>

namespace {

using namespace scn::test;

TEST(ChronoScanTest, ChronoCalendarTypes)
{
    auto result_wd = scn::scan<scn::weekday>("Monday", "{:%a}");
    ASSERT_THAT(result_wd, Succeeded());
    EXPECT_EQ(result_wd->value().c_encoding(), 1);

    result_wd = scn::scan<scn::weekday>("2", "{:%w}");
    ASSERT_THAT(result_wd, Succeeded());
    EXPECT_EQ(result_wd->value().c_encoding(), 2);

    auto result_d = scn::scan<scn::day>("10", "{:%d}");
    ASSERT_THAT(result_d, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(result_d->value()), 10);

    auto result_ymd =
        scn::scan<scn::year_month_day>("2024-08-24", "{:%Y-%m-%d}");
    ASSERT_THAT(result_ymd, Succeeded());
    EXPECT_EQ(static_cast<int>(result_ymd->value().year()), 2024);
    EXPECT_EQ(static_cast<unsigned>(result_ymd->value().month()), 8);
    EXPECT_EQ(static_cast<unsigned>(result_ymd->value().day()), 24);
}

TEST(ChronoScanTest, ChronoMonth)
{
    auto result = scn::scan<scn::month>("03", "{:%m}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(result->value()), 3);

    result = scn::scan<scn::month>("December", "{:%B}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(result->value()), 12);
}

TEST(ChronoScanTest, ChronoYear)
{
    auto result = scn::scan<scn::year>("2024", "{:%Y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<int>(result->value()), 2024);

    result = scn::scan<scn::year>("1999", "{:%Y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<int>(result->value()), 1999);
}

TEST(ChronoScanTest, ChronoYearMonth)
{
    auto result = scn::scan<scn::year_month>("2024-08", "{:%Y-%m}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<int>(result->value().year()), 2024);
    EXPECT_EQ(static_cast<unsigned>(result->value().month()), 8);
}

TEST(ChronoScanTest, ChronoMonthDay)
{
    auto result = scn::scan<scn::month_day>("08-21", "{:%m-%d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(result->value().month()), 8);
    EXPECT_EQ(static_cast<unsigned>(result->value().day()), 21);
}

TEST(ChronoScanTest, MonthDayVariations)
{
    auto result = scn::scan<scn::month_day>("01-15", "{:%m-%d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(result->value().month()), 1);
    EXPECT_EQ(static_cast<unsigned>(result->value().day()), 15);

    result = scn::scan<scn::month_day>("12-31", "{:%m-%d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(result->value().month()), 12);
    EXPECT_EQ(static_cast<unsigned>(result->value().day()), 31);
}

TEST(ChronoScanTest, InvalidDayOfMonth)
{
    EXPECT_THAT(scn::scan<scn::year_month_day>("2026-02-30", "{:%F}"),
                Failed());
    EXPECT_THAT(scn::scan<scn::year_month_day>("2026-04-31", "{:%F}"),
                Failed());
    EXPECT_THAT(scn::scan<scn::year_month_day>("2026-02-29", "{:%F}"),
                Failed());
    EXPECT_THAT(scn::scan<scn::year_month_day>("1900-02-29", "{:%F}"),
                Failed());
    EXPECT_THAT(scn::scan<scn::year_month_day>("2000-02-29", "{:%F}"),
                Succeeded());
    EXPECT_THAT(scn::scan<scn::year_month_day>("2024-02-29", "{:%F}"),
                Succeeded());

    EXPECT_THAT(scn::scan<scn::month_day>("02-30", "{:%m-%d}"), Failed());
    EXPECT_THAT(scn::scan<scn::month_day>("02-29", "{:%m-%d}"), Succeeded());

    EXPECT_THAT(scn::scan<sys_seconds>("2026-02-30 21:00:00", "{:%F %T}"),
                Failed());
    EXPECT_THAT(scn::scan<sys_seconds>("2024-02-29 21:00:00", "{:%F %T}"),
                Succeeded());
    // The year defaults to 1970, which isn't a leap year
    EXPECT_THAT(scn::scan<sys_seconds>("02-29", "{:%m-%d}"), Failed());

    // std::tm gets only field-level checks
    EXPECT_THAT(scn::scan<std::tm>("2026-02-30", "{:%F}"), Succeeded());
}

TEST(ChronoScanTest, CalendarTypeWithoutRequiredField)
{
    auto month = scn::scan<scn::month>("15", scn::runtime_format("{:%d}"));
    ASSERT_THAT(month, Failed());
    EXPECT_EQ(month.error().code(), scn::scan_error::invalid_format_string);

    auto ymd = scn::scan<scn::year_month_day>("2024-08",
                                              scn::runtime_format("{:%Y-%m}"));
    ASSERT_THAT(ymd, Failed());
    EXPECT_EQ(ymd.error().code(), scn::scan_error::invalid_format_string);

    auto month_by_name = scn::scan<scn::month>("Aug", "{:%b}");
    ASSERT_THAT(month_by_name, Succeeded());
    EXPECT_EQ(static_cast<unsigned>(month_by_name->value()), 8);
}

}  // namespace

#endif  // !SCN_DISABLE_CHRONO
