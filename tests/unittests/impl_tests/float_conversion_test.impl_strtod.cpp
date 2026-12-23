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

#include "float_conversion_test.h"

#include <cfenv>
#include <clocale>

namespace {

using namespace scn::test;

template <bool Localized, typename CharT, typename FloatT>
struct convert_strtod_interface
    : float_conversion_interface_base<
          Localized,
          scn::impl::float_conversion::convert_strtod_traits,
          CharT,
          FloatT> {};

INSTANTIATE_TYPED_TEST_SUITE_P(
    ClassicStrtod,
    FloatTestSuite,
    float_test_suite_types<make_classic_float_conversion_interface<
        convert_strtod_interface>::template type>);

INSTANTIATE_TYPED_TEST_SUITE_P(
    LocalizedStrtod,
    FloatTestSuite,
    float_test_suite_types<make_localized_float_conversion_interface<
        convert_strtod_interface>::template type>);

// Sets LC_NUMERIC to a locale with a comma as the decimal point,
// and restores the previous one on destruction
class comma_decimal_point_c_locale {
public:
    comma_decimal_point_c_locale()
        : m_previous(std::setlocale(LC_NUMERIC, nullptr))
    {
        for (const char* name :
             {"fi_FI.UTF-8", "de_DE.UTF-8", "fr_FR.UTF-8", "ru_RU.UTF-8"}) {
            if (std::setlocale(LC_NUMERIC, name) != nullptr) {
                if (std::string_view{std::localeconv()->decimal_point} == ",") {
                    m_set = true;
                    return;
                }
            }
        }
        std::setlocale(LC_NUMERIC, m_previous.c_str());
    }

    comma_decimal_point_c_locale(const comma_decimal_point_c_locale&) = delete;
    comma_decimal_point_c_locale& operator=(
        const comma_decimal_point_c_locale&) = delete;

    ~comma_decimal_point_c_locale()
    {
        std::setlocale(LC_NUMERIC, m_previous.c_str());
    }

    bool is_set() const
    {
        return m_set;
    }

private:
    std::string m_previous;
    bool m_set{false};
};

template <typename CharT, typename FloatT>
void test_strtod_with_comma_decimal_point()
{
    using traits = scn::impl::float_conversion::convert_strtod_traits;
    if constexpr (traits::enabled<CharT, FloatT>) {
        const auto convert = [](std::basic_string_view<CharT> source,
                                scn::detail::presentation_type type)
            -> scn::scan_expected<FloatT> {
            scn::detail::format_specs specs{};
            specs.type = type;
            FloatT value{};
            auto converter =
                scn::impl::float_conversion::basic_convert_float<CharT,
                                                                 traits>{};
            SCN_TRY(it, converter.convert_specs(source, value, specs, {}));
            if (it != source.end()) {
                return scn::detail::unexpected_scan_error(
                    scn::scan_error::invalid_scanned_value,
                    "Not all of the input was read");
            }
            return value;
        };

        const auto check_converted =
            [](const scn::scan_expected<FloatT>& result, FloatT expected) {
                if (!result) {
                    return testing::AssertionFailure()
                           << "Conversion failed: "
                           << testing::PrintToString(result.error());
                }
                return check_floating_eq(*result, expected);
            };

        using scn::detail::presentation_type;
        EXPECT_TRUE(check_converted(
            convert(widen<CharT>("3.25"), presentation_type::none),
            FloatT{3.25}));
        EXPECT_TRUE(check_converted(
            convert(widen<CharT>("-3.25e1"), presentation_type::none),
            FloatT{-32.5}));
        EXPECT_TRUE(check_converted(
            convert(widen<CharT>("0x1.8p1"), presentation_type::none),
            FloatT{3.0}));
        EXPECT_TRUE(check_converted(
            convert(widen<CharT>("1.8p1"), presentation_type::float_hex),
            FloatT{3.0}));
    }
    else {
        GTEST_SKIP() << "The strtod fallback isn't used for this type";
    }
}

// The strtod fallback uses the decimal point of the global C locale.
// It's only enabled with SCN_FORCE_STRTOD_FALLBACK on regular platforms.
TEST(StrtodFallbackTest, CommaDecimalPointInCLocale)
{
    const comma_decimal_point_c_locale locale{};
    if (!locale.is_set()) {
        GTEST_SKIP() << "No locale with a comma as the decimal point";
    }

    test_strtod_with_comma_decimal_point<char, float>();
    test_strtod_with_comma_decimal_point<char, double>();
    test_strtod_with_comma_decimal_point<char, long double>();
    test_strtod_with_comma_decimal_point<wchar_t, float>();
    test_strtod_with_comma_decimal_point<wchar_t, double>();
    test_strtod_with_comma_decimal_point<wchar_t, long double>();
}

template <typename CharT, typename FloatT>
void test_strtod_embedded_null()
{
#if SCN_DISABLE_STRTOD
    GTEST_SKIP() << "The strtod fallback is disabled";
#else   // SCN_DISABLE_STRTOD
    using traits = scn::impl::float_conversion::convert_strtod_traits;
    if constexpr (traits::enabled<CharT, FloatT>) {
        const CharT source[] = {CharT{'1'}, CharT{'.'}, CharT{'5'}, CharT{0},
                                CharT{'2'}};
        FloatT value{};
        bool can_fallback = true;
        auto result = traits::convert(
            std::basic_string_view<CharT>{source, 5}, value,
            scn::impl::float_conversion::kind_type::decimal, can_fallback);
        EXPECT_FALSE(result);
    }
    else {
        GTEST_SKIP() << "The strtod fallback isn't used for this type";
    }
#endif  // SCN_DISABLE_STRTOD
}

TEST(StrtodFallbackTest, EmbeddedNullIsNotACompleteRead)
{
    test_strtod_embedded_null<char, float>();
    test_strtod_embedded_null<char, double>();
    test_strtod_embedded_null<char, long double>();
    test_strtod_embedded_null<wchar_t, float>();
    test_strtod_embedded_null<wchar_t, double>();
    test_strtod_embedded_null<wchar_t, long double>();
}

#ifdef FE_UPWARD
// Restores the rounding mode of the thread, also if an assertion fails.
// Unused when the strtod fallback converts none of the floating-point types.
SCN_CLANG_PUSH
SCN_CLANG_IGNORE("-Wunneeded-member-function")
class rounding_mode_guard {
public:
    rounding_mode_guard() : m_mode(std::fegetround()) {}
    ~rounding_mode_guard()
    {
        std::fesetround(m_mode);
    }

