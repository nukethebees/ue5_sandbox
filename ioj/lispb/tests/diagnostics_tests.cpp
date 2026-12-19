#include <lispb/diagnostic_reader.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/macro_expansions.h>
#include <lispb/sources.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <string_view>

namespace lispb {
namespace {
using Kind = DiagnosticKind;
static_assert(!FailureId::valid({}));
static_assert(FailureId::valid(DiagnosticId{0}));
template <Kind kind>
concept Recordable = requires(Diagnostics& diagnostics) { diagnostics.add<kind>({}); };
static_assert(!Recordable<Kind::Success>);
TEST(Diagnostics, PropagatesOneEvaluationAcrossBothResultKinds) {
    Strings strings;
    Diagnostics diagnostics{strings};
    auto const failure{diagnostics.add<Kind::UnknownProperty>({}, "bad")};
    int calls{};
    auto status = [&](auto read) -> DiagnosticId {
        using Result = DiagnosticId;
        RETURN_IF_ERROR(read());
        return {};
    };
    auto value = [&](auto read) -> ErrorOr<int> {
        using Result = ErrorOr<int>;
        RETURN_IF_ERROR(read());
        return ok<Result>(42);
    };
    auto failed_status = [&] {
        ++calls;
        return failure.get();
    };
    auto failed_value = [&]() -> ErrorOr<std::unique_ptr<int>> {
        using Result = ErrorOr<std::unique_ptr<int>>;
        ++calls;
        return err<Result>(failure);
    };
    EXPECT_EQ(status(failed_status), failure.get());
    EXPECT_EQ(status(failed_value), failure.get());
    EXPECT_EQ(value(failed_status), std::unexpected{failure});
    EXPECT_EQ(value(failed_value), std::unexpected{failure});
    EXPECT_EQ(calls, 4);
    EXPECT_EQ(status([] { return DiagnosticId{}; }), DiagnosticId{});
    auto owned = [&]() -> ErrorOr<std::unique_ptr<int>> {
        ++calls;
        return std::make_unique<int>(1);
    };
    EXPECT_EQ(value(owned), 42);
    std::unique_ptr<int> target;
    auto assign = [&](auto read) -> DiagnosticId {
        using Result = DiagnosticId;
        ASSIGN_OR_RETURN(target, read());
        return {};
    };
    EXPECT_EQ(assign(owned), DiagnosticId{});
    ASSERT_TRUE(target);
    EXPECT_EQ(assign(failed_value), failure.get());
    EXPECT_EQ(*target, 1);
    EXPECT_EQ(calls, 7);
    EXPECT_EQ(diagnostics.size(), 1u);
}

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
    auto first{diagnostics.add<Kind::UnknownProperty>({}, "count")};
    EXPECT_EQ(first.get(), DiagnosticId{0});
    diagnostics.add<Kind::IntegerMultiplicationOverflow>({}, max, std::uint64_t{2});
    diagnostics.add<Kind::IntegerDivisionByZero>({}, large);
    diagnostics.add<Kind::Float32DivisionByZero>({}, f, 0.f);
    diagnostics.add<Kind::Float64DivisionByZero>({}, d, 0.);
    diagnostics.add<Kind::UnknownProperty>({}, "width");
    DiagnosticReader reader{diagnostics};
    reader.read<Kind::UnknownProperty>([&](StringId id) { EXPECT_EQ(strings.view(id), "count"); });
    reader.read<Kind::IntegerMultiplicationOverflow>([&](auto a, auto b) {
        EXPECT_EQ(a, max);
        EXPECT_EQ(b, 2u);
    });
    reader.read<Kind::IntegerDivisionByZero>(
        [&](SignedMagnitude value) { EXPECT_EQ(value, large); });
    reader.read<Kind::Float32DivisionByZero>([&](float a, float b) {
        EXPECT_EQ(a, f);
        EXPECT_EQ(b, 0.f);
    });
    reader.read<Kind::Float64DivisionByZero>([&](double a, double b) {
        EXPECT_EQ(a, d);
        EXPECT_EQ(b, 0.);
    });
    reader.read<Kind::UnknownProperty>([&](StringId id) { EXPECT_EQ(strings.view(id), "width"); });
    reader.finish();
    diagnostics.clear();
    auto fresh{diagnostics.add<Kind::UnknownProperty>({}, "fresh")};
    EXPECT_EQ(fresh.get(), DiagnosticId{0});
    EXPECT_EQ(diagnostics.message(fresh), "unknown property ':fresh'");
}
TEST(Diagnostics, RendersCausesOnceAlongsideIndependentErrors) {
    Strings strings;
    Sources sources{strings};
    Diagnostics diagnostics{strings};
    auto cause{diagnostics.add<Kind::CannotOpenLispbSource>({}, "file", "missing")};
    auto context{diagnostics.add_context<Kind::CannotLoadModule>({}, cause, "data")};
    diagnostics.add_context<Kind::CannotLoadModule>({}, context, "entry");
    diagnostics.add<Kind::ExpectedExpression>({});
    auto messages{diagnostics.render(sources, MacroExpansions{})};
    ASSERT_EQ(messages.size(), 4u);
    EXPECT_TRUE(messages[0].contains("entry"));
    EXPECT_TRUE(messages[1].contains("data"));
    EXPECT_TRUE(messages[2].contains("missing"));
    EXPECT_TRUE(messages[3].contains("expected an expression"));
}
}
}
