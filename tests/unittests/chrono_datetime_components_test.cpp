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
#include <scn/xchar.h>

#if !SCN_DISABLE_CHRONO

#include <scn/chrono.h>

namespace {

using namespace scn::test;

TEST(ChronoScanTest, DatetimeComponents)
{
    auto result = scn::scan<scn::datetime_components>(
        "2024-08-23T23:06:10+02:00", "{:%Y-%m-%dT%H:%M:%S%z}");
    ASSERT_THAT(result, Succeeded());

    EXPECT_EQ(result->value().year, 2024);
    EXPECT_EQ(result->value().mon, scn::August);
    EXPECT_EQ(result->value().mday, 23);
    EXPECT_EQ(result->value().hour, 23);
    EXPECT_EQ(result->value().min, 6);
    EXPECT_EQ(result->value().sec, 10);
    EXPECT_EQ(result->value().tz_offset, std::chrono::hours{2});

    EXPECT_FALSE(result->value().subsec);
    EXPECT_FALSE(result->value().wday);
    EXPECT_FALSE(result->value().yday);
    EXPECT_FALSE(result->value().tz_name);
}

TEST(ChronoScanTest, Subsecond)
{
    EXPECT_THAT(
        scn::scan<std::tm>("12:34:56.789", scn::runtime_format("{:%H:%M:%.S}")),
        FailedWith(scn::scan_error::invalid_format_string));

    auto result =
        scn::scan<scn::datetime_components>("12:34:56.789", "{:%H:%M:%.S}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().hour, 12);
    EXPECT_EQ(result->value().min, 34);
    EXPECT_EQ(result->value().sec, 56);
    ASSERT_TRUE(result->value().subsec);
    EXPECT_DOUBLE_EQ(*result->value().subsec, 0.789);
}

TEST(ChronoScanTest, DatetimeComponentsWithoutSubsec)
{
    auto result = scn::scan<scn::datetime_components>("56", "{:%.S}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().sec, 56);
    EXPECT_FALSE(result->value().subsec);

    // `%S` reads a fraction only for time points
    result = scn::scan<scn::datetime_components>("56.5", "{:%S}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().sec, 56);
    EXPECT_FALSE(result->value().subsec);
    EXPECT_EQ(result->range().size(), 2u);
}

TEST(ChronoScanTest, DatetimeComponentsTimezoneNameWithSigns)
{
    auto result = scn::scan<scn::datetime_components>("Etc/GMT-3+x,", "{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "Etc/GMT-3+x");
    EXPECT_EQ(result->range().size(), 1u);

    result = scn::scan<scn::datetime_components>("Etc/GMT-3+x", "{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "Etc/GMT-3+x");
    EXPECT_TRUE(result->range().empty());
}

TEST(ChronoScanTest, DatetimeComponentsTimezoneNameEmpty)
{
    EXPECT_THAT(scn::scan<scn::datetime_components>("12 !", "{:%H %Z}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<scn::datetime_components>("12", "{:%H%Z}"),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(ChronoScanTest, DatetimeComponentsTimezoneNameWide)
{
    auto result =
        scn::scan<scn::datetime_components>(L"Europe/Helsinki x", L"{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "Europe/Helsinki");
    EXPECT_EQ(result->range().size(), 2u);
}

TEST(ChronoScanTest, DatetimeComponentsDayOfYear)
{
    auto result = scn::scan<scn::datetime_components>("100", "{:%j}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().yday, 100 - 1);

    result = scn::scan<scn::datetime_components>("366", "{:%j}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().yday, 366 - 1);
}

TEST(ChronoScanTest, DatetimeComponentsShortYearAndCentury)
{
    auto result = scn::scan<scn::datetime_components>("24", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().year, 2024);
    EXPECT_FALSE(result->value().mon);
    EXPECT_FALSE(result->value().mday);

    result = scn::scan<scn::datetime_components>("99", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().year, 1999);

    result = scn::scan<scn::datetime_components>("1999", "{:%C%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().year, 1999);

    result = scn::scan<scn::datetime_components>("19", "{:%C}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().year, 1900);

    auto year = scn::scan<scn::year>("24", "{:%y}");
    ASSERT_THAT(year, Succeeded());
    EXPECT_EQ(year->value(), scn::year{2024});
}

TEST(ChronoScanTest, WeekdayWithDate)
{
    constexpr auto input = std::string_view{"Tue, 15 Nov 1994"};

    auto components =
        scn::scan<scn::datetime_components>(input, "{:%a, %d %b %Y}");
    ASSERT_THAT(components, Succeeded());
    EXPECT_EQ(components->value().wday, scn::Tuesday);
    EXPECT_EQ(components->value().mday, 15);
    EXPECT_EQ(components->value().mon, scn::November);
    EXPECT_EQ(components->value().year, 1994);

    auto tm = scn::scan<std::tm>(input, "{:%a, %d %b %Y}");
    ASSERT_THAT(tm, Succeeded());
    EXPECT_EQ(tm->value().tm_wday, 2);
    EXPECT_EQ(tm->value().tm_mday, 15);

    auto ymd = scn::scan<scn::year_month_day>(input, "{:%a, %d %b %Y}");
    ASSERT_THAT(ymd, Succeeded());
    EXPECT_EQ(ymd->value().year(), scn::year{1994});
    EXPECT_EQ(ymd->value().month(), scn::November);
    EXPECT_EQ(ymd->value().day(), scn::day{15});

    EXPECT_THAT(scn::scan<scn::datetime_components>("Tue 319", "{:%a %j}"),
                Succeeded());
}

TEST(ChronoScanTest, MonthDayAndYearDayTogether)
{
    EXPECT_TRUE(check_format_error<scn::datetime_components>(
        "15 319", "{:%d %j}",
        "mday (%d/%e) and yday (%j) can't be used together"));
}

TEST(ChronoScanTest, IncompatibleFieldCombinations)
{
    using components = scn::datetime_components;
    EXPECT_TRUE(check_format_error<components>(
        "13 PM", "{:%H %p}",
        "AM/PM (%p) can't be used with a 24-hour clock (%H)"));
    EXPECT_TRUE(check_format_error<components>(
        "PM", "{:%p}", "AM/PM (%p) requires a 12-hour clock hour (%I)"));
    EXPECT_TRUE(check_format_error<components>(
        "13 01", "{:%H %I}",
        "24-hour (%H) and 12-hour (%I) clocks can't both be in use "
        "simultaneously"));
    EXPECT_TRUE(check_format_error<components>(
        "2024 20", "{:%Y %C}",
        "full-year (%Y) can't be used together with century (%C) or "
        "short-year (%y)"));
    EXPECT_TRUE(check_format_error<components>(
        "2024 24", "{:%Y %y}",
        "full-year (%Y) can't be used together with century (%C) or "
        "short-year (%y)"));
}

TEST(ChronoScanTest, LocaleDateAndTimeSpecifier)
{
    auto result = scn::scan<scn::datetime_components>(
        "Tue Nov 15 08:12:31 1994", "{:%c}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().wday, scn::Tuesday);
    EXPECT_EQ(result->value().mon, scn::November);
    EXPECT_EQ(result->value().mday, 15);
    EXPECT_EQ(result->value().hour, 8);
    EXPECT_EQ(result->value().year, 1994);
}

TEST(ChronoScanTest, LocaleDateSpecifier)
{
    auto result = scn::scan<scn::datetime_components>("11/15/94", "{:%x}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().mon, scn::November);
    EXPECT_EQ(result->value().mday, 15);
    EXPECT_EQ(result->value().year, 1994);
}

TEST(ChronoScanTest, AlternativeIsoWeekday)
{
    auto result = scn::scan<scn::datetime_components>("5", "{:%Ou}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().wday, scn::Friday);

    result = scn::scan<scn::datetime_components>("7", "{:%Ou}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().wday, scn::Sunday);

    EXPECT_THAT(scn::scan<scn::datetime_components>("0", "{:%Ou}"), Failed());
}

TEST(ChronoScanTest, UnimplementedSpecifiersAreNamed)
{
    using components = scn::datetime_components;
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%W}", "Unimplemented: %W"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%OW}", "Unimplemented: %W"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%U}", "Unimplemented: %U"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%V}", "Unimplemented: %V"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%G}", "Unimplemented: %G"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%g}", "Unimplemented: %g"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%Ey}", "Unimplemented: %Ey"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%s}", "Unimplemented: %s"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%Q}", "Unimplemented: %Q"));
    EXPECT_TRUE(
        check_format_error<components>("5", "{:%q}", "Unimplemented: %q"));
}

}  // namespace

#endif  // !SCN_DISABLE_CHRONO
