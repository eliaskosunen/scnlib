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

#include <algorithm>
#include <cstdint>
#include <vector>

namespace {

using namespace scn::test;

char digit_to_char(unsigned digit)
{
    return "0123456789abcdefghijklmnopqrstuvwxyz"[digit];
}
unsigned char_to_digit(char ch)
{
    return ch <= '9' ? static_cast<unsigned>(ch - '0')
                     : static_cast<unsigned>(ch - 'a' + 10);
}

std::string to_base(std::uint64_t value, int base)
{
    std::string result;
    do {
        result.insert(result.begin(),
                      digit_to_char(static_cast<unsigned>(
                          value % static_cast<std::uint64_t>(base))));
        value /= static_cast<std::uint64_t>(base);
    } while (value != 0);
    return result;
}

// Digit-string addition, for values that don't fit in a uint64_t
std::string add_in_base(std::string_view lhs, std::string_view rhs, int base)
{
    std::string result;
    unsigned carry = 0;
    for (std::size_t i = 0; i < std::max(lhs.size(), rhs.size()) || carry != 0;
         ++i) {
        unsigned sum = carry;
        if (i < lhs.size()) {
            sum += char_to_digit(lhs[lhs.size() - 1 - i]);
        }
        if (i < rhs.size()) {
            sum += char_to_digit(rhs[rhs.size() - 1 - i]);
        }
        result.insert(result.begin(),
                      digit_to_char(sum % static_cast<unsigned>(base)));
        carry = sum / static_cast<unsigned>(base);
    }
    return result;
}

struct base_format {
    int base;
    std::string_view prefix;
    std::string format;

    // With `{:i}`, a leading zero would make the number octal
    bool allows_leading_zeroes() const
    {
        return !(format == "{:i}" && prefix.empty());
    }
};

std::vector<base_format> get_formats_for_all_bases()
{
    std::vector<base_format> formats;
    for (int base = 2; base <= 36; ++base) {
        formats.push_back({base, "", "{:r" + std::to_string(base) + "}"});
    }
    formats.push_back({2, "", "{:b}"});
    formats.push_back({2, "0b", "{:b}"});
    formats.push_back({2, "0b", "{:i}"});
    formats.push_back({8, "", "{:o}"});
    formats.push_back({8, "0o", "{:o}"});
    formats.push_back({8, "0", "{:i}"});
    formats.push_back({10, "", "{}"});
    formats.push_back({10, "", "{:d}"});
    formats.push_back({10, "", "{:i}"});
    formats.push_back({16, "", "{:x}"});
    formats.push_back({16, "0x", "{:x}"});
    formats.push_back({16, "0x", "{:i}"});
    return formats;
}

// Values around the limits of 64-bit integers, as digit strings in `base`
struct limit_digits {
    explicit limit_digits(int base)
        : u64_max(to_base(std::numeric_limits<std::uint64_t>::max(), base)),
          u64_max_plus_one(add_in_base(u64_max, "1", base)),
          i64_max(to_base(std::numeric_limits<std::int64_t>::max(), base)),
          i64_max_plus_one(add_in_base(i64_max, "1", base)),
          i64_max_plus_two(add_in_base(i64_max, "2", base)),
          // 2^64 + base^(max_digits-1) has max_digits digits in most bases,
          // and wraps around to base^(max_digits-1) in a uint64_t
          wrapping(add_in_base(u64_max_plus_one,
                               "1" + std::string(u64_max.size() - 1, '0'),
                               base))
    {
    }

    bool has_wrapping() const
    {
        return wrapping.size() == u64_max.size();
    }

