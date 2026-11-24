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

#include "test_common.h"

#include <scn/scan.h>

#if !SCN_DISABLE_CHRONO

#include <scn/chrono.h>

namespace scn::test {
using sys_seconds =
    std::chrono::time_point<std::chrono::system_clock, std::chrono::seconds>;
using sys_milliseconds = std::chrono::time_point<std::chrono::system_clock,
                                                 std::chrono::milliseconds>;
using sys_microseconds = std::chrono::time_point<std::chrono::system_clock,
                                                 std::chrono::microseconds>;
using sys_nanoseconds = std::chrono::time_point<std::chrono::system_clock,
                                                std::chrono::nanoseconds>;
using system_time_point = std::chrono::system_clock::time_point;

template <typename T>
testing::AssertionResult check_format_error(std::string_view input,
                                            std::string_view format,
                                            std::string_view message)
{
    if (auto result = check_that(
            scn::scan<T>(input, scn::runtime_format(format)),
            FailedWithMessage(scn::scan_error::invalid_format_string, message));
        !result) {
        return result << "\n  Format: " << format;
    }
    return testing::AssertionSuccess();
}

}  // namespace scn::test

#endif  // !SCN_DISABLE_CHRONO
