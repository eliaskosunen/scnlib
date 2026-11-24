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

TEST(ChronoScanTest, ChronoTimePoint)
{
    auto result = scn::scan<std::chrono::system_clock::time_point>(
        "2024-09-10 23:11:10", "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(result, Succeeded());
    auto val = std::chrono::duration_cast<std::chrono::seconds>(
        result->value().time_since_epoch());
    EXPECT_EQ(val, std::chrono::seconds{1726009870});
}

TEST(ChronoScanTest, ChronoTimePointDefaults)
{
    auto month = scn::scan<sys_seconds>("2024-03", "{:%Y-%m}");
    ASSERT_THAT(month, Succeeded());
    EXPECT_EQ(month->value().time_since_epoch(),
              std::chrono::seconds{1709251200});

    auto time = scn::scan<sys_seconds>("12:30", "{:%H:%M}");
    ASSERT_THAT(time, Succeeded());
    EXPECT_EQ(time->value().time_since_epoch(), std::chrono::seconds{45000});

    auto before_epoch =
        scn::scan<sys_seconds>("1969-12-31 23:59:59", "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(before_epoch, Succeeded());
    EXPECT_EQ(before_epoch->value().time_since_epoch(),
              std::chrono::seconds{-1});
}

TEST(ChronoScanTest, ChronoTimePointWithOffset)
{
    auto result = scn::scan<sys_seconds>("2024-09-10 23:11:10 +0200",
                                         "{:%Y-%m-%d %H:%M:%S %z}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().time_since_epoch(),
              std::chrono::seconds{1726002670});
}

TEST(ChronoScanTest, ChronoTimePointFractionalSeconds)
{
    auto with_fraction = scn::scan<sys_microseconds>(
        "2026-10-04 21:00:08.964009+00", "{:%F %T%z}");
    ASSERT_THAT(with_fraction, Succeeded());
    EXPECT_TRUE(with_fraction->range().empty());
    EXPECT_EQ(with_fraction->value().time_since_epoch(),
              std::chrono::microseconds{1791147608964009});

    auto without_fraction =
        scn::scan<sys_microseconds>("2026-01-02 03:04:05+00", "{:%F %T%z}");
    ASSERT_THAT(without_fraction, Succeeded());
    EXPECT_TRUE(without_fraction->range().empty());
    EXPECT_EQ(without_fraction->value().time_since_epoch(),
              std::chrono::microseconds{1767323045000000});

    auto with_offset = scn::scan<sys_microseconds>(
        "2026-01-02 03:04:05.5+02:30", "{:%F %T%z}");
    ASSERT_THAT(with_offset, Succeeded());
    EXPECT_EQ(with_offset->value().time_since_epoch(),
              std::chrono::microseconds{1767314045500000});

    // Truncated, not off by one from floating-point rounding
    auto tiny = scn::scan<sys_microseconds>("00.000065", "{:%S}");
    ASSERT_THAT(tiny, Succeeded());
    EXPECT_EQ(tiny->value().time_since_epoch(), std::chrono::microseconds{65});

    auto subsecond = scn::scan<sys_microseconds>("00.000065", "{:%.S}");
    ASSERT_THAT(subsecond, Succeeded());
    EXPECT_EQ(subsecond->value().time_since_epoch(),
              std::chrono::microseconds{65});
}

TEST(ChronoScanTest, ChronoTimePointFractionalSecondsPrecision)
{
    auto extra_digits = scn::scan<sys_milliseconds>("05.1239", "{:%S}");
    ASSERT_THAT(extra_digits, Succeeded());
    EXPECT_TRUE(extra_digits->range().empty());
    EXPECT_EQ(extra_digits->value().time_since_epoch(),
              std::chrono::milliseconds{5123});

    auto before_epoch = scn::scan<sys_milliseconds>("1969-12-31 23:59:59.5",
                                                    "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(before_epoch, Succeeded());
    EXPECT_EQ(before_epoch->value().time_since_epoch(),
              std::chrono::milliseconds{-500});

    auto no_digits = scn::scan<sys_milliseconds>("05.x", "{:%S}");
    ASSERT_THAT(no_digits, Succeeded());
    EXPECT_EQ(no_digits->range().size(), 2u);
    EXPECT_EQ(no_digits->value().time_since_epoch(),
              std::chrono::milliseconds{5000});

    // Seconds aren't fractional when the type can't hold a fraction
    auto whole_seconds = scn::scan<sys_seconds>("05.5", "{:%S}");
    ASSERT_THAT(whole_seconds, Succeeded());
    EXPECT_EQ(whole_seconds->range().size(), 2u);
    EXPECT_EQ(whole_seconds->value().time_since_epoch(),
              std::chrono::seconds{5});
}

TEST(ChronoScanTest, ChronoTimePointOutOfRange)
{
    // The range of nanoseconds in int64_t ends at 2262-04-11 23:47:16.854775807
    auto max = scn::scan<sys_nanoseconds>("2262-04-11 23:47:16.854775807",
                                          "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(max, Succeeded());
    EXPECT_EQ(max->value().time_since_epoch(), std::chrono::nanoseconds::max());

    auto past_max = scn::scan<sys_nanoseconds>("2262-04-11 23:47:16.854775808",
                                               "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(past_max, FailedWith(scn::scan_error::value_positive_overflow));

    auto later = scn::scan<sys_nanoseconds>("2263-01-01 00:00:00",
                                            "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(later, FailedWith(scn::scan_error::value_positive_overflow));

    // The range of nanoseconds in int64_t starts at
    // 1677-09-21 00:12:43.145224192
    auto min = scn::scan<sys_nanoseconds>("1677-09-21 00:12:43.145224192",
                                          "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(min, Succeeded());
    EXPECT_EQ(min->value().time_since_epoch(), std::chrono::nanoseconds::min());

    auto past_min = scn::scan<sys_nanoseconds>("1677-09-21 00:12:43.145224191",
                                               "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(past_min, FailedWith(scn::scan_error::value_negative_overflow));

    auto just_after_min = scn::scan<sys_nanoseconds>(
        "1677-09-21 00:12:43.145224193", "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(just_after_min, Succeeded());
    EXPECT_EQ(just_after_min->value().time_since_epoch(),
              std::chrono::nanoseconds::min() + std::chrono::nanoseconds{1});

    auto earlier = scn::scan<sys_nanoseconds>("1677-01-01 00:00:00",
                                              "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(earlier, FailedWith(scn::scan_error::value_negative_overflow));

    // Not limited by the range of nanoseconds
    auto micro = scn::scan<sys_microseconds>("3000-01-01 00:00:00.5",
                                             "{:%Y-%m-%d %H:%M:%S}");
    ASSERT_THAT(micro, Succeeded());
    EXPECT_EQ(micro->value().time_since_epoch(),
              std::chrono::microseconds{32503680000500000});
}

TEST(ChronoScanTest, ChronoTimePointWithWeekday)
{
    auto result = scn::scan<std::chrono::system_clock::time_point>(
        "Tue, 10 Sep 2024 23:11:10", "{:%a, %d %b %Y %H:%M:%S}");
    ASSERT_THAT(result, Succeeded());
    auto without_weekday = scn::scan<std::chrono::system_clock::time_point>(
        "10 Sep 2024 23:11:10", "{:%d %b %Y %H:%M:%S}");
    ASSERT_THAT(without_weekday, Succeeded());
    EXPECT_EQ(result->value(), without_weekday->value());
}

TEST(ChronoScanTest, ChronoTimePointWithContradictingWeekday)
{
    // 2024-09-10 was a Tuesday
    auto result = scn::scan<std::chrono::system_clock::time_point>(
        "Wed, 10 Sep 2024 23:11:10", "{:%a, %d %b %Y %H:%M:%S}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));

    result = scn::scan<std::chrono::system_clock::time_point>("3 2024-09-10",
                                                              "{:%u %F}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));

    // Sunday is both 0 and 7. Dates before the epoch are checked too.
    result = scn::scan<std::chrono::system_clock::time_point>("0 2024-09-08",
                                                              "{:%w %F}");
    EXPECT_THAT(result, Succeeded());
    result = scn::scan<std::chrono::system_clock::time_point>("7 2024-09-08",
                                                              "{:%u %F}");
    EXPECT_THAT(result, Succeeded());
    result = scn::scan<std::chrono::system_clock::time_point>("Wed 1969-12-31",
                                                              "{:%a %F}");
    EXPECT_THAT(result, Succeeded());
    result = scn::scan<std::chrono::system_clock::time_point>("Thu 1969-12-31",
                                                              "{:%a %F}");
    EXPECT_THAT(result, Failed());

    // Not checked unless the whole date is scanned
    result = scn::scan<std::chrono::system_clock::time_point>("Wed 2024-09",
                                                              "{:%a %Y-%m}");
    EXPECT_THAT(result, Succeeded());
    result = scn::scan<std::chrono::system_clock::time_point>(
        "Wed 10 23:11:10", "{:%a %d %H:%M:%S}");
    EXPECT_THAT(result, Succeeded());

    auto ymd = scn::scan<scn::year_month_day>("Tue 2024-09-10", "{:%a %F}");
    ASSERT_THAT(ymd, Succeeded());
    ymd = scn::scan<scn::year_month_day>("Wed 2024-09-10", "{:%a %F}");
    ASSERT_THAT(ymd, FailedWith(scn::scan_error::invalid_scanned_value));

    // Types without a resolved date get only field-level checks
    auto tm = scn::scan<std::tm>("Wed 2024-09-10", "{:%a %F}");
    EXPECT_THAT(tm, Succeeded());
}

TEST(ChronoScanTest, LeapSecond)
{
    EXPECT_THAT(scn::scan<sys_seconds>("2016-12-31 23:59:60", "{:%F %T}"),
                Failed());
    EXPECT_THAT(scn::scan<std::tm>("2016-12-31 23:59:60", "{:%F %T}"),
                Succeeded());
}

TEST(ChronoScanTest, TimePointUnsupportedSpecifiers)
{
    EXPECT_TRUE(check_format_error<sys_seconds>(
        "2024 100", "{:%Y %j}",
        "Day-of-year (%j) not supported with time_point"));
    EXPECT_TRUE(check_format_error<sys_seconds>(
        "UTC", "{:%Z}", "Timezone names (%Z) not supported with time_point"));
}

}  // namespace

#endif  // !SCN_DISABLE_CHRONO