    std::string u64_max, u64_max_plus_one, i64_max, i64_max_plus_one,
        i64_max_plus_two, wrapping;
};

template <typename T>
void check_scan_succeeds(const std::string& input,
                         const std::string& format,
                         T expected)
{
    auto result = scn::scan<T>(input, scn::runtime_format(format));
    ASSERT_THAT(result, Succeeded()) << input << ' ' << format;
    EXPECT_EQ(result->value(), expected) << input << ' ' << format;
    EXPECT_THAT(result->range(), IsEmptyRange()) << input << ' ' << format;
}

template <typename T>
void check_scan_fails(const std::string& input,
                      const std::string& format,
                      scn::scan_error::code_t code)
{
    EXPECT_THAT(scn::scan<T>(input, scn::runtime_format(format)),
                FailedWith(code))
        << input << ' ' << format;
}

template <typename T>
void test_signed_64bit_limits()
{
    static_assert(std::is_signed_v<T> && sizeof(T) == 8);
    constexpr auto max = std::numeric_limits<T>::max();
    constexpr auto min = std::numeric_limits<T>::min();
    constexpr auto positive_overflow = scn::scan_error::value_positive_overflow;
    constexpr auto negative_overflow = scn::scan_error::value_negative_overflow;

    for (const auto& base_fmt : get_formats_for_all_bases()) {
        const auto& format = base_fmt.format;
        const limit_digits digits{base_fmt.base};
        const auto positive = [&](const std::string& d) {
            return std::string{base_fmt.prefix} + d;
        };
        const auto negative = [&](const std::string& d) {
            return "-" + positive(d);
        };

        check_scan_succeeds<T>(positive(digits.i64_max), format, max);
        check_scan_succeeds<T>(negative(digits.i64_max_plus_one), format, min);
        if (base_fmt.allows_leading_zeroes()) {
            check_scan_succeeds<T>(positive("000" + digits.i64_max), format,
                                   max);
            check_scan_succeeds<T>(negative("000" + digits.i64_max_plus_one),
                                   format, min);
        }

        check_scan_fails<T>(positive(digits.i64_max_plus_one), format,
                            positive_overflow);
        check_scan_fails<T>(negative(digits.i64_max_plus_two), format,
                            negative_overflow);
        check_scan_fails<T>(positive(digits.u64_max), format,
                            positive_overflow);
        check_scan_fails<T>(negative(digits.u64_max), format,
                            negative_overflow);
        check_scan_fails<T>(positive(digits.u64_max_plus_one), format,
                            positive_overflow);
        check_scan_fails<T>(negative(digits.u64_max_plus_one), format,
                            negative_overflow);
        if (digits.has_wrapping()) {
            check_scan_fails<T>(positive(digits.wrapping), format,
                                positive_overflow);
            check_scan_fails<T>(negative(digits.wrapping), format,
                                negative_overflow);
        }
    }
}

template <typename T>
void test_unsigned_64bit_limits()
{
    static_assert(std::is_unsigned_v<T> && sizeof(T) == 8);
    constexpr auto max = std::numeric_limits<T>::max();
    constexpr auto positive_overflow = scn::scan_error::value_positive_overflow;

    for (const auto& base_fmt : get_formats_for_all_bases()) {
        const auto& format = base_fmt.format;
        const limit_digits digits{base_fmt.base};
        const auto positive = [&](const std::string& d) {
            return std::string{base_fmt.prefix} + d;
        };

        check_scan_succeeds<T>(positive(digits.u64_max), format, max);
        check_scan_succeeds<T>(positive("0"), format, T{0});
        if (base_fmt.allows_leading_zeroes()) {
            check_scan_succeeds<T>(positive("000" + digits.u64_max), format,
                                   max);
        }

        check_scan_fails<T>(positive(digits.u64_max_plus_one), format,
                            positive_overflow);
        if (digits.has_wrapping()) {
            check_scan_fails<T>(positive(digits.wrapping), format,
                                positive_overflow);
        }
    }
}

TEST(ScanIntTest, Simple)
{
    std::string_view input = "42";
    auto result = scn::scan_int<int>(input);
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->range(), IsEmptyRange());
    EXPECT_EQ(result->value(), 42);
}
TEST(ScanIntTest, AutoDetectedBase)
{
    auto result = scn::scan_int<int>("0x10", 0);
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->range(), IsEmptyRange());
    EXPECT_EQ(result->value(), 16);
}

testing::AssertionResult check_invalid_base(int base)
{
    return check_that(scn::scan_int<int>("1", base),
                      FailedWith(scn::scan_error::invalid_format_string))
           << "\n  Base: " << base;
}

