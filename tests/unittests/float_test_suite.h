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

#pragma once

#include <array>
#include <cfloat>
#include <cstring>
#include <iomanip>

#include "float_classification.h"
#include "test_common.h"

#include <scn/impl.h>
#include <scn/scan.h>

#if !defined(LDBL_MANT_DIG)
#error "LDBL_MANT_DIG not defined, even though <cfloat> is included"
#endif

#if defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__
inline constexpr bool finite_math_only = true;
#else
inline constexpr bool finite_math_only = false;
#endif

template <typename T>
SCN_NODISCARD testing::AssertionResult
check_floating_eq(T a, T b, bool allow_approx = false)
{
    // Compare infinities by their bits:
    // comparisons with infinities aren't reliable with -ffinite-math-only
    if (classify_float(a).is_inf() || classify_float(b).is_inf()) {
        const auto ca = classify_float(a);
        const auto cb = classify_float(b);
        if (ca.is_inf() && cb.is_inf() && ca.signbit() == cb.signbit()) {
            return testing::AssertionSuccess();
        }
        return testing::AssertionFailure()
               << "Floats not equal (infinity): bytes " << get_bytes_str(a)
               << " and " << get_bytes_str(b);
    }

    SCN_GCC_COMPAT_PUSH
    SCN_GCC_COMPAT_IGNORE("-Wfloat-equal")
    if (a == b) {
        return testing::AssertionSuccess();
    }
    SCN_GCC_COMPAT_POP

    if (allow_approx && std::abs(a - b) < std::numeric_limits<T>::epsilon()) {
        return testing::AssertionSuccess();
    }

    if constexpr (sizeof(T) <= sizeof(double)) {
        return testing::AssertionFailure()
               << "Floats not equal: " << a << " and " << b
               << " (bytes: " << get_bytes_str(a) << ", " << get_bytes_str(b)
               << ")";
    }
    else {
        return testing::AssertionFailure()
               << "Floats not equal: " << static_cast<long double>(a) << " and "
               << static_cast<long double>(b) << " (bytes: " << get_bytes_str(a)
               << ", " << get_bytes_str(b) << ")";
    }
}

SCN_CLANG_PUSH
SCN_CLANG_IGNORE("-Wheader-hygiene")

using namespace std::string_literals;
using namespace std::string_view_literals;

SCN_CLANG_POP

#if SCN_HAS_STD_F128
#define SCN_FLOAT_CONSTANT(x) x##F128
#else
#define SCN_FLOAT_CONSTANT(x) x##L
#endif

template <typename ResultFloatT, typename InputFloatT>
constexpr std::pair<ResultFloatT, std::string_view> make_float_pair(
    InputFloatT value,
    std::string_view str)
{
    static_assert(sizeof(ResultFloatT) == sizeof(InputFloatT));
    static_assert(std::numeric_limits<ResultFloatT>::digits ==
                  std::numeric_limits<InputFloatT>::digits);
    static_assert(std::numeric_limits<ResultFloatT>::max_exponent ==
                  std::numeric_limits<InputFloatT>::max_exponent);
    return {static_cast<ResultFloatT>(value), str};
}

#define SCN_MAKE_FLOAT_PAIR(Value, LiteralSuffix) \
    make_float_pair<FloatT>(Value##LiteralSuffix, #Value)

template <typename FloatT, float_kind Kind>
struct float_test_suite_value_set;

template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::f32> {
    static constexpr auto subnormal = SCN_MAKE_FLOAT_PAIR(2e-40, f);
    static constexpr auto subnormal_hex = SCN_MAKE_FLOAT_PAIR(0x1.2p-130, f);

    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(1.1754942106924410754870294448492873e-38, f);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.fffffcp-127, f);

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(1.40129846432481707092372958328991613e-45, f);
    static constexpr auto subnormal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-149, f);

    static constexpr auto normal_max =
        SCN_MAKE_FLOAT_PAIR(3.40282346638528859811704183484516925e+38, f);
    static constexpr auto normal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.fffffep+127, f);

    static constexpr auto normal_min =
        SCN_MAKE_FLOAT_PAIR(1.17549435082228750796873653722224568e-38, f);
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-126, f);

    static constexpr auto underflow_str = "1.0e-90"sv;
    static constexpr auto near_underflow_str = "7e-46"sv;
    static constexpr auto underflow_hex_str = "0x1p-192"sv;

    static constexpr auto overflow_str = "4.0e38"sv;
    static constexpr auto overflow_hex_str = "0x1p128"sv;
};

template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::f64> {
    static constexpr auto subnormal = SCN_MAKE_FLOAT_PAIR(5e-320, );
    static constexpr auto subnormal_hex = SCN_MAKE_FLOAT_PAIR(0x1.2p-1050, );

    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(2.2250738585072008890245868760858599e-308, );
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.ffffffffffffep-1023, );

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(4.94065645841246544176568792868221372e-324, );
    static constexpr auto subnormal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-1074, );

    static constexpr auto normal_max =
        SCN_MAKE_FLOAT_PAIR(1.79769313486231570814527423731704357e+308, );
    static constexpr auto normal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.fffffffffffffp+1023, );

    static constexpr auto normal_min =
        SCN_MAKE_FLOAT_PAIR(2.22507385850720138309023271733240406e-308, );
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-1022, );

    static constexpr auto underflow_str = "5.0e-400"sv;
    static constexpr auto near_underflow_str = "2e-324"sv;
    static constexpr auto underflow_hex_str = "0x1p-1200"sv;

    static constexpr auto overflow_str = "4.0e380"sv;
    static constexpr auto overflow_hex_str = "0x1p1024"sv;
};

