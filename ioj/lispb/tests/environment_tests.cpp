#include <lispb/cpp/environment_guard.h>
#include <lispb/cpp/environments.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <array>
#include <stdexcept>

namespace lispb::cpp {
namespace {

TEST(Environments, ResolvesDeclarationsThroughIntroducedScopesAndParents) {
    Strings strings;
    Strings diagnostic_strings;
    Diagnostics diagnostics{diagnostic_strings};
    Environments environments;
    auto const a{strings.intern("a")};
    auto const foo{strings.intern("Foo")};
    auto const value{strings.intern("Value")};
    auto const global{environments.global()};
    auto const namespace_scope{
        environments.named(diagnostics, global, EnvironmentKind::namespace_, a).value()};
    auto const record{
        CppDeclarationId{NodeId{(static_cast<std::uint32_t>(NodeKind::struct_) << 24) | 7}}};
    auto const record_scope{
        environments.named(diagnostics, namespace_scope, EnvironmentKind::record, foo, record)
            .value()};
    auto const alias{CppDeclarationId{
        NodeId{(static_cast<std::uint32_t>(NodeKind::using_declaration) << 24) | 7}}};
    environments.declare(record_scope, value, alias);
    auto const block{
        environments.append(diagnostics, record_scope, EnvironmentKind::block).value()};

    EXPECT_TRUE(EnvironmentId{}.is_null());
    EXPECT_TRUE(environments.parent(global).is_null());
    EXPECT_EQ(environments.lookup(global, std::array{a, foo, value}).symbol.declaration, alias);
    EXPECT_EQ(environments.lookup(block, std::array{foo}).symbol.declaration, record);
    auto const value_symbol{environments.lookup(block, std::array{value}).symbol};
    EXPECT_EQ(value_symbol.declaration, alias);
    EXPECT_TRUE(value_symbol.introduced_scope.is_null());
    EXPECT_NE(record, alias);
    EXPECT_EQ(
        environments.named(diagnostics, namespace_scope, EnvironmentKind::record, foo).value(),
        record_scope);
}

TEST(Environments, StopsAtHidingDeclarationsAndUnknownOrAmbiguousScopes) {
    Strings strings;
    Strings diagnostic_strings;
    Diagnostics diagnostics{diagnostic_strings};
    Environments environments;
    auto const a{strings.intern("a")};
    auto const token{strings.intern("Token")};
    auto const outer{
        environments.named(diagnostics, environments.global(), EnvironmentKind::namespace_, a)
            .value()};
    auto const target{CppDeclarationId{FunctionId{1}}};
    environments.declare(outer, token, target);
    auto const block{environments.append(diagnostics, outer, EnvironmentKind::block).value()};
    environments.declare(block, a, CppDeclarationId{FunctionParameterId{1}});

    EXPECT_EQ(environments.lookup(block, std::array{a, token}).status, LookupStatus::missing);
    EXPECT_EQ(environments.lookup(block, std::array{token}).symbol.declaration, target);
    environments.mark_unknown(block);
    EXPECT_EQ(environments.lookup(block, std::array{token}).status, LookupStatus::unknown);

    auto const anonymous{
        environments.append(diagnostics, outer, EnvironmentKind::namespace_).value()};
    environments.declare(anonymous, token, CppDeclarationId{FunctionId{2}});
    environments.import_symbols(outer, anonymous);
    EXPECT_EQ(environments.lookup(outer, std::array{token}).status, LookupStatus::unknown);
}

TEST(Environments, RestoresNestedSelectionsAndResetsAllColumns) {
    Strings diagnostic_strings;
    Diagnostics diagnostics{diagnostic_strings};
    Environments environments;
    auto current{environments.global()};
    auto const record{environments.append(diagnostics, current, EnvironmentKind::record).value()};
    {
        EnvironmentGuard const guard{current, record};
        EXPECT_EQ(current, record);
        {
            auto const block{
                environments.append(diagnostics, current, EnvironmentKind::block).value()};
            EnvironmentGuard const inner{current, block};
            EXPECT_EQ(current, block);
        }
        EXPECT_EQ(current, record);
    }
    EXPECT_EQ(current, environments.global());
    environments.clear();
    EXPECT_EQ(environments.size(), 1);
    EXPECT_EQ(environments.kind(current), EnvironmentKind::global);
    EXPECT_TRUE(environments.symbols(current).empty());
}

TEST(Environments, ChecksCapacityBeforeNarrowingAnEnvironmentIndex) {
    Strings diagnostic_strings;
    Diagnostics diagnostics{diagnostic_strings};
    Environments environments;
    auto const limit{EnvironmentId::null_value};
    for (std::uint32_t index{1}; index < limit; ++index) {
        EXPECT_EQ(environments.append(diagnostics, environments.global(), EnvironmentKind::block)
                      .value()
                      .value,
                  index);
    }

    EXPECT_EQ(environments.size(), limit);
    EXPECT_FALSE(environments.append(diagnostics, environments.global(), EnvironmentKind::block));
    environments.clear();
    EXPECT_EQ(environments.append(diagnostics, environments.global(), EnvironmentKind::block)
                  .value()
                  .value,
              1);
}

}
}
