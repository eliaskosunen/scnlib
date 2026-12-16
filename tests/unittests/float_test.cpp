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

#include "float_classification.h"
#include "test_common.h"

#include <scn/scan.h>
#include <scn/xchar.h>

#if SCN_HAS_STD_F16
#include <bit>
#endif
#include <cstdint>
#include <deque>
#include <limits>
#include <optional>
#include <string_view>

namespace {

using namespace scn::test;

TEST(FloatTest, FloatWithSuffix)
{
    auto result = scn::scan<double>("scn::scan for string_view: 0.0075ms",
                                    "scn::scan for string_view: {}ms");
    ASSERT_THAT(result, Succeeded());
    EXPECT_DOUBLE_EQ(result->value(), 0.0075);
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(FloatTest, FloatWithDoubleSign)
{
    auto result = scn::scan<double>("--4", "{}");
    ASSERT_THAT(result, Failed());
}

#if SCN_HAS_STD_F16
TEST(FloatTest, Float16)
{
    auto result = scn::scan<std::float16_t>("3.14", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 3.14f16);
    EXPECT_THAT(result->range(), IsEmptyRange());
}

TEST(FloatTest, Float16SubnormalTiesRoundToEven)
{
    const auto bits = [](std::string_view input) -> std::optional<unsigned> {
        auto result = scn::scan<std::float16_t>(input, "{}");
        if (!result) {
            return std::nullopt;
        }
        return std::bit_cast<std::uint16_t>(result->value());
    };

    // Halfway between 0 and the smallest subnormal: rounds to zero (even)
    auto underflow = scn::scan<std::float16_t>("2.98023223876953125e-8", "{}");
    EXPECT_THAT(underflow,
                FailedWith(scn::scan_error::value_positive_underflow));
    underflow = scn::scan<std::float16_t>(
        "0.000000029802322387695312500000000000000000000000", "{}");
    EXPECT_THAT(underflow,
                FailedWith(scn::scan_error::value_positive_underflow));

    // Odd multiples of 2^-25 are ties between subnormals
    EXPECT_EQ(bits("8.94069671630859375e-8"), 0x0002u);   // 3 * 2^-25
    EXPECT_EQ(bits("1.490116119384765625e-7"), 0x0002u);  // 5 * 2^-25
    EXPECT_EQ(bits("2.086162567138671875e-7"), 0x0004u);  // 7 * 2^-25
    EXPECT_EQ(bits("9.834766387939453125e-7"), 0x0010u);  // 33 * 2^-25
    EXPECT_EQ(bits("0.0000001490116119384765625000000000000000000000"),
              0x0002u);

    // Just over the tie rounds up
    EXPECT_EQ(bits("1.4901161194e-7"), 0x0003u);
}

TEST(FloatTest, Float16SubnormalUnderflow)
{
    // Below the halfway point to the smallest subnormal, the value is zero
    for (std::string_view input : {"1.2e-8", "2.98e-8", "6e-9", "1e-30"}) {
        EXPECT_THAT(scn::scan<std::float16_t>(input, "{}"),
                    FailedWith(scn::scan_error::value_positive_underflow))
            << input;
    }
}

TEST(FloatTest, Float16Overflow)
{
    // Candidates for the fast path (small decimal significand and exponent)
    // that exceed the range of float16_t
    for (std::string_view input :
         {"656e2", "66e3", "7e4", "1e5", "65520", "65520.0", "6.552e4"}) {
        EXPECT_THAT(scn::scan<std::float16_t>(input, "{}"),
                    FailedWith(scn::scan_error::value_positive_overflow))
            << input;
    }

    auto max = scn::scan<std::float16_t>("65519.99", "{}");
    ASSERT_THAT(max, Succeeded());
    EXPECT_EQ(max->value(), std::numeric_limits<std::float16_t>::max());
}
#endif  // SCN_HAS_STD_F16
#if SCN_HAS_STD_F32
TEST(FloatTest, Float32)
{
    auto result = scn::scan<std::float32_t>("3.14", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 3.14f32);
    EXPECT_THAT(result->range(), IsEmptyRange());
}
#endif
#if SCN_HAS_STD_F64
TEST(FloatTest, Float64)
{
    auto result = scn::scan<std::float64_t>("3.14", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 3.14f64);
    EXPECT_THAT(result->range(), IsEmptyRange());
}
#endif
#if SCN_HAS_STD_F128
TEST(FloatTest, Float128)
{
    auto result = scn::scan<std::float128_t>("3.14", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 3.14f128);
    EXPECT_THAT(result->range(), IsEmptyRange());
}
#endif
#if SCN_HAS_STD_BF16
TEST(FloatTest, BFloat16)
{
    auto result = scn::scan<std::bfloat16_t>("3.14", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 3.14bf16);
    EXPECT_THAT(result->range(), IsEmptyRange());
}
#endif

TEST(FloatTest, HexFloat)
{
    auto result = scn::scan<double>("0x1.8p3", "{:a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_DOUBLE_EQ(result->value(), 12.0);

    result = scn::scan<double>("0X1.FFFp10", "{:a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_DOUBLE_EQ(result->value(), 2047.75);
}

TEST(FloatTest, HexFloatWithoutPrefix)
{
    auto result = scn::scan<double>("-1.8p3", "{:a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_DOUBLE_EQ(result->value(), -12.0);

    for (std::string_view source : {"--2", "-+2", "+-2", "- 2", "-x2"}) {
        EXPECT_THAT(scn::scan<double>(source, "{:a}"),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << source;
        EXPECT_THAT(scn::scan<double>(make_non_contiguous(source), "{:a}"),
                    FailedWith(scn::scan_error::invalid_scanned_value))
            << source;
    }
}

testing::AssertionResult check_stops_before_exponent(std::string_view format,
                                                     std::string_view source)
{
    const auto result = scn::scan<double>(source, scn::runtime_format(format));
    if (!result) {
        return testing::AssertionFailure()
               << "Scanning " << source << " with " << format << " failed";
    }
    if (auto value_result = check_that(result->value(), testing::DoubleEq(1.0));
        !value_result) {
        return value_result << "\n  Scanning " << source << " with " << format;
    }
    if (result->begin() != source.begin() + 3) {
        return testing::AssertionFailure()
               << "Scanning " << source << " with " << format << " consumed "
               << (result->begin() - source.begin()) << " characters";
    }
    return testing::AssertionSuccess();
}

// In "0x1p+-1", the exponent has a second sign where its digit should be, so
// the exponent is invalid, and the value ends before the 'p'.
TEST(FloatTest, HexFloatExponentWithTwoSigns)
{
    EXPECT_TRUE(check_value<double>("0x1p+-1", "{}", 1.0, "p+-1"));
    EXPECT_TRUE(check_value<double>("0x1p-+1", "{}", 1.0, "p-+1"));
    EXPECT_TRUE(check_value<double>("0x1p--1", "{}", 1.0, "p--1"));
    EXPECT_TRUE(check_value<double>("0x1p+-1", "{:a}", 1.0, "p+-1"));
    EXPECT_TRUE(check_value<double>("0x1p-+1", "{:a}", 1.0, "p-+1"));
    EXPECT_TRUE(check_value<double>("0x1p--1", "{:a}", 1.0, "p--1"));

    // A valid exponent is read in full, also when a second exponent follows
    const std::string_view valid = "0x1p+1 0x1p+-1";
    const auto valid_result = scn::scan<double>(valid, "{}");
    ASSERT_THAT(valid_result, Succeeded());
    EXPECT_DOUBLE_EQ(valid_result->value(), 2.0);
    EXPECT_EQ(valid_result->begin(), valid.begin() + 6);
}

TEST(FloatTest, SpecialValues)
{
    auto result = scn::scan<double>("-infinity", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_TRUE(classify_float(result->value()).is_inf());
    EXPECT_TRUE(classify_float(result->value()).signbit());

    result = scn::scan<double>("NaN", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_TRUE(classify_float(result->value()).is_nan());

    result = scn::scan<double>("-0.0", "{}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_TRUE(classify_float(result->value()).is_zero());
    EXPECT_TRUE(classify_float(result->value()).signbit());

    result = scn::scan<double>("1e500", "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::value_positive_overflow));
}

TEST(FloatTest, NaNWithPayloadFromNonContiguousSource)
{
    const std::string_view str = "-nan(0x1_2) ";
    auto input = make_non_contiguous(str);

    auto result = scn::scan<double>(
        scn::ranges::subrange{input.begin(), input.end()}, "{}");
    ASSERT_THAT(result, Succeeded());
    ASSERT_NE(result->begin(), input.end());
    EXPECT_EQ(*result->begin(), ' ');

    // Payloads are ignored without eknan, and for a type without a custom
    // conversion (`SCN_FORCE_STRTOD_FALLBACK`)
    constexpr bool has_payloads =
        !SCN_DISABLE_EKNAN && !SCN_FORCE_STRTOD_FALLBACK;
    EXPECT_TRUE(check_nan(
        result->value(), true,
        has_payloads ? std::optional<std::uint64_t>{0x12} : std::nullopt));
}

TEST(FloatTest, LongDoubleExponentOutOfIntRange)
{
    auto overflow = scn::scan<long double>("1e2147483647", "{}");
    ASSERT_THAT(overflow, FailedWith(scn::scan_error::value_positive_overflow));

    auto underflow = scn::scan<long double>("1e-2147483648", "{}");
    ASSERT_THAT(underflow,
                FailedWith(scn::scan_error::value_positive_underflow));
}

TEST(FloatTest, FloatThenInt)
{
    auto result = scn::scan<double, int>("3.14 42", "{} {}");
    ASSERT_THAT(result, Succeeded());
    auto [f, i] = result->values();
    EXPECT_DOUBLE_EQ(f, 3.14);
    EXPECT_EQ(i, 42);
}

TEST(FloatTest, InvalidFloat)
{
    auto result = scn::scan<double>("not_a_number", "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::invalid_scanned_value));
}

// Only letters match case-insensitively in the base prefix.
// 0x10 is '0' (0x30) with the case bit (0x20) flipped, but isn't a letter,
// so it doesn't match the '0' of the prefix.
TEST(FloatTest, HexPrefixDigitIsNotCaseFolded)
{
    EXPECT_THAT(scn::scan<double>("\x10x2", "{:a}"),
                FailedWith(scn::scan_error::invalid_scanned_value));
    auto result = scn::scan<double>("0X2P1", "{:a}");
    ASSERT_THAT(result, Succeeded());
    EXPECT_EQ(result->value(), 4.0);
}

TEST(FloatTest, EmptyInput)
{
    auto result = scn::scan<double>("", "{}");
    ASSERT_THAT(result, FailedWith(scn::scan_error::end_of_input));
}

TEST(FloatTest, ErrorMessagesDontNameBackend)
{
    const auto check_neutral = [](const scn::scan_error& error) {
        const std::string_view msg = error.msg();
        for (const auto backend : {"fast_float", "from_chars", "strtod"}) {
            if (msg.find(backend) != std::string_view::npos) {
                return testing::AssertionFailure()
                       << "The error message names the backend " << backend
                       << ": " << msg;
            }
        }
        return testing::AssertionSuccess();
    };

    auto too_large = scn::scan<double>("1e999999999999", "{}");
    ASSERT_THAT(too_large,
                FailedWith(scn::scan_error::value_positive_overflow));
    EXPECT_TRUE(check_neutral(too_large.error()));

    auto too_small = scn::scan<double>("1e-999999999999", "{}");
    ASSERT_THAT(too_small,
                FailedWith(scn::scan_error::value_positive_underflow));
    EXPECT_TRUE(check_neutral(too_small.error()));

    auto invalid = scn::scan<double>(".", "{}");
    ASSERT_THAT(invalid, Failed());
    EXPECT_TRUE(check_neutral(invalid.error()));

    auto no_exponent = scn::scan<double>("1.5", scn::runtime_format("{:e}"));
    ASSERT_THAT(no_exponent, Failed());
    EXPECT_TRUE(check_neutral(no_exponent.error()));
}

// Depending on the character and float type, these are parsed by fast_float,
// std::from_chars, the custom parser, or strtold
TEST(FloatTest, ErrorMessagesAreTheSameForEveryBackend)
{
    const auto check = [](std::string_view input,
                          scn::scan_error::code_t expected_code) {
        const auto wide_input = widen<wchar_t>(input);
        const auto reference = scn::scan<double>(input, "{}");
        ASSERT_THAT(reference, FailedWith(expected_code)) << input;
        const std::string_view expected_msg = reference.error().msg();

        const auto check_same = [&](const auto& result, const char* label) {
            if (auto failure = check_that(result, FailedWith(expected_code));
                !failure) {
                return failure << "\n  Input: " << input << " (" << label
                               << ")";
            }
            if (auto failure =
                    check_that(std::string_view{result.error().msg()},
                               testing::Eq(expected_msg));
                !failure) {
                return failure << "\n  Input: " << input << " (" << label
                               << ")";
            }
            return testing::AssertionSuccess();
        };
        EXPECT_TRUE(check_same(scn::scan<float>(input, "{}"), "float"));
        EXPECT_TRUE(
            check_same(scn::scan<long double>(input, "{}"), "long double"));
        EXPECT_TRUE(
            check_same(scn::scan<double>(wide_input, L"{}"), "wchar_t double"));
        EXPECT_TRUE(check_same(scn::scan<long double>(wide_input, L"{}"),
                               "wchar_t long double"));
    };

    check("1e999999999", scn::scan_error::value_positive_overflow);
    check("0x1p999999999", scn::scan_error::value_positive_overflow);
    check("1e-999999999", scn::scan_error::value_positive_underflow);
    check("0x1p-999999999", scn::scan_error::value_positive_underflow);
}
}  // namespace