TEST(ScanIntTest, InvalidBase)
{
    EXPECT_TRUE(check_invalid_base(-1));
    EXPECT_TRUE(check_invalid_base(1));
    EXPECT_TRUE(check_invalid_base(37));
    EXPECT_TRUE(check_invalid_base(100));
}

TEST(ScanIntTest, SignsAndWhitespace)
{
    auto negative = scn::scan_int<int>("-42");
    ASSERT_THAT(negative, Succeeded());
    EXPECT_EQ(negative->value(), -42);

    auto positive = scn::scan_int<int>("+42");
    ASSERT_THAT(positive, Succeeded());
    EXPECT_EQ(positive->value(), 42);

    auto padded = scn::scan_int<int>("   42   ");
    ASSERT_THAT(padded, Succeeded());
    EXPECT_EQ(padded->value(), 42);
    EXPECT_EQ(std::string_view(padded->range().data(), padded->range().size()),
              "   ");
}
TEST(ScanIntTest, RangeError)
{
    std::string_view input = "999999999999999999999999999999999999";
    auto result = scn::scan_int<int>(input);
    ASSERT_THAT(result, FailedWith(scn::scan_error::value_positive_overflow));
}
TEST(ScanIntTest, Empty)
{
    auto result = scn::scan_int<int>("");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
}

TEST(ScanIntTest, LimitsInAllBases)
{
    for (int base = 2; base <= 36; ++base) {
        const limit_digits digits{base};

        auto result = scn::scan_int<unsigned long long>(digits.u64_max, base);
        ASSERT_THAT(result, Succeeded()) << base;
        EXPECT_EQ(result->value(), std::numeric_limits<std::uint64_t>::max());
        EXPECT_THAT(
            scn::scan_int<unsigned long long>(digits.u64_max_plus_one, base),
            FailedWith(scn::scan_error::value_positive_overflow))
            << base;

        auto min_result =
            scn::scan_int<long long>("-" + digits.i64_max_plus_one, base);
        ASSERT_THAT(min_result, Succeeded()) << base;
        EXPECT_EQ(min_result->value(), std::numeric_limits<long long>::min());
        EXPECT_THAT(scn::scan_int<long long>(digits.i64_max_plus_one, base),
                    FailedWith(scn::scan_error::value_positive_overflow))
            << base;
        EXPECT_THAT(
            scn::scan_int<long long>("-" + digits.i64_max_plus_two, base),
            FailedWith(scn::scan_error::value_negative_overflow))
            << base;

        if (digits.has_wrapping()) {
            EXPECT_THAT(
                scn::scan_int<unsigned long long>(digits.wrapping, base),
                FailedWith(scn::scan_error::value_positive_overflow))
                << base;
            EXPECT_THAT(scn::scan_int<long long>("-" + digits.wrapping, base),
                        FailedWith(scn::scan_error::value_negative_overflow))
                << base;
        }
    }
}

TEST(ScanIntExhaustiveValidTest, Valid)
{
    EXPECT_EQ(scn::scan_int_exhaustive_valid<int>("42"), 42);
    EXPECT_EQ(scn::scan_int_exhaustive_valid<int>("-42"), -42);
    EXPECT_EQ(scn::scan_int_exhaustive_valid<long long>("1234567890123456"),
              1234567890123456);
    EXPECT_EQ(scn::scan_int_exhaustive_valid<long long>(
                  "000000000000009223372036854775807"),
              std::numeric_limits<long long>::max());
    EXPECT_EQ(scn::scan_int_exhaustive_valid<unsigned long long>(
                  "0000000000000000000000000000001"),
              1u);
}

