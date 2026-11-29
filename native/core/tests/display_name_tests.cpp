#include <ioj/display_name.h>

#include <gtest/gtest.h>

#include <initializer_list>

TEST(NativeCoreDisplayName, FormatsWordSeparatorsCaseAndNumberBoundaries) {
    struct DisplayNameCase {
        char const* identifier;
        char const* expected;
    };

    for (auto const& [identifier, expected] : {DisplayNameCase{"a_b_c", "A B C"},
                                               DisplayNameCase{"level_one", "Level One"},
                                               DisplayNameCase{"test_level_42", "Test Level 42"},
                                               DisplayNameCase{"", ""},
                                               DisplayNameCase{"singleword", "Singleword"},
                                               DisplayNameCase{"__42", "42"},
                                               DisplayNameCase{"Level1", "Level 1"},
                                               DisplayNameCase{"Level123", "Level 123"}}) {
        SCOPED_TRACE(identifier);
        EXPECT_EQ(ioj::format_level_display_name(identifier), expected);
    }
}
