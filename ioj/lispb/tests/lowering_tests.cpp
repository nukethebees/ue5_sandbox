#include "test_context.h"
#include "test_utilities.h"

#include <lispb/generated_file.h>

#include <gtest/gtest.h>

#include <format>
#include <string_view>

namespace lispb::cpp {
namespace {

TEST(Lowering, EmitsStandaloneNativeEnumApi) {
    struct HelperSelection {
        std::string_view helper;
        std::string_view spelling;
    };
    constexpr HelperSelection selections[]{
        {"to-string", "using ioj::to_string;"},
        {"to-display-string", "using ioj::to_display_string;"},
        {"to-serialized-string", "using ioj::to_serialized_string;"},
        {"try-parse-serialized", "std::optional<State> try_parse_serialized_state("},
        {"traits", "struct EnumTraits<"},
        {"cycle-next", "State cycle_next("},
        {"cycle-previous", "State cycle_previous("},
    };
    for (auto const& [helper, spelling] : selections) {
        TestContext selected_ctx;
        auto const source{std::format(R"(
(enum State :enum-array true :helpers ({})
              (value Idle :value 0 :serialized-name "idle"))

(export-cpp (header Selected.h State))
)",
                                      helper)};
        auto const selected{
            render_ok(selected_ctx, analyze_ok(selected_ctx, source)).front().content};
        for (auto const& [candidate, candidate_spelling] : selections) {
            EXPECT_EQ(selected.contains(candidate_spelling), candidate == helper)
                << spelling << ": " << candidate_spelling;
        }
    }
}

TEST(Lowering, GeneratesEnumFormatterWhenEnabled) {
    for (auto const enabled : {false, true}) {
        SCOPED_TRACE(enabled);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
(enum State :helpers (to-string {})
              (value Ready))

(export-cpp (header States.h (namespace example State)))
)",
                                                   enabled ? "formatter" : ""))};
        auto const output{render_ok(ctx, analyzed).front().content};
        EXPECT_EQ(output.contains("ioj/enum_formatter.h"), enabled);
        EXPECT_EQ(output.contains("ioj::EnumFormatter<"), enabled);
        EXPECT_EQ(output.contains("struct formatter<"), enabled);
    }
}

TEST(Lowering, EnumFormatterRequiresNameConversion) {
    TestContext ctx;
    auto const analyzed{analyze_source(ctx, R"(
(enum State :helpers (formatter)
          (value Ready))

(export-cpp (header States.h State))
)")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.message(analyzed.error()),
              "Enum 'State' formatter requires the to-string helper");
}

} // namespace
} // namespace lispb::cpp