#if LDBL_MANT_DIG == 64
// long double is f80
template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::f80> {
    static constexpr auto subnormal = SCN_MAKE_FLOAT_PAIR(3e-4940, L);
    static constexpr auto subnormal_hex = SCN_MAKE_FLOAT_PAIR(0x1.2p-16400, L);

#if LDBL_MIN_EXP == -16382
    // m68k extended precision: reaches one binade lower than x87
    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(1.68105157155604675294907893206675255e-4932, L);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x7.fffffffffffffffp-16386, L);

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(1.82259976594123730126420296680970991e-4951, L);
    static constexpr auto subnormal_min_hex =
        SCN_MAKE_FLOAT_PAIR(0x1p-16446, L);
#else
    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(3.3621031431120935058981578641335051e-4932, L);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x7.fffffffffffffffp-16385, L);

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(3.64519953188247460252840593361941982e-4951, L);
    static constexpr auto subnormal_min_hex =
        SCN_MAKE_FLOAT_PAIR(0x1p-16445, L);
#endif

    static constexpr auto normal_max =
        SCN_MAKE_FLOAT_PAIR(1.18973149535723176502126385303097021e+4932, L);
    static constexpr auto normal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0xf.fffffffffffffffp+16380, L);

#if LDBL_MIN_EXP == -16382
    static constexpr auto normal_min =
        SCN_MAKE_FLOAT_PAIR(1.68105157155604675313133890866087630e-4932, L);
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-16383, L);
#else
    static constexpr auto normal_min =
        SCN_MAKE_FLOAT_PAIR(3.36210314311209350626267781732175260e-4932, L);
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-16382, L);
#endif

    static constexpr auto underflow_str = "4.0e-5500"sv;
    static constexpr auto near_underflow_str = "8e-4952"sv;
    static constexpr auto underflow_hex_str = "0x1p-18000"sv;

    static constexpr auto overflow_str = "2.0e4932"sv;
    static constexpr auto overflow_hex_str = "0x1p16384"sv;
};
#endif

#if SCN_HAS_STD_F128 || LDBL_MANT_DIG == 113
// We either have std::float128_t, or long double is f128

#if SCN_HAS_STD_F128
#define SCN_MAKE_F128_PAIR(Value) SCN_MAKE_FLOAT_PAIR(Value, F128)
#else
#define SCN_MAKE_F128_PAIR(Value) SCN_MAKE_FLOAT_PAIR(Value, L)
#endif

template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::f128> {
    static constexpr auto subnormal = SCN_MAKE_F128_PAIR(5e-4960);
    static constexpr auto subnormal_hex = SCN_MAKE_F128_PAIR(0x1.2p-16450);

    static constexpr auto subnormal_max =
        SCN_MAKE_F128_PAIR(3.3621031431120935062626778173217519551e-4932);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_F128_PAIR(0x1.fffffffffffffffffffffffffffep-16383);

    static constexpr auto subnormal_min =
        SCN_MAKE_F128_PAIR(6.47517511943802511092443895822764655e-4966);
    static constexpr auto subnormal_min_hex = SCN_MAKE_F128_PAIR(0x1p-16494);

    static constexpr auto normal_max =
        SCN_MAKE_F128_PAIR(1.18973149535723176508575932662800702e+4932);
    static constexpr auto normal_max_hex =
        SCN_MAKE_F128_PAIR(0x1.ffffffffffffffffffffffffffffp+16383);

    static constexpr auto normal_min =
        SCN_MAKE_F128_PAIR(3.36210314311209350626267781732175260e-4932);
    static constexpr auto normal_min_hex = SCN_MAKE_F128_PAIR(0x1p-16382);

    static constexpr auto underflow_str = "4.0e-5500"sv;
    static constexpr auto near_underflow_str = "3e-4966"sv;
    static constexpr auto underflow_hex_str = "0x1p-18000"sv;

    static constexpr auto overflow_str = "2.0e4932"sv;
    static constexpr auto overflow_hex_str = "0x1p16384"sv;
};
#endif

#if LDBL_MANT_DIG == 106
// long double is f2x64
template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::f2x64> {
    static constexpr auto subnormal = SCN_MAKE_FLOAT_PAIR(5e-320, L);
    static constexpr auto subnormal_hex = SCN_MAKE_FLOAT_PAIR(0x1.2p-1050, L);

    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(2.004168360008972777996108051350113e-292, L);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.ffffffffffffffffffffffffffp-970, L);

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(4.940656458412465441765687928682214e-324, L);
    static constexpr auto subnormal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-1074, L);

    static constexpr auto normal_max =
        SCN_MAKE_FLOAT_PAIR(1.797693134862315807937289714053012e+308, L);
    static constexpr auto normal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.fffffffffffff7ffffffffffff8p+1023, L);

    static constexpr auto normal_min =
        SCN_MAKE_FLOAT_PAIR(2.00416836000897277799610805135016205e-292, L);
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-969, L);

    static constexpr auto underflow_str = "5.0e-400"sv;
    static constexpr auto near_underflow_str = "2e-324"sv;
    static constexpr auto underflow_hex_str = "0x1p-1200"sv;

    static constexpr auto overflow_str = "2.0e308"sv;
    static constexpr auto overflow_hex_str = "0x1p1024"sv;
};
#endif

