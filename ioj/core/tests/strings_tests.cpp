#include <ioj/index_span.h>
#include <ioj/strings.h>

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace ioj {

TEST(Strings, EmbeddedNullsArePartOfTheInternedValue) {
    Strings strings;
    auto const text{std::string_view{"a\0b", 3}};
    auto const id{strings.intern(text)};
    EXPECT_EQ(strings.intern(text), id);
    EXPECT_NE(strings.intern("a"), id);
    EXPECT_EQ(strings.view(id), text);
}

TEST(Strings, RetainsViewsAndSliceIdentityAcrossGrowth) {
    Strings strings;
    auto const source{strings.intern("prefix.value.suffix")};
    auto const part{strings.slice(source, IndexSpan::from_half_open(7, 12))};
    auto const view{strings.view(part)};

    std::string const large_text(128 * 1024, 'x');
    auto const large{strings.intern(large_text)};
    EXPECT_EQ(strings.view(large), large_text);

    ASSERT_EQ(strings.view(part).data(), view.data());
    EXPECT_EQ(view, "value");
    EXPECT_EQ(strings.intern("value"), part);

    auto const nested{strings.slice(part, IndexSpan::from_half_open(1, 4))};
    EXPECT_EQ(strings.intern("alu"), nested);
}

}