    rounding_mode_guard(const rounding_mode_guard&) = delete;
    rounding_mode_guard& operator=(const rounding_mode_guard&) = delete;
    rounding_mode_guard(rounding_mode_guard&&) = delete;
    rounding_mode_guard& operator=(rounding_mode_guard&&) = delete;

private:
    int m_mode;
};
SCN_CLANG_POP

template <typename CharT, typename FloatT>
void test_strtod_ignores_rounding_mode()
{
#if SCN_DISABLE_STRTOD
    GTEST_SKIP() << "The strtod fallback is disabled";
#else   // SCN_DISABLE_STRTOD
    using traits = scn::impl::float_conversion::convert_strtod_traits;
    if constexpr (traits::enabled<CharT, FloatT>) {
        const auto convert =
            [](std::string_view narrow_source) -> std::optional<FloatT> {
            const auto source = widen<CharT>(narrow_source);
            FloatT value{};
            bool can_fallback = true;
            auto result = traits::convert(
                std::basic_string_view<CharT>{source}, value,
                scn::impl::float_conversion::kind_type::decimal, can_fallback);
            if (!result) {
                return std::nullopt;
            }
            return value;
        };

        const rounding_mode_guard guard;
        ASSERT_EQ(std::fesetround(FE_TONEAREST), 0);
        const auto tenth = convert("0.1");
        ASSERT_TRUE(tenth);
        const auto large = convert("1e23");
        ASSERT_TRUE(large);

        const auto check_ignores_mode = [&](int mode) {
            if (std::fesetround(mode) != 0) {
                return testing::AssertionFailure()
                       << "fesetround failed for mode " << mode;
            }
            const auto tenth_in_mode = convert("0.1");
            const auto large_in_mode = convert("1e23");
            const int mode_after = std::fegetround();

            if (mode_after != mode) {
                return testing::AssertionFailure()
                       << "rounding mode changed from " << mode << " to "
                       << mode_after;
            }
            if (auto result = check_that(tenth_in_mode, testing::Eq(tenth));
                !result) {
                return result << " (0.1 in rounding mode " << mode << ")";
            }
            if (auto result = check_that(large_in_mode, testing::Eq(large));
                !result) {
                return result << " (1e23 in rounding mode " << mode << ")";
            }
            return testing::AssertionSuccess();
        };

        EXPECT_TRUE(check_ignores_mode(FE_UPWARD));
        EXPECT_TRUE(check_ignores_mode(FE_DOWNWARD));
        EXPECT_TRUE(check_ignores_mode(FE_TOWARDZERO));
    }
    else {
        GTEST_SKIP() << "The strtod fallback isn't used for this type";
    }
#endif  // SCN_DISABLE_STRTOD
}

TEST(StrtodFallbackTest, RoundsToNearestRegardlessOfCallerRoundingMode)
{
    test_strtod_ignores_rounding_mode<char, float>();
    test_strtod_ignores_rounding_mode<char, double>();
    test_strtod_ignores_rounding_mode<char, long double>();
    test_strtod_ignores_rounding_mode<wchar_t, float>();
    test_strtod_ignores_rounding_mode<wchar_t, double>();
    test_strtod_ignores_rounding_mode<wchar_t, long double>();
}
#endif  // FE_UPWARD
}  // namespace
