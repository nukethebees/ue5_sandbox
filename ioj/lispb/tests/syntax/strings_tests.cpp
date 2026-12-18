#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace lispb {

TEST(Strings, DeduplicatesTextAndSourceSlicesWithoutCopyingSourceBytes) {
    Strings strings;
    auto const source{strings.intern("prefix shared suffix")};
    auto const bytes{strings.byte_size()};
    auto const word{strings.slice(source, 7, 6)};
    EXPECT_EQ(strings.view(word), "shared");
    EXPECT_EQ(strings.view(word).data(), strings.view(source).data() + 7);
    EXPECT_EQ(strings.intern("shared"), word);
    EXPECT_EQ(strings.slice(source, 7, 6), word);
    EXPECT_EQ(strings.find("shared"), word);
    EXPECT_EQ(strings.byte_size(), bytes);
    EXPECT_EQ(strings.slice_count(), 3U);
    EXPECT_EQ(strings.intern(""), StringId{});
    EXPECT_EQ(strings.find("missing"), StringId{});
}

TEST(Strings, SourceSlicesAndIdsSurviveCharacterBufferGrowth) {
    Strings strings;
    auto const source{strings.intern("prefix shared suffix")};
    auto const word{strings.slice(source, 7, 6)};

    static_cast<void>(strings.intern(std::string(100000, 'r')));

    EXPECT_EQ(strings.view(source), "prefix shared suffix");
    EXPECT_EQ(strings.view(word), "shared");
    EXPECT_EQ(strings.intern("shared"), word);
    EXPECT_EQ(strings.view(word).data(), strings.view(source).data() + 7);
}

TEST(Strings, EmbeddedNullsArePartOfTheInternedValue) {
    Strings strings;
    auto const text{std::string_view{"a\0b", 3}};
    auto const id{strings.intern(text)};
    EXPECT_EQ(strings.intern(text), id);
    EXPECT_NE(strings.intern("a"), id);
    EXPECT_EQ(strings.view(id), text);
}

}
