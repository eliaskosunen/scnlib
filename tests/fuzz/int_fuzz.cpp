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

#include "common/run_formats.h"

#include <charconv>

namespace scn::fuzz {
namespace {
[[noreturn]] void fail(std::string_view token, int base, std::string_view what)
{
    fuzz_fail(std::string{what} + ": token \"" + std::string{token} +
              "\", base " + std::to_string(base));
}

// Checks scnlib against std::from_chars on tokens that both must handle the
// same way: an optional '-' (signed types only) followed by digits valid in
// the base. scnlib must give the same value, consume the whole token, and
// report overflow the same way.
template <typename T>
void check_against_from_chars(std::string_view token, int base)
{
    T expected{};
    const auto expected_result = std::from_chars(
        token.data(), token.data() + token.size(), expected, base);
    SCN_ENSURE(expected_result.ptr == token.data() + token.size() ||
               expected_result.ec == std::errc::result_out_of_range);

    const auto format = base == 2    ? std::string{"{:b}"}
                        : base == 8  ? std::string{"{:o}"}
                        : base == 10 ? std::string{"{:d}"}
                        : base == 16 ? std::string{"{:x}"}
                                     : "{:r" + std::to_string(base) + "}";
    const auto result = scn::scan<T>(token, scn::runtime_format(format));

    if (expected_result.ec == std::errc::result_out_of_range) {
        const auto expected_code =
            token.front() == '-' ? scn::scan_error::value_negative_overflow
                                 : scn::scan_error::value_positive_overflow;
        if (result || result.error().code() != expected_code) {
            fail(token, base, "Overflow not reported like std::from_chars");
        }
    }
    else if (!result || result->value() != expected ||
             !result->range().empty()) {
        fail(token, base,
             "Value or consumed length differs from std::from_chars");
    }
}

void run_from_chars_comparison(const std::uint8_t* data, std::size_t size)
{
    constexpr std::size_t max_digits = 80;
    if (size < 3) {
        return;
    }
    const auto base = 2 + static_cast<int>(data[0] % 35);
    const auto type_index = data[1] % 4;
    const auto negative = (data[1] & 0x80) != 0;

    constexpr std::string_view digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::string token{};
    const bool is_signed = type_index == 0 || type_index == 2;
    if (negative && is_signed) {
        token.push_back('-');
    }
    for (std::size_t i = 2; i < size && i < max_digits + 2; ++i) {
        token.push_back(digits[data[i] % static_cast<std::size_t>(base)]);
    }

    switch (type_index) {
        case 0:
            return check_against_from_chars<std::int64_t>(token, base);
        case 1:
            return check_against_from_chars<std::uint64_t>(token, base);
        case 2:
            return check_against_from_chars<std::int32_t>(token, base);
        default:
            return check_against_from_chars<std::uint32_t>(token, base);
    }
}

void run(const std::uint8_t* data, std::size_t size)
{
    run_from_chars_comparison(data, size);

    const auto inputs = make_input_views(data, size);

    static const format_list formats{"{}",   "{:i}", "{:d}",   "{:L}", "{:x}",
                                     "{:b}", "{:o}", "{:B36}", "{:'}", "{:'L}"};
    run_formats(inputs, formats, [](auto& source, auto format) {
        run_formats_for_type<signed char>(source, format);
        run_formats_for_type<unsigned char>(source, format);
        run_formats_for_type<int>(source, format);
        run_formats_for_type<unsigned>(source, format);
        run_formats_for_type<long long>(source, format);
        run_formats_for_type<unsigned long long>(source, format);

#if SCN_HAS_INT128
        run_formats_for_type<scn::int128>(source, format);
        run_formats_for_type<scn::uint128>(source, format);
#endif
    });
}
}  // namespace
}  // namespace scn::fuzz

SCN_FUZZ_ENTRY(scn::fuzz::run)
