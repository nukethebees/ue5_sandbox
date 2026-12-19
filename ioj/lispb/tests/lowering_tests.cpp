#include "test_context.h"
#include "test_utilities.h"

#include <lispb/diagnostics.h>
#include <lispb/text_artifact.h>

#include <gtest/gtest.h>

#include <format>
#include <initializer_list>
#include <string_view>

namespace lispb::cpp {
namespace {

void expect_in_order(std::string_view output, std::initializer_list<std::string_view> fragments) {
    for (auto fragment : fragments) {
        auto const position{output.find(fragment)};
        ASSERT_NE(position, std::string_view::npos) << "Expected " << fragment << " in " << output;
        output.remove_prefix(position + fragment.size());
    }
}

TEST(Lowering, OrdersTypedFieldsInFlattenedRecordsAndUnionPayloads) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum Mode (value Idle) (value Active))
(packed-record Details (member mode Mode))
(packed-record Payload (member count U8))
(tagged-union Action (tag Kind) (case Move Payload) (case Stop))
(packed-record Packet (member details Details) (member action Action))
(export-cpp (header "Packet.h" Packet Action Payload Kind Mode))
)"))};

    auto const& output{files.front().content};
    expect_in_order(output, {"enum class Mode", "struct Packet", "details_mode()"});
    expect_in_order(output, {"struct Payload", "struct Action", "struct Packet"});
    expect_in_order(output, {"enum class Kind", "struct Action"});
}

TEST(Lowering, EncodedFieldDoesNotRequireTheStandaloneScalarDefinition) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(integer-scalar Index :bit-width 5)
(packed-record Handle (member index Index))
(export-cpp (header "Handle.h" Handle Index))
)"))};

    expect_in_order(files.front().content, {"struct Handle", "struct Index"});
}

TEST(Lowering, OrdersByValueMembersIndependentlyOfPointerRequestOrder) {
    for (auto order : {"A B", "B A"}) {
        SCOPED_TRACE(order);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
(record A (member next (type-ref B :form pointer)) (member prev (type-ref B :form pointer)))
(record B (member value A))
(export-cpp (header "Records.h" {}))
)",
                                                   order))};

        auto const files{render_ok(ctx, analyzed)};
        auto const& output{files.front().content};
        expect_in_order(output, {"struct B;", "struct A {", "B* next;", "struct B {", "A value;"});
        EXPECT_EQ(output.find("struct B;"), output.rfind("struct B;"));
    }
}

TEST(Lowering, ReportsQualifiedRecordTableCyclesWithinAndAcrossHeaders) {
    for (auto headers :
         {R"((header "All.h" (namespace data Item Rows)))",
          R"((header "Item.h" (namespace data Item)) (header "Rows.h" (namespace data Rows)))"}) {
        SCOPED_TRACE(headers);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
(record Item (member rows Rows))
(table Rows (column items Item))
(export-cpp {})
)",
                                                   headers))};

        auto const output{lower_graph(ctx, analyzed)};
        ASSERT_FALSE(output);
        EXPECT_EQ(ctx.diagnostics.kind(output.error()),
                  DiagnosticKind::cpp_complete_definition_dependency_cycle);
        EXPECT_TRUE(ctx.diagnostics.message(output.error())
                        .contains("data::Item -> data::Rows -> data::Item"));
    }
}

TEST(Lowering, OrdersNestedSchemasAndEquivalentValuesAndIncludesTheChildHeader) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(record Point (member x Real))
(table Points :equivalent-type Point (column xs Real))
(table Groups (column points Points))
(table Layers (column groups Groups))
(export-cpp
  (header "Layers.h" Layers)
  (header "include/data/Groups.h" (namespace data Groups Points Point)))
)"))};

    ASSERT_EQ(files.size(), 2U);
    EXPECT_TRUE(files[0].content.contains("#include \"data/Groups.h\""));
    EXPECT_TRUE(files[0].content.contains("data::groups::Schema"));
    expect_in_order(files[1].content,
                    {"struct Point {", "namespace points {", "namespace groups {"});
}

TEST(Lowering, RequiresAnOwnerForNestedSchemas) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(table Points (column xs Real))
(table Groups (column points Points))
(export-cpp (header "Groups.h" Groups))
)")};

    auto const output{check_export(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()), DiagnosticKind::missing_cpp_owner);
}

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
