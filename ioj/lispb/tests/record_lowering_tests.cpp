#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
namespace {

TEST(RecordLowering, ResolvesSchemeArrayKeysBeforeEmission) {
    for (auto name : {"not valid", "Second"}) {
        TestContext ctx;
        auto const manifest{parse_ok(ctx,
                                     std::format(R"((schema inputs :header "Inputs.h"
 (enum-array Bindings :index @Mapping :value int (projections (s7 :tag "bindings") (cpp)))
 (enum Mapping :enum-array true (value First :serialized-name "{}") (value Second) (projections (cpp)))))",
                                                 name))};
        auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest)};
        ASSERT_FALSE(graph);
        EXPECT_EQ(ctx.diagnostics.kind(graph.error()),
                  std::string_view{name} == "Second" ? DiagnosticKind::duplicate_s7_field_name
                                                     : DiagnosticKind::invalid_s7_field_name);
    }
}

TEST(RecordLowering, KeepsAuthoredGroupOrderForPackedAndInlineFields) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx, R"(
 (schema records :header "Records.h"
  (packed-record Flags (member ready bool) (member active bool)
   (group State active ready) (projections (cpp)))
  (record Config (member flags @Flags :inline-members true) (member count int)
   (group Values count ready active) (projections (cpp)))))")};
    auto const files{render_ok(ctx, manifest)};
    auto const& header{files.front().content};
    auto const state{header.find("struct State")};
    auto const values{header.find("struct Values")};
    ASSERT_NE(state, std::string::npos);
    ASSERT_NE(values, std::string::npos);
    EXPECT_LT(header.find(" active;", state), header.find(" ready;", state));
    EXPECT_LT(header.find(" count;", values), header.find(" ready;", values));
    EXPECT_LT(header.find(" ready;", values), header.find(" active;", values));
    EXPECT_NE(header.find(" active;", values), std::string::npos);
}

TEST(RecordLowering, GeneratesUniqueConstructorsAndPreservesSpecialForms) {
    TestContext ctx;
    auto manifest{parse_ok(ctx, R"(
      (schema constructors :header "constructors.scm" :s7-constructors true
        (record First (projections (cpp) (s7 :tag "shared")))
        (record Second (projections (cpp) (s7 :tag "second")))
        (record Special (projections (cpp) (s7 :tag "special" :constructor false)))))")};
    auto const output{scheme_constructors(ctx.diagnostics, resolve_ok(ctx, manifest)).value()};
    EXPECT_TRUE(output.contains("(export second shared)"));
    EXPECT_TRUE(output.contains("(define shared (ioj-constructor :shared"));
    EXPECT_TRUE(output.contains("(define second (ioj-constructor :second"));
    EXPECT_TRUE(output.contains("(ioj-constructor :special"));
    EXPECT_FALSE(output.contains("(define special "));
}

TEST(RecordLowering, EnumArrayUsesResolvedSerializedNamesInBothProjections) {
    TestContext ctx;
    auto manifest{parse_ok(ctx, R"(
      (schema inputs :header "Inputs.h" :namespace ioj
        (enum-array Bindings :index @Mapping :value int
          (projections (s7 :tag "bindings") (cpp)))
        (enum Mapping :enum-array true
          (value Pause :serialized-name "General.Pause" :groups (general))
          (value Boost :serialized-name "Flight.Boost")
          (projections (cpp)))))")};
    auto const graph{resolve_ok(ctx, manifest)};
    auto const constructors{scheme_constructors(ctx.diagnostics, graph).value()};
    EXPECT_TRUE(constructors.contains(
        "(define bindings (ioj-constructor :bindings #(:General.Pause :Flight.Boost) #f))"));

    auto const files{render_ok(ctx, manifest, graph)};
    ASSERT_EQ(files.size(), 1u);
    expect_contains_all(files.front().content,
                        {"using Bindings = EnumArray<int, Mapping>",
                         "RecordSchema<Bindings>",
                         "EnumArrayProjection<Mapping>",
                         R"("General.Pause", "Flight.Boost")"});
}

TEST(RecordLowering, PackedAccessorIncludesItsExternalEnumHeader) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx, R"(
(schema keys :header "Keys.h"
(enum Key (value First) (projections (cpp))))
(schema fields :header "Fields.h"
(packed-record Flags (member ready bool :enum-accessor (@keys/Key First)) (projections (cpp))))
)")};
    auto const files{render_ok(ctx, manifest)};
    auto const header{std::ranges::find_if(
        files, [](auto const& file) { return file.path.filename() == "Fields.h"; })};
    ASSERT_NE(header, files.end());
    EXPECT_TRUE(header->content.contains("#include \"Keys.h\""));
}