#if SCN_HAS_STD_F16
template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::f16> {
    static constexpr auto subnormal = SCN_MAKE_FLOAT_PAIR(5e-6, F16);
    static constexpr auto subnormal_hex = SCN_MAKE_FLOAT_PAIR(0x1.2p-16, F16);

    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(6.097555160522461e-5, F16);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.ff8p-15, F16);

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(5.9604644775390625e-8, F16);
    static constexpr auto subnormal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-24, F16);

    static constexpr auto normal_max = SCN_MAKE_FLOAT_PAIR(6.5504e+4, F16);
    static constexpr auto normal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.ffcp+15, F16);

    static constexpr auto normal_min = SCN_MAKE_FLOAT_PAIR(6.103515625e-5, F16);
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-14, F16);

    static constexpr auto underflow_str = "5.0e-16"sv;
    static constexpr auto near_underflow_str = "2.98e-8"sv;
    static constexpr auto underflow_hex_str = "0x1p-40"sv;

    static constexpr auto overflow_str = "7.0e4"sv;
    static constexpr auto overflow_hex_str = "0x1p16"sv;
};
#endif

#if SCN_HAS_STD_BF16
template <typename FloatT>
struct float_test_suite_value_set<FloatT, float_kind::bf16> {
    static constexpr auto subnormal = SCN_MAKE_FLOAT_PAIR(2e-40, BF16);
    static constexpr auto subnormal_hex = SCN_MAKE_FLOAT_PAIR(0x1.2p-130, BF16);

    static constexpr auto subnormal_max =
        SCN_MAKE_FLOAT_PAIR(1.166310801206488e-38, BF16);
    static constexpr auto subnormal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.fcp-127, BF16);

    static constexpr auto subnormal_min =
        SCN_MAKE_FLOAT_PAIR(9.18354961579912115600575419704879436e-41, BF16);
    static constexpr auto subnormal_min_hex =
        SCN_MAKE_FLOAT_PAIR(0x1p-133, BF16);

    static constexpr auto normal_max =
        SCN_MAKE_FLOAT_PAIR(3.38953138925153547590470800371487867e+38, BF16);
    static constexpr auto normal_max_hex =
        SCN_MAKE_FLOAT_PAIR(0x1.fep+127, BF16);

    static constexpr auto normal_min =
        SCN_MAKE_FLOAT_PAIR(1.17549435082228750796873653722224568e-38, BF16);
    static constexpr auto normal_min_hex = SCN_MAKE_FLOAT_PAIR(0x1p-126, BF16);

    static constexpr auto underflow_str = "1.0e-90"sv;
    static constexpr auto near_underflow_str = "4e-41"sv;
    static constexpr auto underflow_hex_str = "0x1p-192"sv;

    static constexpr auto overflow_str = "4.0e38"sv;
    static constexpr auto overflow_hex_str = "0x1p128"sv;
};
#endif

template <typename T>
using float_test_suite_values =
    float_test_suite_value_set<T, float_kind_for<T>>;

// Whether scanning `nan(payload)` should give a NaN whose payload differs from
// that of `quiet_NaN()`. This holds when T supports payloads, `payload` fits
// in one, and it isn't the payload of `quiet_NaN()`. That payload is usually
// 0, but not on every platform (on m68k, every payload bit is set).
// Without a payload (`std::nullopt`), the result should be `quiet_NaN()`.
template <typename T>
bool expect_nan_payload(std::optional<std::uint64_t> payload)
{
    if (!payload) {
        return false;
    }
    if constexpr (scn::impl::float_conversion::supports_nan_payload<T>) {
#if !SCN_DISABLE_EKNAN
        constexpr auto bits = eknan::get_payload_bit_count<T>();
        if constexpr (bits < 64) {
            if ((*payload >> bits) != 0) {
                return false;
            }
        }
        using payload_type = decltype(eknan::get_payload(T{}));
        // Fails if the result would be an infinity
        // (payload 0 with the legacy NaN encoding)
        T expected{};
        if (!eknan::make_qnan(expected, static_cast<payload_type>(*payload))) {
            return false;
        }
        return eknan::get_payload(expected) !=
               eknan::get_payload(std::numeric_limits<T>::quiet_NaN());
#endif
    }
    return false;
}

template <typename T>
auto make_nan_check(std::optional<std::uint64_t> payload, bool negative = false)
{
    return [payload, negative](T parsed) {
        return check_nan(
            parsed, negative,
            expect_nan_payload<T>(payload) ? payload : std::nullopt);
    };
}

// The custom hexfloat parser accumulates the significand of T in an integer
// this wide. Other parsers have no such limit, so any width works for them.
template <typename T, typename = void>
inline constexpr int hex_significand_bits = 128;
template <typename T>
inline constexpr int hex_significand_bits<
    T,
    std::void_t<typename scn::impl::float_traits<T>::significand_int_type>> =
    static_cast<int>(
        sizeof(typename scn::impl::float_traits<T>::significand_int_type) * 8);

template <typename CharT, typename FloatT>
class FloatTestSuiteBase : public testing::Test {
protected:
    using char_type = CharT;
    using float_type = FloatT;

    using string_type = std::basic_string<char_type>;
    using string_view_type = std::basic_string_view<char_type>;

    using pair_type = std::pair<float_type, std::string_view>;
};

