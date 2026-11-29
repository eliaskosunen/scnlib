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

#include "wrapped_gtest.h"

#include <scn/scan.h>

namespace {
TEST(FormatStringParserTest, ParsePresentationType)
{
    EXPECT_EQ(scn::detail::parse_presentation_type('i'),
              scn::detail::presentation_type::int_generic);
    EXPECT_EQ(scn::detail::parse_presentation_type('r'),
              scn::detail::presentation_type::int_arbitrary_base);
    EXPECT_EQ(scn::detail::parse_presentation_type('a'),
              scn::detail::parse_presentation_type('A'));
    EXPECT_EQ(scn::detail::parse_presentation_type('e'),
              scn::detail::parse_presentation_type(L'E'));
    EXPECT_EQ(scn::detail::parse_presentation_type('U'),
              scn::detail::presentation_type::unicode);
    EXPECT_EQ(scn::detail::parse_presentation_type('?'),
              scn::detail::presentation_type::escaped_character);
    EXPECT_EQ(scn::detail::parse_presentation_type('z'),
              scn::detail::presentation_type::none);
}

struct mock_specs_setter : public scn::detail::specs_setter {
    constexpr mock_specs_setter(scn::detail::format_specs& specs) noexcept
        : scn::detail::specs_setter(specs)
    {
    }

    void on_error(const char* msg)
    {
        latest_error = msg;
    }

    const char* latest_error{nullptr};
};

class FormatStringParserWidthTest : public ::testing::Test {
protected:
    scn::detail::format_specs specs{};
    mock_specs_setter handler{specs};
};

TEST_F(FormatStringParserWidthTest, WidthTooLarge)
{
    std::string_view input{"9999999999999999999999999999999999}"};
    std::ignore = scn::detail::parse_width(
        input.data(), input.data() + input.size(), handler);
    ASSERT_NE(handler.latest_error, nullptr);
}
}  // namespace
