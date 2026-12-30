#include <ioj/index_span.h>
#include <ioj/string_storage.h>
#include <ioj/strings.h>

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace ioj {

TEST(StringStorage, TerminatedTextAndViewsSurviveGrowth) {
    StringStorage storage;
    auto const plain{storage.append("plain")};
    auto const text{storage.append_terminated("value")};
    auto const empty{storage.append_terminated({})};
    EXPECT_EQ(text.offset, plain.end());
    EXPECT_EQ(text.count, 5U);
    EXPECT_EQ(empty.offset, text.end() + 1U);
    EXPECT_TRUE(empty.is_empty());

    auto const view{storage.view(plain)};
    auto const value{storage.c_str(text)};
    auto const zero{storage.c_str(empty)};
    auto const large{storage.append(std::string(128 * 1024, 'x'))};

    EXPECT_EQ(large.offset, empty.offset + 1U);
    EXPECT_EQ(storage.view(plain).data(), view.data());
    EXPECT_EQ(view, "plain");
    EXPECT_EQ(storage.view(text), "value");
    EXPECT_EQ(storage.c_str(text), value);
    EXPECT_EQ(storage.c_str(empty), zero);
    EXPECT_EQ(value[text.count], '\0');
    EXPECT_EQ(*zero, '\0');
}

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
