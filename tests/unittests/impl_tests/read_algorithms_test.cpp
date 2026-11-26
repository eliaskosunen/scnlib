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

#include "../test_common.h"

#include <scn/impl.h>

#include <deque>

namespace {

using namespace scn::test;

using namespace std::string_view_literals;

auto make_non_contiguous_buffer_range(std::string_view in)
{
    static std::deque<char> mem;
    mem.clear();
    std::copy(in.begin(), in.end(), std::back_inserter(mem));

    static std::optional<
        scn::detail::basic_scan_forward_range_buffer<std::deque<char>>>
        buffer{};
    buffer.reset();
    buffer.emplace(mem);

    return scn::ranges::subrange{
        scn::detail::basic_scan_buffer<char>::iterator{&*buffer, 0},
        scn::ranges::default_sentinel};
}

// Every algorithm is run on a contiguous and a non-contiguous source
struct contiguous {
    static constexpr const char* name = "Contiguous";

    static std::string_view make(std::string_view in)
    {
        return in;
    }
};

struct non_contiguous {
    static constexpr const char* name = "NonContiguous";

    static auto make(std::string_view in)
    {
        return make_non_contiguous_buffer_range(in);
    }
};

struct source_kind_name {
    template <typename Source>
    static std::string GetName(int)
    {
        return Source::name;
    }
};

using SourceKindTypes = ::testing::Types<contiguous, non_contiguous>;

// Test names start with the name of the algorithm, without `read_`
template <typename Source>
class ReadAlgorithmsTest : public ::testing::Test {};

TYPED_TEST_SUITE(ReadAlgorithmsTest, SourceKindTypes, source_kind_name);

// read_all

TYPED_TEST(ReadAlgorithmsTest, All)
{
    auto src = TypeParam::make("foo");
    auto it = scn::impl::read_all(src);
    EXPECT_EQ(it, src.end());
}

// read_exactly_n_code_units

TYPED_TEST(ReadAlgorithmsTest, ExactlyNCodeUnitsReadAll)
{
    auto src = TypeParam::make("foo");
    auto it = scn::impl::read_exactly_n_code_units(src, 3);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, src.end());
}
TYPED_TEST(ReadAlgorithmsTest, ExactlyNCodeUnitsReadLess)
{
    auto src = TypeParam::make("foo");
    auto it = scn::impl::read_exactly_n_code_units(src, 2);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, scn::ranges::next(src.begin(), 2));
}
TYPED_TEST(ReadAlgorithmsTest, ExactlyNCodeUnitsReadMore)
{
    auto src = TypeParam::make("foo");
    auto it = scn::impl::read_exactly_n_code_units(src, 4);
    ASSERT_THAT(it, Failed());
}

// read_code_point(_into)

TYPED_TEST(ReadAlgorithmsTest, CodePointIntoSingleCodeUnitCodePoint)
{
    auto src = TypeParam::make("ab");
    auto [it, cp] = scn::impl::read_code_point_into(src);
    EXPECT_EQ(it, scn::ranges::next(src.begin()));
    EXPECT_EQ(cp, "a"sv);
}
TYPED_TEST(ReadAlgorithmsTest, CodePointIntoMultipleCodeUnitCodePoint)
{
    auto src = TypeParam::make("äö");
    auto [it, cp] = scn::impl::read_code_point_into(src);
    EXPECT_EQ(it, scn::ranges::next(src.begin(), 2));
    EXPECT_EQ(cp, "ä"sv);
}

// read_exactly_n_code_points

TYPED_TEST(ReadAlgorithmsTest, ExactlyNCodePointsReadAll)
{
    auto src = TypeParam::make("aäö");
    auto it = scn::impl::read_exactly_n_code_points(src, 3);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, src.end());
}
TYPED_TEST(ReadAlgorithmsTest, ExactlyNCodePointsReadLess)
{
    auto src = TypeParam::make("aäö");
    auto it = scn::impl::read_exactly_n_code_points(src, 2);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, scn::ranges::next(src.begin(), 3));
}
TYPED_TEST(ReadAlgorithmsTest, ExactlyNCodePointsReadMore)
{
    auto src = TypeParam::make("aäö");
    auto it = scn::impl::read_exactly_n_code_points(src, 4);
    ASSERT_THAT(it, Failed());
}

// read_until_code_unit

constexpr bool is_literal_space(char ch)
{
    return ch == ' ';
}

TYPED_TEST(ReadAlgorithmsTest, UntilCodeUnitReadSome)
{
    auto src = TypeParam::make("a b");
    auto it = scn::impl::read_until_code_unit(src, is_literal_space);
    EXPECT_EQ(*it, ' ');
}
TYPED_TEST(ReadAlgorithmsTest, UntilCodeUnitReadNone)
{
    auto src = TypeParam::make(" ab");
    auto it = scn::impl::read_until_code_unit(src, is_literal_space);
    EXPECT_EQ(it, src.begin());
    EXPECT_EQ(*it, ' ');
}
TYPED_TEST(ReadAlgorithmsTest, UntilCodeUnitReadAll)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_until_code_unit(src, is_literal_space);
    EXPECT_EQ(it, src.end());
}

// read_while_code_unit

constexpr bool is_not_literal_space(char ch)
{
    return ch != ' ';
}

TYPED_TEST(ReadAlgorithmsTest, WhileCodeUnitReadSome)
{
    auto src = TypeParam::make("a b");
    auto it = scn::impl::read_while_code_unit(src, is_not_literal_space);
    EXPECT_EQ(*it, ' ');
}
TYPED_TEST(ReadAlgorithmsTest, WhileCodeUnitReadNone)
{
    auto src = TypeParam::make(" ab");
    auto it = scn::impl::read_while_code_unit(src, is_not_literal_space);
    EXPECT_EQ(it, src.begin());
    EXPECT_EQ(*it, ' ');
}
TYPED_TEST(ReadAlgorithmsTest, WhileCodeUnitReadAll)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_while_code_unit(src, is_not_literal_space);
    EXPECT_EQ(it, src.end());
}