TEST(RecordLowering, PackedAccessorRequiresAnEnumWithACppOwner) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx, R"(
(schema fields :header "Fields.h"
(enum Key (value First))
(packed-record Flags (member ready bool :enum-accessor (@Key First)) (projections (cpp))))
)")};
    auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest)};
    ASSERT_FALSE(graph);
    EXPECT_EQ(ctx.diagnostics.kind(graph.error()), DiagnosticKind::missing_cpp_owner);
}

TEST(RecordLowering, RejectsUnknownAndDuplicateEnumAccessorKeys) {
    for (auto const key : {"@Key Missing", "@Missing First", "@Key First", "@Key Alias"}) {
        TestContext ctx;
        auto manifest{parse_test_manifest(ctx,
                                          std::format(R"(
            (schema fields :header "Fields.h"
              (enum Key
                (value First :value -3) (value Alias :value -3) (projections (cpp)))
              (record Flags
                (member a bool :enum-accessor (@Key First))
                (member b bool :enum-accessor ({}))
                (projections (cpp)))))",
                                                      key))};
        EXPECT_FALSE(manifest && render_test_manifest(ctx, *manifest)) << key;
    }
}

class InvalidConstructorTags : public testing::TestWithParam<char const*> {};

TEST_P(InvalidConstructorTags, RejectsUnsafeAndConflictingConstructorTags) {
    TestContext ctx;
    auto manifest{parse_ok(
        ctx,
        std::format("(schema constructors :header constructors.scm :s7-constructors true {})",
                    GetParam()))};
    EXPECT_FALSE(scheme_constructors(ctx.diagnostics, resolve_ok(ctx, manifest)));
}

INSTANTIATE_TEST_SUITE_P(RecordLowering,
                         InvalidConstructorTags,
                         testing::Values(R"((record Bad (projections (cpp) (s7 :tag "a) (bad"))))",
                                         R"((record First (projections (cpp) (s7 :tag "shared")))
           (record Second (projections (cpp) (s7 :tag "shared" :constructor false))))",
                                         R"((record First (projections (cpp) (s7 :tag "expr")))
           (record Second (projections (cpp) (s7 :tag "copy-with"))))"));

TEST(RecordLowering, GeneratesSemanticMembersAndFixedArrays) {
    TestContext ctx;
    auto manifest{parse_ok(
        ctx,
        R"(
        (schema records :header "Records.h" :namespace project
            (record Position (member x float) (member y float)
    (projections (cpp)))
            (record Sample :export-specifier PROJECT_API
                (member position Position) (member values @value :count 3)
    (projections (cpp)))))",
        {{"value",
          ctx.cpp_types.intern("Value", {ctx.cpp_types.dependency("Value", "Project/Value.h")})}})};

    auto const files{render_ok(ctx, manifest)};

    ASSERT_EQ(files.size(), 1U);
    auto const& output{files.front().content};
    expect_contains_all(output,
                        {"#include <array>",
                         "#include \"Project/Value.h\"",
                         "namespace project",
                         "struct Position",
                         "float x;",
                         "struct PROJECT_API Sample",
                         "Position position;",
                         "std::array<Value, 3> values;"});
}

class InvalidRecordDeclaration : public testing::TestWithParam<char const*> {};

TEST_P(InvalidRecordDeclaration, RejectsDeclaration) {
    TestContext ctx;
    auto manifest{parse_test_manifest(
        ctx, std::format(R"((schema records :header "Records.h" {}))", GetParam()))};
    if (!manifest) {
        EXPECT_EQ(ctx.diagnostics.kind(manifest.error()),
                  DiagnosticKind::count_must_be_greater_than_zero);
        return;
    }
    EXPECT_FALSE(lower_test_manifest(ctx, *manifest));
}

INSTANTIATE_TEST_SUITE_P(
    SettingsBindingsAndConstrainedNames,
    InvalidRecordDeclaration,
    testing::Values(R"((record Config :constraint-policy example::policy
    (projections (cpp))) (record ConfigValue
    (projections (cpp))))",
                    R"((record Config :generate-member-names true (member member_names int)
    (projections (cpp))))",
                    R"((record member_names :generate-member-names true
    (projections (cpp))))"));

INSTANTIATE_TEST_SUITE_P(
    DuplicateAndZeroCountMembers,
    InvalidRecordDeclaration,
    testing::Values("(record Record (member value float) (member value float))",
                    "(record Record (member values float :count 0))"));

