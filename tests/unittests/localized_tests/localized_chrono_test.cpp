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

#include "../chrono_test_common.h"

#include <scn/scan.h>

#if !SCN_DISABLE_LOCALE && !SCN_DISABLE_CHRONO

#include <scn/chrono.h>

#include <clocale>
#include <vector>

namespace {

using namespace scn::test;

using namespace std::string_view_literals;

std::optional<std::locale> make_locale(const std::string& name)
{
#if SCN_HAS_EXCEPTIONS
    try {
        return std::locale(name);
    }
    catch (...) {
        return std::nullopt;
    }
#else
    // Without exceptions, std::locale terminates with an unknown name,
    // so check it with the C library first
    const std::string previous = std::setlocale(LC_ALL, nullptr);
    const bool exists = std::setlocale(LC_ALL, name.c_str()) != nullptr;
    std::setlocale(LC_ALL, previous.c_str());
    if (!exists) {
        return std::nullopt;
    }
    return std::locale(name);
#endif
}

std::locale make_one_of_locale(const std::vector<std::string>& names)
{
    for (const auto& name : names) {
        if (auto l = make_locale(name)) {
            return *l;
        }
    }
    std::fprintf(stderr, "%s locale required for scn_localized_tests",
                 names.front().c_str());
    std::fflush(stderr);
    std::abort();
}

const auto en_locale =
    make_one_of_locale({"en_US.UTF-8", "en_US.utf8", "en-US.UTF-8",
                        "en-US.utf8", "en_US", "en-US"});

const auto fi_locale =
    make_one_of_locale({"fi_FI.UTF-8", "fi_FI.utf8", "fi-FI.UTF-8",
                        "fi-FI.utf8", "fi_FI", "fi-FI"});

testing::AssertionResult check_field(const char* name, int actual, int expected)
{
    if (actual != expected) {
        return testing::AssertionFailure()
               << name << " is " << actual << ", expected " << expected;
    }
    return testing::AssertionSuccess();
}

// Scans the input with the format, and runs `check` on the std::tm
template <typename Check>
testing::AssertionResult check_tm_scans(const std::locale& locale,
                                        std::string_view input,
                                        std::string_view format,
                                        Check check)
{
    auto result =
        scn::scan<std::tm>(locale, input, scn::runtime_format(format));
    if (!result) {
        return testing::AssertionFailure()
               << "Scanning \"" << input << "\" with format \"" << format
               << "\" failed with error code " << result.error().code();
    }
    if (auto field_result = check(result->value()); !field_result) {
        return field_result << "\n  Scanning \"" << input << "\" with format \""
                            << format << "\"";
    }
    return testing::AssertionSuccess();
}

testing::AssertionResult check_tm_date(const std::locale& locale,
                                       std::string_view input,
                                       std::string_view format,
                                       int year,
                                       int month,
                                       int day)
{
    return check_tm_scans(locale, input, format, [&](const std::tm& tm) {
        if (auto result = check_field("tm_year", tm.tm_year, year - 1900);
            !result) {
            return result;
        }
        if (auto result = check_field("tm_mon", tm.tm_mon, month - 1);
            !result) {
            return result;
        }
        return check_field("tm_mday", tm.tm_mday, day);
    });
}

testing::AssertionResult check_tm_time(const std::locale& locale,
                                       std::string_view input,
                                       std::string_view format,
                                       int hour,
                                       int minute,
                                       int second)
{
    return check_tm_scans(locale, input, format, [&](const std::tm& tm) {
        if (auto result = check_field("tm_hour", tm.tm_hour, hour); !result) {
            return result;
        }
        if (auto result = check_field("tm_min", tm.tm_min, minute); !result) {
            return result;
        }
        return check_field("tm_sec", tm.tm_sec, second);
    });
}

testing::AssertionResult check_tm_field(const std::locale& locale,
                                        std::string_view input,
                                        std::string_view format,
                                        const char* name,
                                        int std::tm::* field,
                                        int expected)
{
    return check_tm_scans(locale, input, format, [&](const std::tm& tm) {
        return check_field(name, tm.*field, expected);
    });
}

testing::AssertionResult check_tm_fails(const std::locale& locale,
                                        std::string_view input,
                                        std::string_view format)
{
    if (scn::scan<std::tm>(locale, input, scn::runtime_format(format))) {
        return testing::AssertionFailure()
               << "Scanning \"" << input << "\" with format \"" << format
               << "\" succeeded, expected failure";
    }
    return testing::AssertionSuccess();
}

TEST(LocalizedChronoTest, Date)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(check_tm_date(locale, "10/17/2020", "{:L%x}", 2020, 10, 17));
    EXPECT_TRUE(check_tm_date(locale, "10/17/2020", "{:L%Ex}", 2020, 10, 17));
}