template <typename T>
class FloatTestSuite
    : public FloatTestSuiteBase<typename T::char_type, typename T::float_type> {
    using base =
        FloatTestSuiteBase<typename T::char_type, typename T::float_type>;

protected:
    using interface_type = T;
    using values = float_test_suite_values<typename T::float_type>;

    static void SetUpTestSuite()
    {
        base::SetUpTestSuite();

        if (!scn::test::detail::is_verbose_test_output()) {
            return;
        }

        using type = typename base::float_type;
        std::cerr << "Float test info dump:\n"
                  << "Type: " << testing::internal::GetTypeName<type>() << '\n'
                  << "Char type: "
                  << testing::internal::GetTypeName<typename base::char_type>()
                  << '\n'
                  << "sizeof(FloatT): " << sizeof(type) << '\n'
                  << "SCN_IS_BIG_ENDIAN: " << SCN_IS_BIG_ENDIAN << '\n'
                  << "SCN_IS_FLOAT_BIG_ENDIAN: " << SCN_IS_FLOAT_BIG_ENDIAN
                  << '\n'
                  << "finite_math_only: " << finite_math_only << '\n'
                  << "std::numeric_limits<FloatT>::is_iec559: "
                  << std::numeric_limits<type>::is_iec559 << '\n'
                  << "std::numeric_limits<FloatT>::has_infinity: "
                  << std::numeric_limits<type>::has_infinity << '\n'
                  << "std::numeric_limits<FloatT>::has_quiet_NaN: "
                  << std::numeric_limits<type>::has_quiet_NaN << '\n'
                  << "std::numeric_limits<FloatT>::has_signaling_NaN: "
                  << std::numeric_limits<type>::has_signaling_NaN << '\n'
                  << "std::numeric_limits<FloatT>::digits: "
                  << std::numeric_limits<type>::digits << '\n'
                  << "std::numeric_limits<FloatT>::max_exponent: "
                  << std::numeric_limits<type>::max_exponent << '\n'
                  << "zero: " << get_bytes_str(static_cast<type>(0.0)) << '\n'
                  << "negative zero: " << get_bytes_str(static_cast<type>(-0.0))
                  << '\n'
                  << "max: " << get_bytes_str(std::numeric_limits<type>::max())
                  << '\n'
                  << "smallest normal: "
                  << get_bytes_str(std::numeric_limits<type>::min()) << '\n'
                  << "smallest subnormal: "
                  << get_bytes_str(std::numeric_limits<type>::denorm_min())
                  << '\n'
                  << "infinity: "
                  << get_bytes_str(std::numeric_limits<type>::infinity())
                  << '\n'
                  << "quiet_NaN: "
                  << get_bytes_str(std::numeric_limits<type>::quiet_NaN())
                  << '\n'
                  << "------\n"
                  << std::flush;
    }

    static auto run_test(interface_type& interface,
                         std::string_view source,
                         typename base::float_type& parsed)
    {
        if constexpr (std::is_same_v<typename base::char_type, char>) {
            return interface.test(source, parsed);
        }
        else {
            std::wstring wide_source{};
            std::copy(source.begin(), source.end(),
                      std::back_inserter(wide_source));
            return interface.test(std::wstring_view(wide_source), parsed);
        }
    }

    static int current_test_part_count()
    {
        return testing::UnitTest::GetInstance()
            ->current_test_info()
            ->result()
            ->total_part_count();
    }

    static bool skipped_since(int part_count_before)
    {
        const auto* result =
            testing::UnitTest::GetInstance()->current_test_info()->result();
        for (int i = part_count_before; i < result->total_part_count(); ++i) {
            if (result->GetTestPartResult(i).skipped()) {
                return true;
            }
        }
        return false;
    }

    static testing::AssertionResult test_failure(
        std::string_view input,
        scn::scan_error::code_t expected)
    {
        interface_type i{};
        typename base::float_type parsed{};

        const auto part_count_before = current_test_part_count();

        if (auto result = run_test(i, input, parsed); result) {
            if (skipped_since(part_count_before)) {
                return testing::AssertionSuccess() << "Test skipped";
            }
            return testing::AssertionFailure() << "Expected failure";
        }
        else if (result.error().code() != expected) {
            return testing::AssertionFailure()
                   << "Failed with wrong code, expected: " << expected
                   << " got " << testing::PrintToString(result.error());
        }

        return testing::AssertionSuccess();
    }

    template <typename F,
              std::enable_if_t<
                  std::is_invocable_r_v<testing::AssertionResult,
                                        F&&,
                                        typename base::float_type>>* = nullptr>
    static testing::AssertionResult test(std::string_view input, F&& check)
    {
        interface_type i{};
        typename base::float_type parsed{};

        const auto part_count_before = current_test_part_count();

        if (auto result = run_test(i, input, parsed); !result) {
            return testing::AssertionFailure()
                   << "Failed with " << result.error().code() << " ("
                   << result.error().msg() << ")";
        }
        if (skipped_since(part_count_before)) {
            return testing::AssertionSuccess() << "Test skipped";
        }

        return std::forward<F>(check)(parsed);
    }

    static testing::AssertionResult test_success(typename base::pair_type input)
    {
        return test(input.second,
                    [expected = input.first](typename base::float_type parsed) {
                        return check_floating_eq(expected, parsed);
                    });
    }
};

TYPED_TEST_SUITE_P(FloatTestSuite);

TYPED_TEST_P(FloatTestSuite, Zero)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0."}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), ".0"}));
}

TYPED_TEST_P(FloatTestSuite, ZeroWithZeroExponent)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.0e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), ".0e0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.0e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), ".0e+0"}));
}

TYPED_TEST_P(FloatTestSuite, ZeroWithOneExponent)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.0e1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0e1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.e1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), ".0e1"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.0e+1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0e+1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "0.e+1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), ".0e+1"}));
}

TYPED_TEST_P(FloatTestSuite, NegativeZero)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-0.0), "-0.0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-0.0), "-0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-0.0), "-0."}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-0.0), "-.0"}));
}

TYPED_TEST_P(FloatTestSuite, PositiveZero)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "+0.0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "+0."}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(0.0), "+.0"}));
}

TYPED_TEST_P(FloatTestSuite, One)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1.0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1."}));
}

TYPED_TEST_P(FloatTestSuite, OneWithExponent)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1.0e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1.e0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1.0e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "1.e+0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "10.0e-1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "0.1e+1"}));
}