TEST(RecordLowering, ConstructorSelectsFlattenedFieldsWithoutReorderingSlots) {
    TestContext ctx;
    auto manifest{parse_ok(ctx, R"(
      (schema records :header "Records.h"
        (packed-record Flags (member Is-Active bool) (projections (cpp)))
        (record Config
          (member flags @Flags :inline-members true :default #cpp{}cpp#)
          (member count int :default 5)
          (member limit int :default 10)
          (constructor limit Is_Active)
          (projections (cpp) (s7 :tag "config")))))")};
    auto const output{scheme_constructors(ctx.diagnostics, resolve_ok(ctx, manifest)).value()};
    EXPECT_TRUE(output.contains("#(:Is-Active :count :limit) #f (vector #f (lambda () 5) #f)"));
}

TEST(RecordLowering, GeneratesSettingsMemberNames) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx, R"(
        (schema records :header "Records.h"
          (record Config :generate-member-names true
            (member max_speed float :default 2.)
            (member asset float (s7 :exclude true))
    (projections (cpp) (s7 :tag "config")))
          (record Range :constraint-policy example::policy
            (member minimum int :default 0 )
            (member maximum int :default 1)
            (constructor all)
            (projections (cpp) (s7 :tag "range")))
))")};
    auto const output{render_ok(ctx, manifest).front().content};
    expect_contains_all(output, {"member_names", "\"max_speed\"", "\"asset\""});
}

TEST(RecordLowering, RecordSchemaMetadataDoesNotRequireReaderDependencies) {
    auto const render{[](std::string_view const options) {
        TestContext ctx;
        auto const manifest{
            parse_ok(ctx,
                     std::format(R"((schema records :header "Records.h" :namespace example
                (record Config (member max_speed float :default 2.)
                    (projections (cpp) {}))))",
                                 options))};
        auto const output{render_ok(ctx, manifest)};
        return output;
    }};
    auto const ordinary{render("")};
    auto const reader{render("(s7 :tag config)")};
    auto const positional{render("(s7 :tag config :positional true)")};
    ASSERT_EQ(ordinary.size(), 1u);
    EXPECT_FALSE(ordinary.front().content.contains("RecordSchema"));
    expect_contains_all(reader.front().content, {"RecordSchema", "\"max-speed\""});
    EXPECT_TRUE(positional.front().content.contains("positional"));
    EXPECT_FALSE(reader.front().content.contains("s7/record_reader.h"));
}

class InvalidRecordReader : public testing::TestWithParam<char const*> {};

TEST_P(InvalidRecordReader, RejectsInvalidProjectionsFieldsAndBounds) {
    TestContext ctx;
    auto const manifest{parse_test_manifest(
        ctx, std::format(R"((schema records :header "Records.h" {}))", GetParam()))};
    EXPECT_FALSE(manifest && lower_test_manifest(ctx, *manifest));
}

INSTANTIATE_TEST_SUITE_P(
    RecordLowering,
    InvalidRecordReader,
    testing::Values("(record Config (member Max-Speed int) (member Max_Speed int) (projections "
                    "(cpp) (s7 :tag config)))",
                    "(record Config (projections (cpp) (s7)))",
                    "(record Config (projections (s7 :tag a) (cpp) (s7 :tag b)))",
                    "(enum Key (value A) (projections (cpp) (s7 :tag key)))",
                    "(record Config :generate-s7-reader true :s7-tag legacy (projections (cpp)))",
                    "(record Config (constructor) (projections (cpp)))",
                    "(record Config (member x int (s7 :exclude true)) (projections (cpp)))",
                    "(record Config (constructor) (constructor) (projections (s7 :tag a)))",
                    "(record Config (member x int) (constructor x x) (projections (s7 :tag a)))",
                    "(record Config (constructor missing) (projections (cpp) (s7 :tag a)))",
                    R"((record Config (member x int (s7 :exclude true)) (constructor x)
                         (projections (cpp) (s7 :tag a))))",
                    R"((record Config (member x int :default #cpp{}cpp#) (constructor)
                         (projections (cpp) (s7 :tag a))))",
                    R"((record Config (member x int :default 'default)
                         (projections (cpp) (s7 :tag a))))",
                    R"((record Config (member x int :default 1) (constructor)
                         (projections (cpp) (s7 :tag a :positional true))))",
                    R"((record Config (member value int :minimum 4 :maximum 2)
            (projections (cpp) (s7 :tag config))))",
                    R"((record Config (member value int :minimum "1;bad")
            (projections (cpp) (s7 :tag config))))",
                    R"((record Config (member value int :minimum -9223372036854775809)
            (projections (cpp) (s7 :tag config))))"));

