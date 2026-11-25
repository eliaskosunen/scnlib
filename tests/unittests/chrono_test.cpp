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

#include <scn/scan.h>

#if !SCN_DISABLE_CHRONO

#include <scn/chrono.h>

namespace {

using namespace scn::test;

TEST(ChronoScanTest, LiteralText)
{
    auto result = scn::scan<std::tm>("%abc", "{:%%abc}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(*result->begin(), '\0');

    result = scn::scan<std::tm>("   %abc", "{:%%abc}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(*result->begin(), '\0');

    result = scn::scan<std::tm>("   a    bc", "{:%na  bc}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(*result->begin(), '\0');
}

TEST(ChronoScanTest, SetMultipleTimes)
{
    EXPECT_THAT(
        scn::scan<std::tm>("2023 2024", scn::runtime_format("{:%Y %Y}")),
        FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(
        scn::scan<std::tm>("2023 2024-10-01", scn::runtime_format("{:%Y %F}")),
        FailedWith(scn::scan_error::invalid_format_string));
}

TEST(ChronoScanTest, Timezone)
{
    using minutes = std::chrono::minutes;
    using tm_tz = scn::tm_with_tz;

    auto result = scn::scan<tm_tz>("+0200", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{2 * 60});

    result = scn::scan<tm_tz>("+04:30", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{4 * 60 + 30});

    result = scn::scan<tm_tz>("-2:00", "{:%Ez}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{-2 * 60});

    result = scn::scan<tm_tz>("-0500", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{-5 * 60});

    result = scn::scan<tm_tz>("+00:00", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{0});

    result = scn::scan<tm_tz>("+0530", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{5 * 60 + 30});

    result = scn::scan<tm_tz>("UTC", "{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "UTC");

    result = scn::scan<tm_tz>("Europe/Helsinki", "{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "Europe/Helsinki");

    result = scn::scan<tm_tz>("PST", "{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "PST");

    result = scn::scan<tm_tz>("America/New_York", "{:%Z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_name, "America/New_York");
}

TEST(ChronoScanTest, ShortYearAndCentury)
{
    auto result = scn::scan<std::tm>("2024", "{:%C%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2024 - 1900);

    result = scn::scan<std::tm>("24", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2024 - 1900);

    result = scn::scan<std::tm>("84", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 1984 - 1900);

    result = scn::scan<std::tm>("00", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2000 - 1900);

    result = scn::scan<std::tm>("68", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2068 - 1900);

    result = scn::scan<std::tm>("69", "{:%y}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 1969 - 1900);

    result = scn::scan<std::tm>("20", "{:%C}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2000 - 1900);

    EXPECT_THAT(
        scn::scan<std::tm>("20242024", scn::runtime_format("{:%Y%C%y}")),
        Failed());
}

TEST(ChronoScanTest, FullYearDigits)
{
    auto year = scn::scan<scn::year>("5", "{:%Y}");
    ASSERT_THAT(year, Succeeded());
    EXPECT_EQ(year->value(), scn::year{5});

    auto ymd = scn::scan<scn::year_month_day>("999-01-01", "{:%F}");
    ASSERT_THAT(ymd, Succeeded());
    EXPECT_EQ(ymd->value().year(), scn::year{999});
    EXPECT_EQ(ymd->value().month(), scn::January);
    EXPECT_EQ(ymd->value().day(), scn::day{1});

    auto result = scn::scan<scn::year, int>("20245", "{:%Y}{}");
    ASSERT_THAT(result, Succeeded());
    auto [stopped_year, rest] = result->values();
    EXPECT_EQ(stopped_year, scn::year{2024});
    EXPECT_EQ(rest, 5);

    EXPECT_THAT(scn::scan<scn::year>("-5", "{:%Y}"), Failed());
    EXPECT_THAT(scn::scan<scn::year>("+2024", "{:%Y}"), Failed());
}

TEST(ChronoScanTest, Time24HClock)
{
    auto result = scn::scan<std::tm>("09:30", "{:%H:%M}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 9);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("21:30", "{:%R}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 21);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("09:30:03", "{:%H:%M:%S}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 9);
    EXPECT_EQ(result->value().tm_min, 30);
    EXPECT_EQ(result->value().tm_sec, 3);

    result = scn::scan<std::tm>("21:30:03", "{:%T}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 21);
    EXPECT_EQ(result->value().tm_min, 30);
    EXPECT_EQ(result->value().tm_sec, 3);
}

TEST(ChronoScanTest, Time12HClock)
{
    auto result = scn::scan<std::tm>("09:30", "{:%I:%M}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 9);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("12:30", "{:%I:%M}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 12);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("11:30 am", "{:%I:%M %p}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 11);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("12:30 a.m.", "{:%I:%M %p}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 0);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("11:30 pm", "{:%I:%M %p}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 23);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("12:30 PM", "{:%I:%M %p}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 12);
    EXPECT_EQ(result->value().tm_min, 30);

    result = scn::scan<std::tm>("01:02:03 PM", "{:%r}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 13);
    EXPECT_EQ(result->value().tm_min, 2);
    EXPECT_EQ(result->value().tm_sec, 3);
}

TEST(ChronoScanTest, AmPmCaseInsensitive)
{
    auto result = scn::scan<std::tm>("12 A.M.", "{:%I %p}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 0);

    result = scn::scan<std::tm>("12a.m.", "{:%I %p}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 0);

    // 0x0E is '.' (0x2E) without the bit that distinguishes letter case.
    // A case-insensitive comparison that only masks that bit would wrongly
    // accept it as the '.' in "a.m.".
    EXPECT_THAT(scn::scan<std::tm>("12a\x0Em\x0E", "{:%I %p}"), Failed());
}

TEST(ChronoScanTest, MonthByName)
{
    auto result = scn::scan<std::tm>("Jan", "{:%B}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_mon, 1 - 1);

    result = scn::scan<std::tm>("february", "{:%B}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_mon, 2 - 1);

    result = scn::scan<std::tm>("March", "{:%B}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_mon, 3 - 1);

    result = scn::scan<std::tm>("Jan", "{:%b}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_mon, 1 - 1);

    result = scn::scan<std::tm>("Feb", "{:%b}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_mon, 2 - 1);

    result = scn::scan<std::tm>("marc", "{:%B}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(*result->begin(), 'c');
    EXPECT_EQ(result->value().tm_mon, 3 - 1);

    EXPECT_THAT(scn::scan<std::tm>("Foo", "{:%B}"), Failed());
}

TEST(ChronoScanTest, Weekday)
{
    auto result = scn::scan<std::tm>("0", "{:%w}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 0);

    result = scn::scan<std::tm>("Mon", "{:%a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 1);

    result = scn::scan<std::tm>("tuesday", "{:%A}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 2);

    result = scn::scan<std::tm>("Sun", "{:%a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 0);

    result = scn::scan<std::tm>("Sunday", "{:%A}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 0);

    result = scn::scan<std::tm>("Thu", "{:%a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 4);

    EXPECT_THAT(scn::scan<std::tm>("Foo", "{:%a}"), Failed());
}

TEST(ChronoScanTest, IsoWeekday)
{
    auto result = scn::scan<std::tm>("1", "{:%u}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 1);

    result = scn::scan<std::tm>("7", "{:%u}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_wday, 0);

    EXPECT_THAT(scn::scan<std::tm>("0", "{:%u}"), Failed());
}

TEST(ChronoScanTest, DayOfYear)
{
    auto result = scn::scan<std::tm>("100", "{:%j}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_yday, 100 - 1);

    result = scn::scan<std::tm>("365", "{:%j}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_yday, 365 - 1);

    result = scn::scan<std::tm>("001", "{:%j}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_yday, 1 - 1);
}

TEST(ChronoScanTest, InvalidFieldValues)
{
    EXPECT_THAT(scn::scan<std::tm>("90", "{:%m}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("13", "{:%m}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("00", "{:%m}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("90", "{:%d}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("00", "{:%d}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("32", "{:%d}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("24", "{:%H}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("99", "{:%H}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("60", "{:%M}"), Failed());
    EXPECT_THAT(scn::scan<std::tm>("61", "{:%S}"), Failed());
}

TEST(ChronoScanTest, EmptyInput)
{
    EXPECT_THAT(scn::scan<std::tm>("", "{:%Y}"),
                FailedWith(scn::scan_error::end_of_input));
}

TEST(ChronoScanTest, DateAndTime)
{
    auto result =
        scn::scan<std::tm>("2024-01-15 09:45:30", "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2024 - 1900);
    EXPECT_EQ(result->value().tm_mon, 1 - 1);
    EXPECT_EQ(result->value().tm_mday, 15);
    EXPECT_EQ(result->value().tm_hour, 9);
    EXPECT_EQ(result->value().tm_min, 45);
    EXPECT_EQ(result->value().tm_sec, 30);
}

TEST(ChronoScanTest, MultiCodeUnitLiteral)
{
    auto result = scn::scan<std::tm>("2024年05月", "{:%Y年%m月}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2024 - 1900);
    EXPECT_EQ(result->value().tm_mon, 5 - 1);

    result = scn::scan<std::tm>("2024年05", scn::runtime_format("{:%Y年%m}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_mon, 5 - 1);

    result = scn::scan<std::tm>("2024年", scn::runtime_format("{:%Y年}"));
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_year, 2024 - 1900);
}

TEST(ChronoScanTest, TimezoneOffsetRange)
{
    using minutes = std::chrono::minutes;
    using tm_tz = scn::tm_with_tz;

    EXPECT_THAT(scn::scan<tm_tz>("+0260", "{:%z}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<tm_tz>("+02:60", "{:%z}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<tm_tz>("-2:99", "{:%Ez}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<tm_tz>("+2:60", "{:%Oz}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    EXPECT_THAT(scn::scan<scn::datetime_components>("+0260", "{:%z}"),
                FailedWith(scn::scan_error::invalid_scanned_value));

    auto result = scn::scan<tm_tz>("+0259", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{2 * 60 + 59});

    result = scn::scan<tm_tz>("-02", "{:%z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{-2 * 60});

    result = scn::scan<tm_tz>("+02:30", "{:%Oz}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tz_offset, minutes{2 * 60 + 30});
}

TEST(ChronoScanTest, Fuzz1)
{
    auto result = scn::scan<std::tm>("08/08/22", "{:%D}");
    ASSERT_THAT(result, Succeeded());

    result = scn::scan<std::tm>("", "{:%D}");
    ASSERT_THAT(result, Failed());

    auto str = std::string_view{""};
    result = scn::scan<std::tm>(
        scn::ranges::subrange{str.data(), str.data() + str.size()}, "{:%D}");
    ASSERT_THAT(result, Failed());
}

}  // namespace

#endif  // !SCN_DISABLE_CHRONO