TYPED_TEST_P(FloatTestSuite, NegativeOne)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1.0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1."}));
}

TYPED_TEST_P(FloatTestSuite, NegativeOneWithExponent)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1.0e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1.e0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1.0e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-1.e+0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-10.0e-1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(-1.0), "-0.1e+1"}));
}

TYPED_TEST_P(FloatTestSuite, PositiveOne)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1.0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1."}));
}

TYPED_TEST_P(FloatTestSuite, PositiveOneWithExponent)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1.0e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1e0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1.e0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1.0e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1e+0"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+1.e+0"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+10.0e-1"}));
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(1.0), "+0.1e+1"}));
}

TYPED_TEST_P(FloatTestSuite, Pi)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(3.14)),
         "3.14"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(3.141592653589793238462643383279502884)),
         "3.141592653589793238462643383279502884"}));
}

TYPED_TEST_P(FloatTestSuite, OneThousandAndOne)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(1'001.0)),
         "1001.0"}));
}

TYPED_TEST_P(FloatTestSuite, OneThousandPlusOneThousandth)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(1'000.001)),
         "1000.001"}));
}

TYPED_TEST_P(FloatTestSuite, LeadingZeroes)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(123.456)),
         "000123.456"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(123.000456)),
         "123.000456"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(1234.56)),
         "123.456e0001"}));
}

TYPED_TEST_P(FloatTestSuite, TrailingZeroes)
{
    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(1230.456)),
         "1230.456"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(123.456)),
         "123.456000"}));

    if constexpr (std::numeric_limits<
                      typename TestFixture::float_type>::max_exponent10 > 10) {
        EXPECT_TRUE(TestFixture::test_success(
            {static_cast<typename TestFixture::float_type>(
                 SCN_FLOAT_CONSTANT(1234560000000.0)),
             "123.456e10"}));
    }
}

TYPED_TEST_P(FloatTestSuite, Hex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(0x1.ap3)),
         "0x1.ap3"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(0x1.bp2)),
         "0x1.bp2"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(0x1.cp0)),
         "0x1.c"}));

    EXPECT_TRUE(TestFixture::test_success(
        {static_cast<typename TestFixture::float_type>(
             SCN_FLOAT_CONSTANT(0x0.dp1)),
         "0x0.dp1"}));
}

TYPED_TEST_P(FloatTestSuite, Infinity)
{
    if (!TestFixture::interface_type::supports_inf) {
        GTEST_SKIP() << "Infinities not supported by the reader";
    }

    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "inf"}));
    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "infinity"}));

    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "+inf"}));
    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "+infinity"}));

    EXPECT_TRUE(TestFixture::test_success(
        {-std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "-inf"}));
    EXPECT_TRUE(TestFixture::test_success(
        {-std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "-infinity"}));

    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "InF"}));
    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "INF"}));
    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "InFiNiTy"}));
    EXPECT_TRUE(TestFixture::test_success(
        {std::numeric_limits<typename TestFixture::float_type>::infinity(),
         "INFINITY"}));
}

