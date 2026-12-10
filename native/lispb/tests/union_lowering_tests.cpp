#include "compiler_test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/compiler_storage.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <string>

namespace lispb::codegen {
using lispb::test_support::expect_contains_all;
namespace {

TEST(UnionLowering, GeneratesRawAlternativesAndFixedArrays) {
    CompilerTestContext ctx;
    auto& types{ctx.storage.cpp_types};
    auto manifest{parse_test_manifest(
        ctx,
        R"(
        (schema unions :header "Unions.h" :namespace project
            (union Payload :export-specifier PROJECT_API
                (member identifier std::uint32_t)
                (member values @value :count 3)
    (projections (cpp)))))",
        {{"value", types.add("Value", {types.dependency("Value", "Project/Value.h")})}})};

    auto const files{render_test_manifest(ctx, manifest)};

    ASSERT_EQ(files.size(), 1U);
    auto const& output{files.front().content};
    expect_contains_all(output,
                        {"#include <array>",
                         "#include \"Project/Value.h\"",
                         "namespace project",
                         "union PROJECT_API Payload",
                         "std::uint32_t identifier;",
                         "std::array<Value, 3> values;"});
}

TEST(UnionLowering, EmitsByValueDependenciesBeforeTheirUsers) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
        (schema unions :header "Unions.h"
            (union Outer (member inner Inner)
    (projections (cpp)))
            (union Inner (member value float)
    (projections (cpp)))))")};

    auto const files{render_test_manifest(ctx, manifest)};
    auto const& output{files.front().content};
    EXPECT_LT(output.find("union Inner"), output.find("union Outer"));
}

TEST(UnionLowering, GeneratesTaggedAggregateWithExplicitPayloadUnion) {
    CompilerTestContext ctx;
    auto& types{ctx.storage.cpp_types};
    auto manifest{parse_test_manifest(
        ctx,
        R"(
        (schema events :header "Events.h" :namespace events
            (enum EventKind std::uint8_t (value Spawn) (value Damage)
    (projections (cpp))))
        (schema unions :header "Unions.h" :namespace events
            (union EventPayload
                (member spawn std::uint32_t :case Spawn)
                (member damage std::uint16_t :count 4 :case Damage)
                (projections (cpp)))
            (record Event :export-specifier PROJECT_API
                (member tag @event_kind)
                (member payload @EventPayload :tag tag)
                (projections (cpp)))))",
        {{"event_kind",
          types.add("events::EventKind", {types.dependency("events::EventKind", "Events.h")})}})};

    auto const files{render_test_manifest(ctx, manifest)};

    ASSERT_EQ(files.size(), 2U);
    auto const& output{files.back().content};
    expect_contains_all(output,
                        {"#include \"Events.h\"",
                         "struct PROJECT_API Event",
                         "EventKind tag;",
                         "union EventPayload",
                         "std::uint32_t spawn;",
                         "std::array<std::uint16_t, 4> damage;",
                         "EventPayload payload;"});
}

} // namespace
} // namespace lispb::codegen