TEST(IntegerArbitraryBaseTest, UppercaseBase36)
{
    auto result = scn::scan<int>("Zz", "{:R36}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_THAT(result->range(), IsEmptyRange());
    EXPECT_EQ(result->value(), 35 * 36 + 35);
}
TEST(IntegerArbitraryBaseTest, NoBasePrefix)
{
    auto result = scn::scan<int>("0x1f", "{:r16}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 0);
    EXPECT_STREQ(result->begin(), "x1f");
}

TEST(IntegerArbitraryBaseTest, UnsignedNegative)
{
    EXPECT_TRUE(check_error<unsigned>("-12", "{:r3}",
                                      scn::scan_error::invalid_scanned_value));
}

TEST(IntegerArbitraryBaseTest, InvalidBase)
{
    constexpr auto invalid_format = scn::scan_error::invalid_format_string;
    EXPECT_TRUE(check_error<int>("1", "{:r}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:r1}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:r37}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:r100}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:rx}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:r010}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:r02}", invalid_format));
    EXPECT_TRUE(check_error<int>("1", "{:r0}", invalid_format));
}

TEST(IntegerArbitraryBaseTest, LocalizedNotSupported)
{
    EXPECT_THAT(scn::scan<int>("1", scn::runtime_format("{:Lr16}")),
                FailedWith(scn::scan_error::invalid_format_string));
    EXPECT_THAT(scn::scan<int>("1", scn::runtime_format("{:Lb}")),
                FailedWith(scn::scan_error::invalid_format_string));
}

TEST(IntegerOverflowTest, Signed64BitLimitsInAllBases)
{
    test_signed_64bit_limits<long long>();
    test_signed_64bit_limits<std::int64_t>();
}

TEST(IntegerOverflowTest, Unsigned64BitLimitsInAllBases)
{
    test_unsigned_64bit_limits<unsigned long long>();
    test_unsigned_64bit_limits<std::uint64_t>();
}

TEST(IntegerOverflowTest, WrappingRepros)
{
    using ull = unsigned long long;
    EXPECT_THAT(scn::scan<ull>("30000000000000000000", "{}"),
                FailedWith(scn::scan_error::value_positive_overflow));
    EXPECT_THAT(scn::scan<ull>("65340232221128654848", "{}"),
                FailedWith(scn::scan_error::value_positive_overflow));
    EXPECT_THAT(scn::scan_int<ull>("30000000000000000000"),
                FailedWith(scn::scan_error::value_positive_overflow));
    EXPECT_THAT(scn::scan<long long>("-3000000000000000000000", "{:o}"),
                FailedWith(scn::scan_error::value_negative_overflow));
    EXPECT_THAT(scn::scan<long long>("-03000000000000000000000", "{:i}"),
                FailedWith(scn::scan_error::value_negative_overflow));
    EXPECT_THAT(scn::scan<ull>(std::string(41, '2'), "{:r3}"),
                FailedWith(scn::scan_error::value_positive_overflow));
}

class IntegerNarrowerLimitsTest : public testing::TestWithParam<int> {};

INSTANTIATE_TEST_SUITE_P(Bases,
                         IntegerNarrowerLimitsTest,
                         testing::Values(3, 10, 36),
                         testing::PrintToStringParamName());

TEST_P(IntegerNarrowerLimitsTest, Limits)
{
    const int base = GetParam();
    const auto format = "{:r" + std::to_string(base) + "}";

    check_scan_succeeds<std::uint32_t>(to_base(0xffffffff, base), format,
                                       0xffffffff);
    check_scan_fails<std::uint32_t>(to_base(0x100000000, base), format,
                                    scn::scan_error::value_positive_overflow);

    check_scan_succeeds<std::int32_t>("-" + to_base(0x80000000, base), format,
                                      std::numeric_limits<std::int32_t>::min());
    check_scan_fails<std::int32_t>("-" + to_base(0x80000001, base), format,
                                   scn::scan_error::value_negative_overflow);

    check_scan_succeeds<std::uint8_t>(to_base(255, base), format, 255);
    check_scan_fails<std::uint8_t>(to_base(256, base), format,
                                   scn::scan_error::value_positive_overflow);

    check_scan_succeeds<std::int16_t>("-" + to_base(32768, base), format,
                                      std::numeric_limits<std::int16_t>::min());
    check_scan_fails<std::int16_t>("-" + to_base(32769, base), format,
                                   scn::scan_error::value_negative_overflow);
}
}  // namespace