TEST(RecordLowering, AllowsEmptyAndNonemptyRecords) {
    TestContext ctx;
    auto record = [&](std::string_view members) {
        return parse_ok(
            ctx,
            R"((schema records :header "Records.h" (record Record (projections (cpp)) )" +
                std::string{members} + "))");
    };
    EXPECT_TRUE(lower_test_manifest(ctx, record("(member value float)")));
    auto const files{render_ok(ctx, record(""))};
    ASSERT_EQ(files.size(), 1U);
    EXPECT_TRUE(files.front().content.contains("struct Record"));
}

TEST(RecordLowering, EmitsByValueDependenciesBeforeTheirUsers) {
    TestContext ctx;
    auto manifest{parse_ok(ctx, R"(
        (schema records :header "Records.h"
            (record Sample (member position Position)
    (projections (cpp)))
            (record Position (member x float)
    (projections (cpp)))))")};

    auto const files{render_ok(ctx, manifest)};
    auto const& output{files.front().content};
    EXPECT_LT(output.find("struct Position"), output.find("struct Sample"));
}

TEST(RecordLowering, ForwardDeclaresMutuallyReferringPointerRecords) {
    TestContext ctx;
    auto manifest{parse_ok(ctx, R"(
        (schema records :header "Records.h"
            (record First (member next (type-ref Second :suffix "*"))
    (projections (cpp)))
            (record Second (member next (type-ref First :suffix "*"))
    (projections (cpp)))))")};
    auto const files{render_ok(ctx, manifest)};
    auto const& output{files.front().content};
    expect_contains_all(output,
                        {"struct First;", "struct Second;", "Second* next;", "First* next;"});
}

TEST(RecordLowering, SoaPointerCyclesRetainSemanticEdgesInEitherSourceOrder) {
    TestContext ctx;
    std::array<std::string_view, 2> declarations{
        R"((table A
            (column others (type-ref B :suffix "*"))))",
        R"((table B
            (column others (type-ref A :suffix "*"))))"};
    for (int order{}; order < 2; ++order) {
        auto manifest{
            parse_ok(ctx,
                     R"((schema pointers :header "Pointers.h" :namespace example::inner )" +
                         std::string{declarations[0]} + std::string{declarations[1]} + ")")};
        auto const graph{resolve_ok(ctx, manifest)};
        auto const a{*find_test_type(graph, "pointers", "A")};
        auto const b{*find_test_type(graph, "pointers", "B")};
        expect_dependency_edge(graph, a, b);
        expect_dependency_edge(graph, b, a);
        auto const files{render_ok(ctx, manifest, graph)};
        auto const& output{files.front().content};
        EXPECT_LT(output.find("namespace example::inner"), output.find("struct A;"));
        auto const view_definition{output.find("using Pointers =")};
        ASSERT_NE(view_definition, std::string::npos);
        EXPECT_LT(output.find("struct A;"), view_definition);
        EXPECT_LT(output.find("struct B;"), view_definition);
        EXPECT_EQ(output.find("struct A;", output.find("struct A;") + 1), std::string::npos);
        std::ranges::reverse(declarations);
    }
}

TEST(RecordLowering, ForwardDeclarationsMatchGeneratedRecordKindsAndExcludeAliasesAndExternals) {
    TestContext ctx;
    std::string source{
        R"((schema kinds :header "Kinds.h" :source "Kinds.cpp"
        (record Uses (projections (cpp)) )"};
    for (auto const name :
         {"Record", "Packed", "Table", "Facade", "Values", "Alias", "Tag", "External"}) {
        source += "(member p" + std::string{name} + " (type-ref " + name + R"( :suffix "*")))";
    }
    source += R"((member facade_reference (type-ref Facade :suffix "&")))
        (record Record
    (projections (cpp)))
        (enum Tag (value Value)
    (projections (cpp)))
        (packed-record Packed :bits 8 (member value std::uint8_t)
    (projections (cpp)))
        (facade Facade External target (method reset void))
        (table Values (column xs float) (column ys float))
        (integer-scalar Alias :signed false :minimum 0 :maximum 255 :bit-width 8
    (projections (cpp)))))";
    auto manifest{parse_ok(ctx, source)};
    auto const files{render_ok(ctx, manifest)};
    auto const& output{files.front().content};
    for (auto const name : {"Record", "Packed", "Values"}) {
        EXPECT_NE(output.find(std::string{"struct "} + name + ";"), std::string::npos) << name;
    }
    expect_contains_all(output, {"class Facade;"});
    EXPECT_FALSE(output.contains("struct Facade;"));
    for (auto const name : {"Tag", "External"}) {
        EXPECT_EQ(output.find(std::string{"struct "} + name + ";"), std::string::npos) << name;
    }
    EXPECT_TRUE(output.contains("struct Alias;"));
}

} // namespace
} // namespace lispb::cpp