#if !SCN_STDLIB_LIBCPP
TEST(LocalizedChronoTest, DateFinnish)
{
    EXPECT_TRUE(check_tm_date(fi_locale, "17.10.2020", "{:L%x}", 2020, 10, 17));
    EXPECT_TRUE(
        check_tm_date(fi_locale, "17.10.2020", "{:L%Ex}", 2020, 10, 17));
}
#endif

TEST(LocalizedChronoTest, Time)
{
    // The Finnish time format uses colons in libc++ and dots elsewhere
    constexpr auto finnish_input =
        SCN_STDLIB_LIBCPP ? "04:41:13"sv : "04.41.13"sv;
    const auto& classic = std::locale::classic();
    EXPECT_TRUE(check_tm_time(classic, "04:41:13", "{:L%X}", 4, 41, 13));
    EXPECT_TRUE(check_tm_time(classic, "04:41:13", "{:L%EX}", 4, 41, 13));
    EXPECT_TRUE(check_tm_time(fi_locale, finnish_input, "{:L%X}", 4, 41, 13));
    EXPECT_TRUE(check_tm_time(fi_locale, finnish_input, "{:L%EX}", 4, 41, 13));
}

// libstdc++ supports %r starting from v12
#if SCN_STDLIB_LIBCPP || SCN_STDLIB_GLIBCXX >= 12
TEST(LocalizedChronoTest, Time12Hour)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(check_tm_time(locale, "04:41:13 PM", "{:L%r}", 16, 41, 13));
    EXPECT_TRUE(check_tm_fails(locale, "04:41:13 PM", "{:L%Er}"));
}

// On Linux, fi_FI.UTF-8 has no definition for %r, so the Finnish locale is
// only tested on Apple.
#if SCN_APPLE
TEST(LocalizedChronoTest, Time12HourFinnish)
{
    EXPECT_TRUE(check_tm_time(fi_locale, "04:41:13 pm", "{:L%r}", 16, 41, 13));
    EXPECT_TRUE(check_tm_fails(fi_locale, "04:41:13 pm", "{:L%Er}"));
}
#endif  // SCN_APPLE
#endif  // SCN_STDLIB_LIBCPP || SCN_STDLIB_GLIBCXX >= 12

// libstdc++ returns 0 for the hour 12
TEST(LocalizedChronoTest, Hour12Modified)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(check_tm_field(locale, "12 AM", "{:L%OI %p}", "tm_hour",
                               &std::tm::tm_hour, 0));
    EXPECT_TRUE(check_tm_field(locale, "12 PM", "{:L%OI %p}", "tm_hour",
                               &std::tm::tm_hour, 12));
    EXPECT_TRUE(check_tm_field(locale, "12", "{:L%OI}", "tm_hour",
                               &std::tm::tm_hour, 12));
    EXPECT_TRUE(check_tm_field(locale, "07", "{:L%OI}", "tm_hour",
                               &std::tm::tm_hour, 7));
}

