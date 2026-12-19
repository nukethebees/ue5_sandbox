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
(enum mode (value idle) (value active))
(packed-record details (member mode mode))
(packed-record payload (member count u8))
(tagged-union action (tag kind) (case move payload) (case stop))
(packed-record packet (member details details) (member action action))
(export-cpp (header "Packet.h" packet action payload mode))
)"))};

    auto const& output{files.front().content};
    expect_in_order(output, {"enum class Mode", "struct Packet", "details_mode()"});
    expect_in_order(output, {"struct Payload", "struct Action", "struct Packet"});
    expect_in_order(output, {"enum class Kind", "struct Action"});
}

TEST(Lowering, EncodedFieldDoesNotRequireTheStandaloneScalarDefinition) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(integer-scalar index :bit-width 5)
(packed-record handle (member index index))
(export-cpp (header "Handle.h" handle index))
)"))};

    expect_in_order(files.front().content, {"struct Handle", "struct Index"});
}

TEST(Lowering, OrdersByValueMembersIndependentlyOfPointerRequestOrder) {
    for (auto order : {"a b", "b a"}) {
        SCOPED_TRACE(order);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
(record a (member next (type-ref b :form pointer)) (member prev (type-ref b :form pointer)))
(record b (member value a))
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
         {R"((header "All.h" (namespace data item rows)))",
          R"((header "Item.h" (namespace data item)) (header "Rows.h" (namespace data rows)))"}) {
        SCOPED_TRACE(headers);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
(record item (member rows rows))
(table rows (column items item))
(export-cpp {})
)",
                                                   headers))};

        auto const output{lower_graph(ctx, analyzed)};
        ASSERT_FALSE(output);
        EXPECT_EQ(ctx.diagnostics.kind(output.error()),
                  DiagnosticKind::CppCompleteDefinitionDependencyCycle);
        EXPECT_TRUE(ctx.diagnostics.message(output.error())
                        .contains("data::Item -> data::Rows -> data::Item"));
    }
}

TEST(Lowering, OrdersNestedSchemasAndEquivalentValuesAndIncludesTheChildHeader) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(record point (member x real))
(table points :equivalent-type point (column xs real))
(table groups (column points points))
(table layers (column groups groups))
(export-cpp
  (header "Layers.h" layers)
  (header "include/data/Groups.h" (namespace data groups points point)))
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
(table points (column xs real))
(table groups (column points points))
(export-cpp (header "Groups.h" groups))
)")};

    auto const output{check_export(ctx, analyzed)};
    ASSERT_FALSE(output);
    EXPECT_EQ(ctx.diagnostics.kind(output.error()), DiagnosticKind::MissingCppOwner);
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
(enum state :enum-array true :helpers ({})
              (value idle :value 0 :serialized-name "idle"))

(export-cpp (header selected.h state))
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
(enum state :helpers (to-string {})
              (value ready))

(export-cpp (header states.h (namespace example state)))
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
(enum state :helpers (formatter)
          (value ready))

(export-cpp (header states.h state))
)")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.message(analyzed.error()),
              "Enum 'state' formatter requires the to-string helper");
}

} // namespace
} // namespace lispb::cpp