// read_until1_code_unit

TYPED_TEST(ReadAlgorithmsTest, Until1CodeUnitReadAll)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_until1_code_unit(src, is_literal_space);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, src.end());
}
TYPED_TEST(ReadAlgorithmsTest, Until1CodeUnitReadOne)
{
    auto src = TypeParam::make("a b");
    auto it = scn::impl::read_until1_code_unit(src, is_literal_space);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, scn::ranges::next(src.begin()));
    EXPECT_EQ(**it, ' ');
}
TYPED_TEST(ReadAlgorithmsTest, Until1CodeUnitReadNone)
{
    auto src = TypeParam::make(" ab");
    auto it = scn::impl::read_until1_code_unit(src, is_literal_space);
    ASSERT_THAT(it, Failed());
}

// read_while1_code_unit

TYPED_TEST(ReadAlgorithmsTest, While1CodeUnitReadAll)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_while1_code_unit(src, is_not_literal_space);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, src.end());
}
TYPED_TEST(ReadAlgorithmsTest, While1CodeUnitReadOne)
{
    auto src = TypeParam::make("a b");
    auto it = scn::impl::read_while1_code_unit(src, is_not_literal_space);
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, scn::ranges::next(src.begin()));
    EXPECT_EQ(**it, ' ');
}
TYPED_TEST(ReadAlgorithmsTest, While1CodeUnitReadNone)
{
    auto src = TypeParam::make(" ab");
    auto it = scn::impl::read_while1_code_unit(src, is_not_literal_space);
    ASSERT_THAT(it, Failed());
}

// read_until_code_point

constexpr bool is_smiling_emoji(char32_t cp)
{
    return cp == 0x1f60a;  // 😊
}

TYPED_TEST(ReadAlgorithmsTest, UntilCodePointReadSome)
{
    auto src = TypeParam::make("a😊b");
    auto it = scn::impl::read_until_code_point(src, is_smiling_emoji);
    EXPECT_EQ(it, scn::ranges::next(src.begin()));
}
TYPED_TEST(ReadAlgorithmsTest, UntilCodePointReadNone)
{
    auto src = TypeParam::make("😊ab");
    auto it = scn::impl::read_until_code_point(src, is_smiling_emoji);
    EXPECT_EQ(it, src.begin());
}
TYPED_TEST(ReadAlgorithmsTest, UntilCodePointReadAll)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_until_code_point(src, is_smiling_emoji);
    EXPECT_EQ(it, src.end());
}

// read_matching_code_unit

TYPED_TEST(ReadAlgorithmsTest, MatchingCodeUnitMatch)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_matching_code_unit(src, 'a');
    ASSERT_THAT(it, Succeeded());
    EXPECT_EQ(*it, scn::ranges::next(src.begin()));
    EXPECT_EQ(**it, 'b');
}
TYPED_TEST(ReadAlgorithmsTest, MatchingCodeUnitNoMatch)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_matching_code_unit(src, 'b');
    ASSERT_THAT(it, Failed());
}

// read_while_classic_space

TYPED_TEST(ReadAlgorithmsTest, WhileClassicSpaceSingleMatch)
{
    auto src = TypeParam::make(" abc");
    auto it = scn::impl::read_while_classic_space(src);
    EXPECT_EQ(it, scn::ranges::next(src.begin()));
    EXPECT_EQ(*it, 'a');
}
TYPED_TEST(ReadAlgorithmsTest, WhileClassicSpaceNoMatch)
{
    auto src = TypeParam::make("abc");
    auto it = scn::impl::read_while_classic_space(src);
    EXPECT_EQ(it, src.begin());
    EXPECT_EQ(*it, 'a');
}
TYPED_TEST(ReadAlgorithmsTest, WhileClassicSpaceMatchAll)
{
    auto src = TypeParam::make("   ");
    auto it = scn::impl::read_while_classic_space(src);
    EXPECT_EQ(it, src.end());
}
TYPED_TEST(ReadAlgorithmsTest, WhileClassicSpaceEmpty)
{
    auto src = TypeParam::make("");
    auto it = scn::impl::read_while_classic_space(src);
    EXPECT_EQ(it, src.begin());
    EXPECT_EQ(it, src.end());
}

TEST(ReadWhileClassicSpace, RepeatedNonContiguous)
{
    auto src = make_non_contiguous_buffer_range("0\n0");

    auto it = scn::impl::read_while_classic_space(src);
    EXPECT_EQ(it, src.begin());
    EXPECT_EQ(*it, '0');

    ++it;
    it = scn::impl::read_while_classic_space(
        scn::ranges::subrange{it, src.end()});
    EXPECT_NE(it, src.end());
    EXPECT_EQ(*it, '0');

    ++it;
    it = scn::impl::read_while_classic_space(
        scn::ranges::subrange{it, src.end()});
    EXPECT_EQ(it, src.end());
}

TEST(ReadWhileClassicSpace, MultiByteSplitAcrossChunksNonContiguous)
{
    // Longer than the first contiguous segment of the buffer
    const auto src = std::string(40, ' ') + "\xe2\x80\xa8 x";
    auto deque = make_non_contiguous(src);
    auto buf = scn::detail::make_range_scan_buffer(deque);

    auto it = scn::impl::read_while_classic_space(buf.get());
    EXPECT_EQ(*it, 'x');
    EXPECT_EQ(scn::ranges::distance(buf.get().begin(), it),
              static_cast<std::ptrdiff_t>(src.size() - 1));
}
}  // namespace
