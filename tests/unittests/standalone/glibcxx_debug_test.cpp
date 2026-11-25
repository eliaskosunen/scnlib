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

// Checks that scanning standard containers works with libstdc++'s debug mode
// (`_GLIBCXX_DEBUG`), which wraps container iterators in `_Safe_iterator`.
// `scn/scan.h` is included before any container header on purpose: the library
// must work even when no debug-mode container header precedes it.
#include <scn/scan.h>

#include <iostream>
#include <list>
#include <vector>

namespace {
#if SCN_STDLIB_GLIBCXX
// Debug-mode vector iterators must still be recognized as contiguous, so that
// scanning a vector doesn't go through the slower non-contiguous path.
// List iterators never are.
static_assert(
    scn::detail::can_make_address_from_iterator<std::vector<char>::iterator>);
static_assert(scn::detail::can_make_address_from_iterator<
              std::vector<char>::const_iterator>);
static_assert(!scn::detail::can_make_address_from_iterator<
              std::list<char>::const_iterator>);
#endif

int failures = 0;

void check(bool condition, const char* what)
{
    if (!condition) {
        std::cerr << "FAILED: " << what << '\n';
        ++failures;
    }
}
}  // namespace

int main()
{
    const std::vector<char> vector{'4', '2', ' ', 'x'};
    auto vector_result = scn::scan<int>(vector, "{}");
    check(vector_result && vector_result->value() == 42, "vector value");
    check(vector_result && *vector_result->begin() == ' ', "vector leftover");

    const std::vector<char> empty_vector{};
    auto empty_vector_result = scn::scan<int>(empty_vector, "{}");
    check(!empty_vector_result && empty_vector_result.error().code() ==
                                      scn::scan_error::end_of_input,
          "empty vector");

    const std::list<char> list{'7'};
    auto list_result = scn::scan<int>(list, "{}");
    check(list_result && list_result->value() == 7, "list value");

    return failures == 0 ? 0 : 1;
}