TYPED_TEST_P(FloatTestSuite, Nan)
{
    using Float = typename TestFixture::float_type;
    if (!std::numeric_limits<Float>::has_quiet_NaN) {
        GTEST_SKIP() << "NaNs not supported by the float type";
    }
    if (!TestFixture::interface_type::supports_nan) {
        GTEST_SKIP() << "NaNs not supported by the reader";
    }

    EXPECT_TRUE(TestFixture::test("nan", make_nan_check<Float>(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("NaN", make_nan_check<Float>(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("NAN", make_nan_check<Float>(std::nullopt)));

    EXPECT_TRUE(TestFixture::test("+nan", make_nan_check<Float>(std::nullopt)));
    EXPECT_TRUE(
        TestFixture::test("-nan", make_nan_check<Float>(std::nullopt, true)));
}

TYPED_TEST_P(FloatTestSuite, NanWithPayload)
{
    using Float = typename TestFixture::float_type;
    if (!std::numeric_limits<Float>::has_quiet_NaN) {
        GTEST_SKIP() << "NaNs not supported by the float type";
    }
    if (!TestFixture::interface_type::supports_nan) {
        GTEST_SKIP() << "NaNs not supported by the reader";
    }

    const auto check = [](std::optional<std::uint64_t> payload,
                          bool negative = false) {
        return make_nan_check<Float>(payload, negative);
    };

    EXPECT_TRUE(TestFixture::test("nan(0)", check(0)));
    EXPECT_TRUE(TestFixture::test("nan(1234)", check(1234)));
    EXPECT_TRUE(TestFixture::test("nan(01234)", check(01234)));
    EXPECT_TRUE(TestFixture::test("nan(0o17)", check(15)));
    EXPECT_TRUE(TestFixture::test("nan(0O17)", check(15)));
    EXPECT_TRUE(TestFixture::test("nan(0x1234)", check(0x1234)));
    EXPECT_TRUE(TestFixture::test("NAN(0X1234)", check(0x1234)));
    EXPECT_TRUE(TestFixture::test("nan(0xaBc)", check(0xabc)));
    EXPECT_TRUE(TestFixture::test("nan(0b101)", check(5)));
    EXPECT_TRUE(TestFixture::test("nan(0B101)", check(5)));

    // `_` is allowed anywhere after the base prefix
    EXPECT_TRUE(TestFixture::test("nan(0x1_2)", check(0x12)));
    EXPECT_TRUE(TestFixture::test("nan(0x_1_2)", check(0x12)));
    EXPECT_TRUE(TestFixture::test("nan(0b_1_0_1_)", check(5)));
    EXPECT_TRUE(TestFixture::test("nan(0_17)", check(15)));
    EXPECT_TRUE(TestFixture::test("nan(1__2)", check(12)));
    EXPECT_TRUE(TestFixture::test("nan(12_)", check(12)));
    EXPECT_TRUE(TestFixture::test("nan(_12)", check(12)));

    EXPECT_TRUE(TestFixture::test("-nan(0x12)", check(0x12, true)));
    EXPECT_TRUE(TestFixture::test("+nan(0x12)", check(0x12)));

    // Invalid payloads give the default NaN
    EXPECT_TRUE(TestFixture::test("nan()", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(_)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(Foo_Bar)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("-nan(Foo_Bar)", check(std::nullopt, true)));
    EXPECT_TRUE(TestFixture::test("nan(0x)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(0x_)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(0b)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(0b2)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(089)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(0x1g)", check(std::nullopt)));
    EXPECT_TRUE(TestFixture::test("nan(_0x12)", check(std::nullopt)));

    // Payloads too large for the payload field of some (or all) types.
    // These give the default NaN instead of changing the quiet bit or the
    // exponent
    EXPECT_TRUE(TestFixture::test("nan(0x40)", check(0x40)));
    EXPECT_TRUE(TestFixture::test("nan(0x200)", check(0x200)));
    EXPECT_TRUE(TestFixture::test("nan(0x400000)", check(0x400000)));
    EXPECT_TRUE(
        TestFixture::test("nan(0x8000000000000)", check(0x8000000000000)));
    EXPECT_TRUE(TestFixture::test("nan(0xFFFFFFFFFFFFFFFF)",
                                  check(0xFFFFFFFFFFFFFFFF)));
    EXPECT_TRUE(
        TestFixture::test("nan(0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF)",
                          check(std::nullopt)));
}

TYPED_TEST_P(FloatTestSuite, Overflow)
{
    EXPECT_TRUE(
        TestFixture::test_failure(TestFixture::values::overflow_str,
                                  scn::scan_error::value_positive_overflow));
}

TYPED_TEST_P(FloatTestSuite, OverflowHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    EXPECT_TRUE(
        TestFixture::test_failure(TestFixture::values::overflow_hex_str,
                                  scn::scan_error::value_positive_overflow));
}

TYPED_TEST_P(FloatTestSuite, Underflow)
{
    EXPECT_TRUE(
        TestFixture::test_failure(TestFixture::values::underflow_str,
                                  scn::scan_error::value_positive_underflow));
}

// Less than half of the smallest subnormal, but not by much
TYPED_TEST_P(FloatTestSuite, UnderflowNearZero)
{
    EXPECT_TRUE(
        TestFixture::test_failure(TestFixture::values::near_underflow_str,
                                  scn::scan_error::value_positive_underflow));
}

TYPED_TEST_P(FloatTestSuite, UnderflowHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    EXPECT_TRUE(
        TestFixture::test_failure(TestFixture::values::underflow_hex_str,
                                  scn::scan_error::value_positive_underflow));
}

TYPED_TEST_P(FloatTestSuite, ExtremeExponents)
{
    using code = scn::scan_error::code_t;
    constexpr std::array<std::pair<std::string_view, code>, 14> cases{{
        {"1e2147483647", code::value_positive_overflow},
        {"1e2147483648", code::value_positive_overflow},
        {"1e99999999999", code::value_positive_overflow},
        {"1e2000000", code::value_positive_overflow},
        {"-1e99999999999", code::value_negative_overflow},
        {"1e-2147483648", code::value_positive_underflow},
        {"1e-99999999999", code::value_positive_underflow},
        {"1e-2000000", code::value_positive_underflow},
        {"-1e-99999999999", code::value_negative_underflow},
        // Exponents beyond the range of int64
        {"1e99999999999999999999", code::value_positive_overflow},
        {"1e18446744073709551616", code::value_positive_overflow},
        {"1e-99999999999999999999", code::value_positive_underflow},
        {"0.000001e99999999999999999999", code::value_positive_overflow},
        {"100000e-99999999999999999999", code::value_positive_underflow},
    }};
    for (auto [input, expected] : cases) {
        EXPECT_TRUE(TestFixture::test_failure(input, expected)) << input;
    }

    const auto long_exponent = std::string(400, '9');
    EXPECT_TRUE(TestFixture::test_failure("1e" + long_exponent,
                                          code::value_positive_overflow));
    EXPECT_TRUE(TestFixture::test_failure("1e-" + long_exponent,
                                          code::value_positive_underflow));
}

TYPED_TEST_P(FloatTestSuite, ExtremeExponentsHex)
{
    using code = scn::scan_error::code_t;
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }
    constexpr std::array<std::pair<std::string_view, code>, 8> cases{{
        {"0x1p2147483647", code::value_positive_overflow},
        {"0x1p99999999999", code::value_positive_overflow},
        {"0x1p-2147483648", code::value_positive_underflow},
        {"0x1p-99999999999", code::value_positive_underflow},
        // Exponents beyond the range of int64
        {"0x1p99999999999999999999", code::value_positive_overflow},
        {"0x1p-99999999999999999999", code::value_positive_underflow},
        {"0x0.000001p99999999999999999999", code::value_positive_overflow},
        {"0x100000p-99999999999999999999", code::value_positive_underflow},
    }};
    for (auto [input, expected] : cases) {
        EXPECT_TRUE(TestFixture::test_failure(input, expected)) << input;
    }

    const auto long_exponent = std::string(400, '9');
    EXPECT_TRUE(TestFixture::test_failure("0x1p" + long_exponent,
                                          code::value_positive_overflow));
    EXPECT_TRUE(TestFixture::test_failure("0x1p-" + long_exponent,
                                          code::value_positive_underflow));
}

TYPED_TEST_P(FloatTestSuite, ManyDigits)
{
    using Float = typename TestFixture::float_type;
    const auto one = static_cast<Float>(1.0);

    const auto zeroes = std::string(900, '0');
    EXPECT_TRUE(TestFixture::test_success({one, "1" + zeroes + "e-900"}));
    EXPECT_TRUE(TestFixture::test_success({one, "0." + zeroes + "1e901"}));
    EXPECT_TRUE(TestFixture::test_success({one, "1" + zeroes + "1e-901"}));
    EXPECT_TRUE(TestFixture::test_success({one, zeroes + "1"}));
}

TYPED_TEST_P(FloatTestSuite, Subnormal)
{
    ASSERT_TRUE(
        classify_float(TestFixture::values::subnormal.first).is_subnormal());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::subnormal));
}

TYPED_TEST_P(FloatTestSuite, SubnormalHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    ASSERT_TRUE(classify_float(TestFixture::values::subnormal_hex.first)
                    .is_subnormal());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::subnormal_hex));
}