TEST(LocalizedChronoTest, AfterOtherFields)
{
    auto result =
        scn::scan<std::tm>(std::locale::classic(), "12 05/06/24", "{:L%H %x}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value().tm_hour, 12);
    EXPECT_EQ(result->value().tm_mon, 5 - 1);
    EXPECT_EQ(result->value().tm_mday, 6);
}

TEST(LocalizedChronoTest, FractionalSeconds)
{
    auto result =
        scn::scan<sys_milliseconds>(std::locale::classic(), "05.5", "{:L%OS}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_TRUE(result->range().empty());
    EXPECT_EQ(result->value().time_since_epoch(),
              std::chrono::milliseconds{5500});
}

TEST(LocalizedChronoTest, MonthName)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(check_tm_field(locale, "February", "{:L%b}", "tm_mon",
                               &std::tm::tm_mon, 1));
    EXPECT_TRUE(check_tm_fails(locale, "February", "{:L%Ob}"));
}

#if !SCN_STDLIB_LIBCPP
TEST(LocalizedChronoTest, MonthNameFinnish)
{
    EXPECT_TRUE(check_tm_field(fi_locale, "helmikuu", "{:L%b}", "tm_mon",
                               &std::tm::tm_mon, 1));
    EXPECT_TRUE(check_tm_fails(fi_locale, "helmikuu", "{:L%Ob}"));
}
#endif

TEST(LocalizedChronoTest, WeekdayName)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(check_tm_field(locale, "Monday", "{:L%a}", "tm_wday",
                               &std::tm::tm_wday, 1));
    EXPECT_TRUE(check_tm_fails(locale, "Monday", "{:L%Oa}"));
}

#if !SCN_STDLIB_LIBCPP
TEST(LocalizedChronoTest, WeekdayNameFinnish)
{
    EXPECT_TRUE(check_tm_field(fi_locale, "maanantai", "{:L%a}", "tm_wday",
                               &std::tm::tm_wday, 1));
    EXPECT_TRUE(check_tm_fails(fi_locale, "maanantai", "{:L%Oa}"));
}
#endif

TEST(LocalizedChronoTest, DecimalFields)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(
        check_tm_field(locale, "2", "{:L%m}", "tm_mon", &std::tm::tm_mon, 1));
    EXPECT_TRUE(
        check_tm_field(locale, "1", "{:L%w}", "tm_wday", &std::tm::tm_wday, 1));
    EXPECT_TRUE(
        check_tm_field(locale, "1", "{:L%d}", "tm_mday", &std::tm::tm_mday, 1));
}

// libstdc++ before version 12 requires two digits for %Om, %Ow, and %Od, so
// a single digit fails there.
#if SCN_STDLIB_LIBCPP || SCN_STDLIB_GLIBCXX >= 12
TEST(LocalizedChronoTest, DecimalFieldsModified)
{
    const auto& locale = std::locale::classic();
    EXPECT_TRUE(
        check_tm_field(locale, "2", "{:L%Om}", "tm_mon", &std::tm::tm_mon, 1));
    EXPECT_TRUE(check_tm_field(locale, "1", "{:L%Ow}", "tm_wday",
                               &std::tm::tm_wday, 1));
    EXPECT_TRUE(check_tm_field(locale, "1", "{:L%Od}", "tm_mday",
                               &std::tm::tm_mday, 1));
}
#endif  // SCN_STDLIB_LIBCPP || SCN_STDLIB_GLIBCXX >= 12

#if !SCN_STDLIB_GLIBCXX
// "%c" doesn't work in libstdc++
TEST(LocalizedChronoTest, Datetime)
{
    const auto& locale = std::locale::classic();
    constexpr auto input = "Sun Oct 17 04:41:13 2020";
    EXPECT_TRUE(check_tm_date(locale, input, "{:L%c}", 2020, 10, 17));
    EXPECT_TRUE(check_tm_date(locale, input, "{:L%Ec}", 2020, 10, 17));
    EXPECT_TRUE(check_tm_field(locale, input, "{:L%c}", "tm_wday",
                               &std::tm::tm_wday, 0));
    EXPECT_TRUE(check_tm_field(locale, input, "{:L%Ec}", "tm_wday",
                               &std::tm::tm_wday, 0));
    EXPECT_TRUE(check_tm_time(locale, input, "{:L%c}", 4, 41, 13));
    EXPECT_TRUE(check_tm_time(locale, input, "{:L%Ec}", 4, 41, 13));
}
#endif  // !SCN_STDLIB_GLIBCXX

}  // namespace

#endif  // !SCN_DISABLE_LOCALE && !SCN_DISABLE_CHRONO
