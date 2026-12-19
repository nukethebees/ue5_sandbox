#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <string_view>

namespace lispb {

TEST(Strings, EmbeddedNullsArePartOfTheInternedValue) {
    Strings strings;
    auto const text{std::string_view{"a\0b", 3}};
    auto const id{strings.intern(text)};
    EXPECT_EQ(strings.intern(text), id);
    EXPECT_NE(strings.intern("a"), id);
    EXPECT_EQ(strings.view(id), text);
}

}