// libstdc++ before 13.4 and 14.3 (GCC PR117321) guards the 16-bit float
// std::nextafter overloads with if (__is_constant_evaluated()), which isn't
// folded at -O0. The calls then refer to nextafterf16 and
// __builtin_nextafterf16b, which don't exist, so linking fails.
// On GCC, these can be evaluated at compile time instead.
template <typename T>
inline constexpr bool evaluate_nextafter_at_compile_time =
    SCN_GCC && (float_kind_for<T> == float_kind::f16 ||
                float_kind_for<T> == float_kind::bf16);

TYPED_TEST_P(FloatTestSuite, SubnormalMax)
{
    if constexpr (evaluate_nextafter_at_compile_time<
                      typename TestFixture::float_type>) {
        constexpr auto next = std::nextafter(
            TestFixture::values::subnormal_max.first,
            std::numeric_limits<typename TestFixture::float_type>::infinity());
        ASSERT_EQ(next,
                  std::numeric_limits<typename TestFixture::float_type>::min());
    }
    else {
        ASSERT_EQ(
            std::nextafter(TestFixture::values::subnormal_max.first,
                           std::numeric_limits<
                               typename TestFixture::float_type>::infinity()),
            std::numeric_limits<typename TestFixture::float_type>::min());
    }

    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::subnormal_max));
}

TYPED_TEST_P(FloatTestSuite, SubnormalMaxHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    if constexpr (evaluate_nextafter_at_compile_time<
                      typename TestFixture::float_type>) {
        constexpr auto next = std::nextafter(
            TestFixture::values::subnormal_max_hex.first,
            std::numeric_limits<typename TestFixture::float_type>::infinity());
        ASSERT_EQ(next,
                  std::numeric_limits<typename TestFixture::float_type>::min());
    }
    else {
        ASSERT_EQ(
            std::nextafter(TestFixture::values::subnormal_max_hex.first,
                           std::numeric_limits<
                               typename TestFixture::float_type>::infinity()),
            std::numeric_limits<typename TestFixture::float_type>::min());
    }
    EXPECT_TRUE(
        TestFixture::test_success(TestFixture::values::subnormal_max_hex));
}

TYPED_TEST_P(FloatTestSuite, SubnormalMin)
{
    ASSERT_EQ(
        TestFixture::values::subnormal_min.first,
        std::numeric_limits<typename TestFixture::float_type>::denorm_min());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::subnormal_min));
}

TYPED_TEST_P(FloatTestSuite, SubnormalMinHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    ASSERT_EQ(
        TestFixture::values::subnormal_min_hex.first,
        std::numeric_limits<typename TestFixture::float_type>::denorm_min());
    EXPECT_TRUE(
        TestFixture::test_success(TestFixture::values::subnormal_min_hex));
}

TYPED_TEST_P(FloatTestSuite, HexRoundingToSubnormalMin)
{
    using Float = typename TestFixture::float_type;
    using code = scn::scan_error::code_t;
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    // Hexfloats with exactly `bits` significant bits, scaled so that the
    // smallest subnormal is 2^bits units. The custom parser has to shift
    // all of the bits out when rounding.
    constexpr int bits = hex_significand_bits<Float>;
    constexpr int digits = bits / 4;
    constexpr int exponent = std::numeric_limits<Float>::min_exponent -
                             std::numeric_limits<Float>::digits - bits;
    const auto make = [](std::string_view significand, int exp) {
        return "0x" + std::string{significand} + "p" + std::to_string(exp);
    };
    const auto zeroes = std::string(digits - 1, '0');
    const auto denorm_min = std::numeric_limits<Float>::denorm_min();

    // Just below 1 unit
    EXPECT_TRUE(TestFixture::test_success(
        {denorm_min, make(std::string(digits, 'f'), exponent)}));
    // Exactly half a unit: rounds to even (zero)
    EXPECT_TRUE(TestFixture::test_failure(make("8" + zeroes, exponent),
                                          code::value_positive_underflow));
    // Just above half a unit
    EXPECT_TRUE(TestFixture::test_success(
        {denorm_min, make("8" + zeroes.substr(1) + "1", exponent)}));
    // Same, with a digit that doesn't fit in the significand
    EXPECT_TRUE(
        TestFixture::test_failure(make("8" + zeroes + "0", exponent - 4),
                                  code::value_positive_underflow));
    EXPECT_TRUE(TestFixture::test_success(
        {denorm_min, make("8" + zeroes + "1", exponent - 4)}));
    // Just below half a unit
    EXPECT_TRUE(
        TestFixture::test_failure(make(std::string(digits, 'f'), exponent - 1),
                                  code::value_positive_underflow));
}

