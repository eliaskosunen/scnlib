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

#include <scn/fwd.h>

#if !SCN_DISABLE_LOCALE

#include <locale>
#include <string>
#include <utility>

namespace scn::test {
template <typename CharT>
class test_numpunct : public std::numpunct<CharT> {
public:
    test_numpunct(std::string grouping,
                  CharT thousands_sep,
                  CharT decimal_point)
        : m_grouping(std::move(grouping)),
          m_thousands_sep(thousands_sep),
          m_decimal_point(decimal_point)
    {
    }

protected:
    CharT do_thousands_sep() const override
    {
        return m_thousands_sep;
    }
    std::string do_grouping() const override
    {
        return m_grouping;
    }
    CharT do_decimal_point() const override
    {
        return m_decimal_point;
    }

private:
    std::string m_grouping;
    CharT m_thousands_sep;
    CharT m_decimal_point;
};

// The classic locale with a `numpunct` facet using the given grouping and
// separators. With the default arguments, digits aren't grouped.
template <typename CharT>
std::locale make_numpunct_locale(std::string grouping = {},
                                 CharT thousands_sep = CharT{','},
                                 CharT decimal_point = CharT{'.'})
{
    return {std::locale::classic(),
            new test_numpunct<CharT>{std::move(grouping), thousands_sep,
                                     decimal_point}};
}

// A locale where the comma is both the thousands separator and
// the decimal point.
template <typename CharT>
std::locale make_decimal_comma_locale()
{
    return make_numpunct_locale<CharT>("", CharT{','}, CharT{','});
}

// A locale that groups digits by three, with `,` as the thousands separator
// and `.` as the decimal point.
template <typename CharT>
std::locale make_grouping_locale()
{
    return make_numpunct_locale<CharT>("\3");
}
}  // namespace scn::test

#endif  // !SCN_DISABLE_LOCALE
