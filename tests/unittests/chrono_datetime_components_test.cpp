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
    auto result_tm =
        scn::scan<std::tm>("12:34:56.789", scn::runtime_format("{:%H:%M:%.S}"));
    ASSERT_THAT(result_tm, FailedWith(scn::scan_error::invalid_format_string));

    auto result_dtc =
        scn::scan<scn::datetime_components>("12:34:56.789", "{:%H:%M:%.S}");
    ASSERT_THAT(result_dtc, Succeeded());
    EXPECT_EQ(result_dtc->value().hour, 12);
    EXPECT_EQ(result_dtc->value().min, 34);
    EXPECT_EQ(result_dtc->value().sec, 56);
    EXPECT_DOUBLE_EQ(result_dtc->value().subsec.value_or(-1.0), 0.789);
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
    auto result = scn::scan<scn::datetime_components>("12 !", "{:%H %Z}");
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(result.error().code(), scn::scan_error::invalid_scanned_value);

    result = scn::scan<scn::datetime_components>("12", "{:%H%Z}");
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(result.error().code(), scn::scan_error::end_of_input);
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

    auto year_result = scn::scan<scn::year>("24", "{:%y}");
    ASSERT_THAT(year_result, Succeeded());
    EXPECT_EQ(static_cast<int>(year_result->value()), 2024);
}

TEST(ChronoScanTest, WeekdayWithDate)
{
    constexpr auto input = std::string_view{"Tue, 15 Nov 1994"};

    auto dt = scn::scan<scn::datetime_components>(input, "{:%a, %d %b %Y}");
    ASSERT_THAT(dt, Succeeded());
    EXPECT_EQ(dt->value().wday, scn::Tuesday);
    EXPECT_EQ(dt->value().mday, 15);
    EXPECT_EQ(dt->value().mon, scn::November);
    EXPECT_EQ(dt->value().year, 1994);

    auto tm = scn::scan<std::tm>(input, "{:%a, %d %b %Y}");
    ASSERT_THAT(tm, Succeeded());
    EXPECT_EQ(tm->value().tm_wday, 2);
    EXPECT_EQ(tm->value().tm_mday, 15);

    auto ymd = scn::scan<scn::year_month_day>(input, "{:%a, %d %b %Y}");
    ASSERT_THAT(ymd, Succeeded());
    EXPECT_EQ(static_cast<int>(ymd->value().year()), 1994);
    EXPECT_EQ(static_cast<unsigned>(ymd->value().day()), 15);

    auto with_yday = scn::scan<scn::datetime_components>("Tue 319", "{:%a %j}");
    ASSERT_THAT(with_yday, Succeeded());
}

TEST(ChronoScanTest, MonthDayAndYearDayTogether)
{
    auto result = scn::scan<scn::datetime_components>(
        "15 319", scn::runtime_format("{:%d %j}"));
    ASSERT_THAT(result, Failed());
    EXPECT_EQ(result.error().code(), scn::scan_error::invalid_format_string);
    EXPECT_STREQ(result.error().msg(),
                 "mday (%d/%e) and yday (%j) can't be used together");
}

TEST(ChronoScanTest, IncompatibleFieldCombinations)
{
    const auto check = [](std::string_view input, const char* format,
                          const char* message) {
        auto result = scn::scan<scn::datetime_components>(
            input, scn::runtime_format(format));
        ASSERT_THAT(result, Failed());
        EXPECT_EQ(result.error().code(),
                  scn::scan_error::invalid_format_string);
        EXPECT_STREQ(result.error().msg(), message);
    };
    check("13 PM", "{:%H %p}",
          "AM/PM (%p) can't be used with a 24-hour clock (%H)");
    check("PM", "{:%p}", "AM/PM (%p) requires a 12-hour clock hour (%I)");
    check("13 01", "{:%H %I}",
          "24-hour (%H) and 12-hour (%I) clocks can't both be in use "
          "simultaneously");
    check("2024 20", "{:%Y %C}",
          "full-year (%Y) can't be used together with century (%C) or "
          "short-year (%y)");
    check("2024 24", "{:%Y %y}",
          "full-year (%Y) can't be used together with century (%C) or "
          "short-year (%y)");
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
    ASSERT_TRUE(result->value().wday.has_value());
    EXPECT_EQ(*result->value().wday, scn::Friday);

    result = scn::scan<scn::datetime_components>("7", "{:%Ou}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(*result->value().wday, scn::Sunday);

    result = scn::scan<scn::datetime_components>("0", "{:%Ou}");
    ASSERT_THAT(result, Failed());
}

TEST(ChronoScanTest, UnimplementedSpecifiersAreNamed)
{
    const auto check = [](const char* format, const char* message) {
        auto result = scn::scan<scn::datetime_components>(
            "5", scn::runtime_format(format));
        ASSERT_THAT(result, Failed());
        EXPECT_EQ(result.error().code(),
                  scn::scan_error::invalid_format_string);
        EXPECT_STREQ(result.error().msg(), message);
    };
    check("{:%W}", "Unimplemented: %W");
    check("{:%U}", "Unimplemented: %U");
    check("{:%V}", "Unimplemented: %V");
    check("{:%OW}", "Unimplemented: %W");
    check("{:%OU}", "Unimplemented: %U");
    check("{:%OV}", "Unimplemented: %V");
    check("{:%G}", "Unimplemented: %G");
    check("{:%g}", "Unimplemented: %g");
    check("{:%Ey}", "Unimplemented: %Ey");
    check("{:%s}", "Unimplemented: %s");
    check("{:%Q}", "Unimplemented: %Q");
    check("{:%q}", "Unimplemented: %q");
}

}  // namespace

#endif  // !SCN_DISABLE_CHRONO