TYPED_TEST_P(FloatTestSuite, Max)
{
    ASSERT_EQ(TestFixture::values::normal_max.first,
              std::numeric_limits<typename TestFixture::float_type>::max());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::normal_max));
}

TYPED_TEST_P(FloatTestSuite, MaxHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    ASSERT_EQ(TestFixture::values::normal_max_hex.first,
              std::numeric_limits<typename TestFixture::float_type>::max());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::normal_max_hex));
}

TYPED_TEST_P(FloatTestSuite, NormalMin)
{
    ASSERT_EQ(TestFixture::values::normal_min.first,
              std::numeric_limits<typename TestFixture::float_type>::min());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::normal_min));
}

TYPED_TEST_P(FloatTestSuite, NormalMinHex)
{
    if (!TestFixture::interface_type::supports_hex) {
        GTEST_SKIP() << "Hexfloats not supported by the reader";
    }

    ASSERT_EQ(TestFixture::values::normal_min_hex.first,
              std::numeric_limits<typename TestFixture::float_type>::min());
    EXPECT_TRUE(TestFixture::test_success(TestFixture::values::normal_min_hex));
}

TYPED_TEST_P(FloatTestSuite, FoundWithFuzzing)
{
    if constexpr (std::numeric_limits<
                      typename TestFixture::float_type>::min_exponent10 > -36) {
        GTEST_SKIP() << "Value out of range for this float type";
    }
    else {
        EXPECT_TRUE(TestFixture::test_success(
            {static_cast<typename TestFixture::float_type>(
                 SCN_FLOAT_CONSTANT(1.504632769e-36)),
             "1.504632769e-36"}));
    }
}

REGISTER_TYPED_TEST_SUITE_P(FloatTestSuite,
                            Zero,
                            ZeroWithZeroExponent,
                            ZeroWithOneExponent,
                            NegativeZero,
                            PositiveZero,
                            One,
                            OneWithExponent,
                            NegativeOne,
                            NegativeOneWithExponent,
                            PositiveOne,
                            PositiveOneWithExponent,
                            Pi,
                            OneThousandAndOne,
                            OneThousandPlusOneThousandth,
                            LeadingZeroes,
                            TrailingZeroes,
                            Hex,
                            Infinity,
                            Nan,
                            NanWithPayload,
                            Overflow,
                            OverflowHex,
                            Underflow,
                            UnderflowNearZero,
                            UnderflowHex,
                            ExtremeExponents,
                            ExtremeExponentsHex,
                            ManyDigits,
                            Subnormal,
                            SubnormalHex,
                            SubnormalMax,
                            SubnormalMaxHex,
                            SubnormalMin,
                            SubnormalMinHex,
                            HexRoundingToSubnormalMin,
                            Max,
                            MaxHex,
                            NormalMin,
                            NormalMinHex,
                            FoundWithFuzzing);

template <template <typename, typename> class T>
using all_float_test_suite_types = ::testing::Types<T<char, float>,
                                                    T<char, double>,
                                                    T<char, long double>,
                                                    T<wchar_t, float>,
                                                    T<wchar_t, double>,
                                                    T<wchar_t, long double>

#if SCN_HAS_STD_F16
                                                    ,
                                                    T<char, std::float16_t>,
                                                    T<wchar_t, std::float16_t>
#endif

#if SCN_HAS_STD_F32
                                                    ,
                                                    T<char, std::float32_t>,
                                                    T<wchar_t, std::float32_t>
#endif

#if SCN_HAS_STD_F64
                                                    ,
                                                    T<char, std::float64_t>,
                                                    T<wchar_t, std::float64_t>
#endif

#if SCN_HAS_STD_F128
                                                    ,
                                                    T<char, std::float128_t>,
                                                    T<wchar_t, std::float128_t>
#endif

#if SCN_HAS_STD_BF16
                                                    ,
                                                    T<char, std::bfloat16_t>,
                                                    T<wchar_t, std::bfloat16_t>
#endif
                                                    >;

template <typename Result, typename Candidate, bool Enabled>
struct append_if_enabled {
    using type = Result;
};
template <typename... Results, typename Candidate>
struct append_if_enabled<::testing::Types<Results...>, Candidate, true> {
    using type = ::testing::Types<Results..., Candidate>;
};

template <typename Remaining, typename Result = ::testing::Types<>>
struct filter_enabled_types {
    using type = Result;
};
template <typename Head, typename... Tail, typename Result>
struct filter_enabled_types<::testing::Types<Head, Tail...>, Result>
    : filter_enabled_types<
          ::testing::Types<Tail...>,
          typename append_if_enabled<Result, Head, Head::enabled>::type> {};

// gtest doesn't support empty type lists, because ProxyTypeList<>::type would
// be an ill-formed Types<>. Define `ProxyTypeList<>::type` as gtest's internal
// end-of-list marker (`None`) instead.
namespace testing::internal {
template <>
struct ProxyTypeList<> {
    using type = None;
};
}  // namespace testing::internal

template <typename List>
struct to_gtest_type_list {
    using type = List;
};
template <>
struct to_gtest_type_list<::testing::Types<>> {
    using type = ::testing::internal::ProxyTypeList<>;
};

// Interfaces with enabled == false are left out, so they don't show up as
// skipped tests. If none are enabled, the result is an empty type list,
// which instantiates no tests.
template <template <typename, typename> class T>
using float_test_suite_types = typename to_gtest_type_list<
    typename filter_enabled_types<all_float_test_suite_types<T>>::type>::type;
