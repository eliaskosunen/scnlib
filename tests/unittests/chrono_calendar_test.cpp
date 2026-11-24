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
    auto weekday_name = scn::scan<scn::weekday>("Monday", "{:%a}");
    ASSERT_THAT(weekday_name, Succeeded());
    EXPECT_EQ(weekday_name->value(), scn::Monday);

    auto weekday_number = scn::scan<scn::weekday>("2", "{:%w}");
    ASSERT_THAT(weekday_number, Succeeded());
    EXPECT_EQ(weekday_number->value(), scn::Tuesday);

    auto day = scn::scan<scn::day>("10", "{:%d}");
    ASSERT_THAT(day, Succeeded());
    EXPECT_EQ(day->value(), scn::day{10});

    auto ymd = scn::scan<scn::year_month_day>("2024-08-24", "{:%Y-%m-%d}");
    ASSERT_THAT(ymd, Succeeded());
    EXPECT_EQ(ymd->value().year(), scn::year{2024});
    EXPECT_EQ(ymd->value().month(), scn::August);
    EXPECT_EQ(ymd->value().day(), scn::day{24});
}

TEST(ChronoScanTest, ChronoMonth)
{
    auto numeric = scn::scan<scn::month>("03", "{:%m}");
    ASSERT_THAT(numeric, Succeeded());
    EXPECT_EQ(numeric->value(), scn::March);

    auto name = scn::scan<scn::month>("December", "{:%B}");
    ASSERT_THAT(name, Succeeded());
    EXPECT_EQ(name->value(), scn::December);
}

TEST(ChronoScanTest, ChronoYear)
{
    auto result = scn::scan<scn::year>("2024", "{:%Y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), scn::year{2024});

    result = scn::scan<scn::year>("1999", "{:%Y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), scn::year{1999});
}

TEST(ChronoScanTest, ChronoYearMonth)
{
    auto result = scn::scan<scn::year_month>("2024-08", "{:%Y-%m}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().year(), scn::year{2024});
    EXPECT_EQ(result->value().month(), scn::August);
}

TEST(ChronoScanTest, ChronoMonthDay)
{
    auto result = scn::scan<scn::month_day>("08-21", "{:%m-%d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().month(), scn::August);
    EXPECT_EQ(result->value().day(), scn::day{21});

    result = scn::scan<scn::month_day>("01-15", "{:%m-%d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().month(), scn::January);
    EXPECT_EQ(result->value().day(), scn::day{15});

    result = scn::scan<scn::month_day>("12-31", "{:%m-%d}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().month(), scn::December);
    EXPECT_EQ(result->value().day(), scn::day{31});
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
    EXPECT_THAT(scn::scan<scn::month>("15", scn::runtime_format("{:%d}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(scn::scan<scn::year_month_day>("2024-08",
                                               scn::runtime_format("{:%Y-%m}")),
                FailedWith(scn::scan_error::invalid_format_string));

    auto abbreviated = scn::scan<scn::month>("Aug", "{:%b}");
    ASSERT_THAT(abbreviated, Succeeded());
    EXPECT_EQ(abbreviated->value(), scn::August);
}

}  // namespace

#endif  // !SCN_DISABLE_CHRONO
