#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/syntax/sources.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string_view>

namespace lispb {
namespace {
using Kind = DiagnosticKind;
static_assert(!FailureId::valid({}));
static_assert(FailureId::valid(DiagnosticId{1}));
template <Kind kind>
concept Recordable = requires(Diagnostics& diagnostics) { diagnostics.add<kind>({}); };
static_assert(!Recordable<Kind::success>);
TEST(DiagnosticsDeathTest, RejectsRuntimeSuccessAsFailure) {
    DiagnosticId id{};
    EXPECT_DEATH(static_cast<void>(FailureId::make(id)), "A failure must identify");
}
TEST(Diagnostics, ReadsInterleavedRepeatedArgumentsInInsertionOrder) {
    Strings strings;
    Diagnostics diagnostics{strings};
    auto const max{std::numeric_limits<std::uint64_t>::max()};
    auto const large{SignedMagnitude::from_parts(true, max)};
    auto const f{std::numeric_limits<float>::max()};
    auto const d{std::numeric_limits<double>::lowest()};
    auto first{diagnostics.add<Kind::unknown_property>({}, "count")};
    EXPECT_EQ(first.get().value, 1u);
    diagnostics.add<Kind::integer_multiplication_overflow>({}, max, std::uint64_t{2});
    diagnostics.add<Kind::integer_division_by_zero>({}, large);
    diagnostics.add<Kind::float32_division_by_zero>({}, f, 0.f);
    diagnostics.add<Kind::float64_division_by_zero>({}, d, 0.);
    diagnostics.add<Kind::unknown_property>({}, "width");
    DiagnosticReader reader{diagnostics};
    reader.read<Kind::unknown_property>([&](StringId id) { EXPECT_EQ(strings.view(id), "count"); });
    reader.read<Kind::integer_multiplication_overflow>([&](auto a, auto b) {
        EXPECT_EQ(a, max);
        EXPECT_EQ(b, 2u);
    });
    reader.read<Kind::integer_division_by_zero>(
        [&](SignedMagnitude value) { EXPECT_EQ(value, large); });
    reader.read<Kind::float32_division_by_zero>([&](float a, float b) {
        EXPECT_EQ(a, f);
        EXPECT_EQ(b, 0.f);
    });
    reader.read<Kind::float64_division_by_zero>([&](double a, double b) {
        EXPECT_EQ(a, d);
        EXPECT_EQ(b, 0.);
    });
    reader.read<Kind::unknown_property>([&](StringId id) { EXPECT_EQ(strings.view(id), "width"); });
    reader.finish();
    diagnostics.clear();
    auto fresh{diagnostics.add<Kind::unknown_property>({}, "fresh")};
    EXPECT_EQ(fresh.get().value, 1u);
    EXPECT_EQ(diagnostics.message(fresh), "unknown property ':fresh'");
}
TEST(Diagnostics, RendersCausesOnceAlongsideIndependentErrors) {
    Strings strings;
    Sources sources{strings};
    Diagnostics diagnostics{strings};
    auto cause{diagnostics.add<Kind::cannot_open_lispb_source>({}, "file", "missing")};
    auto context{diagnostics.add_context<Kind::cannot_load_module>({}, cause, "data")};
    diagnostics.add_context<Kind::cannot_load_module>({}, context, "entry");
    diagnostics.add<Kind::expected_expression>({});
    auto messages{diagnostics.render(sources)};
    ASSERT_EQ(messages.size(), 4u);
    EXPECT_TRUE(messages[0].contains("entry"));
    EXPECT_TRUE(messages[1].contains("data"));
    EXPECT_TRUE(messages[2].contains("missing"));
    EXPECT_TRUE(messages[3].contains("expected an expression"));
}
}
}
