#include "compiler_test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/compiler_storage.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/source_error.h>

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

TEST(RecordLowering, GeneratesUniqueConstructorsAndPreservesSpecialForms) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
      (schema constructors :header "constructors.scm" :s7-constructors true
        (record First (projections (cpp) (s7 :tag "shared")))
        (record Second (projections (cpp) (s7 :tag "second")))
        (record Special (projections (cpp) (s7 :tag "special" :constructor false)))))")};
    auto const output{scheme_constructors(schema::resolve_type_graph(manifest))};
    EXPECT_TRUE(output.contains("(export second shared)"));
    EXPECT_TRUE(output.contains("(define shared (ioj-constructor :shared"));
    EXPECT_TRUE(output.contains("(define second (ioj-constructor :second"));
    EXPECT_TRUE(output.contains("(ioj-constructor :special"));
    EXPECT_FALSE(output.contains("(define special "));
}

TEST(RecordLowering, EnumArrayUsesResolvedSerializedNamesInBothProjections) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
      (schema inputs :header "Inputs.h" :namespace ioj
        (enum-array Bindings :index @Mapping :value int
          (projections (s7 :tag "bindings" :writer true) (cpp)))
        (enum Mapping std::uint8_t :enum-array true :ordering (general)
          (value Boost :serialized-name "Flight.Boost")
          (value Pause :serialized-name "General.Pause" :groups (general))
          (projections (cpp)))))")};
    auto const graph{schema::resolve_type_graph(manifest)};
    auto const constructors{scheme_constructors(graph)};
    EXPECT_TRUE(constructors.contains(
        "(define bindings (ioj-constructor :bindings #(:General.Pause :Flight.Boost) #f))"));

    auto const files{render_modules(ctx.ir, lower_modules(ctx.ir, manifest, graph))};
    ASSERT_EQ(files.size(), 1u);
    expect_contains_all(files.front().content,
                        {"using Bindings = EnumArray<int, Mapping>",
                         "RecordSchema<Bindings>",
                         "EnumArrayProjection<Mapping>",
                         R"("General.Pause", "Flight.Boost")",
                         "writable"});
}

TEST(RecordLowering, RejectsUnknownAndDuplicateEnumAccessorKeys) {
    for (auto const key : {"@Key Missing", "@Missing First", "@Key First", "@Key Alias"}) {
        CompilerTestContext ctx;
        EXPECT_THROW(
            {
                auto manifest{parse_test_manifest(ctx,
                                                  std::format(R"(
            (schema fields :header "Fields.h"
              (enum Key std::int8_t :ordering manual
                (value First :value -3) (value Alias :value -3) (projections (cpp)))
              (record Flags
                (member a bool :enum-accessor (@Key First))
                (member b bool :enum-accessor ({}))
                (projections (cpp)))))",
                                                              key))};
                static_cast<void>(render_test_manifest(ctx, manifest));
            },
            std::invalid_argument)
            << key;
    }
}

class InvalidConstructorTags : public testing::TestWithParam<char const*> {};

TEST_P(InvalidConstructorTags, RejectsUnsafeAndConflictingConstructorTags) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(
        ctx,
        std::format("(schema constructors :header constructors.scm :s7-constructors true {})",
                    GetParam()))};
    EXPECT_THROW(static_cast<void>(scheme_constructors(schema::resolve_type_graph(manifest))),
                 std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(RecordLowering,
                         InvalidConstructorTags,
                         testing::Values(R"((record Bad (projections (cpp) (s7 :tag "a) (bad"))))",
                                         R"((record First (projections (cpp) (s7 :tag "shared")))
           (record Second (projections (cpp) (s7 :tag "shared" :constructor false))))",
                                         R"((record First (projections (cpp) (s7 :tag "expr")))
           (record Second (projections (cpp) (s7 :tag "copy-with"))))"));

TEST(RecordLowering, GeneratesSemanticMembersAndFixedArrays) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(
        ctx,
        R"(
        (schema records :header "Records.h" :namespace project
            (record Position (member x float) (member y float)
    (projections (cpp)))
            (record Sample :export-specifier PROJECT_API
                (member position Position) (member values @value :count 3)
    (projections (cpp)))))",
        {{"value",
          ctx.storage.cpp_types.add(
              "Value", {ctx.storage.cpp_types.dependency("Value", "Project/Value.h")})}})};

    auto const files{render_test_manifest(ctx, manifest)};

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
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(
        ctx, std::format(R"((schema records :header "Records.h" {}))", GetParam()))};
    EXPECT_THROW(static_cast<void>(lower_test_manifest(ctx, manifest)), std::invalid_argument);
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
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
      (schema records :header "Records.h"
        (record Flags :layout packed (member active bool :bits 1) (projections (cpp)))
        (record Config
          (member flags @Flags :inline-members true :default #cpp{}cpp#)
          (member count int :default 5)
          (member limit int :default 10)
          (constructor limit active)
          (projections (cpp) (s7 :tag "config")))))")};
    auto const output{scheme_constructors(schema::resolve_type_graph(manifest))};
    EXPECT_TRUE(output.contains("#(:active :count :limit) #f (vector #f (lambda () 5) #f)"));
}

TEST(RecordLowering, GeneratesSettingsMemberNames) {
    CompilerTestContext ctx;
    auto const manifest{parse_test_manifest(ctx, R"(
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
    auto const output{render_test_manifest(ctx, manifest).front().content};
    expect_contains_all(output, {"member_names", "\"max_speed\"", "\"asset\""});
}

TEST(RecordLowering, ReaderOptionsKeepDecodingInSeparateHeader) {
    auto const render{[](std::string_view const options) {
        CompilerTestContext ctx;
        auto const manifest{parse_test_manifest(
            ctx,
            std::format(R"((schema records :header "Records.h" :namespace example
                (record Config (member max_speed float :default 2.)
                    (projections (cpp) {}))))",
                        options))};
        auto const output{render_test_manifest(ctx, manifest)};
        return output;
    }};
    auto const ordinary{render("")};
    auto const reader{render("(s7 :tag config)")};
    auto const positional{render("(s7 :tag config :positional true)")};
    auto const writer{
        render(R"((s7 :tag config :writer true :writer-includes ("CustomWriter.h")))")};
    ASSERT_EQ(ordinary.size(), 1u);
    ASSERT_EQ(reader.size(), 2u);
    ASSERT_EQ(writer.size(), 3u);
    EXPECT_FALSE(ordinary.front().content.contains("RecordSchema"));
    expect_contains_all(reader.front().content, {"RecordSchema", "\"max-speed\""});
    EXPECT_TRUE(positional.front().content.contains("positional"));
    EXPECT_FALSE(reader.front().content.contains("s7/record_reader.h"));
    EXPECT_FALSE(reader.front().content.contains("writable"));
    EXPECT_TRUE(writer.front().content.contains("writable"));
    expect_contains_all(writer.back().content, {"ioj/s7/writer.h", "CustomWriter.h"});
    EXPECT_FALSE(writer.back().content.contains("struct TypeWriter"));
}

class InvalidRecordReader : public testing::TestWithParam<char const*> {};

TEST_P(InvalidRecordReader, RejectsInvalidProjectionsFieldsAndBounds) {
    CompilerTestContext ctx;
    EXPECT_THROW(
        {
            auto const manifest{parse_test_manifest(
                ctx, std::format(R"((schema records :header "Records.h" {}))", GetParam()))};
            static_cast<void>(lower_test_manifest(ctx, manifest));
        },
        std::exception);
}

INSTANTIATE_TEST_SUITE_P(
    RecordLowering,
    InvalidRecordReader,
    testing::Values("(record Config (projections (cpp) (s7)))",
                    "(record Config (projections (s7 :tag a) (cpp) (s7 :tag b)))",
                    "(enum Key std::uint8_t (value A) (projections (cpp) (s7 :tag key)))",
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
    CompilerTestContext ctx;
    auto record = [&](std::string_view members) {
        return parse_test_manifest(
            ctx,
            R"((schema records :header "Records.h" (record Record (projections (cpp)) )" +
                std::string{members} + "))");
    };
    EXPECT_NO_THROW(static_cast<void>(lower_test_manifest(ctx, record("(member value float)"))));
    auto const files{render_test_manifest(ctx, record(""))};
    ASSERT_EQ(files.size(), 1U);
    EXPECT_TRUE(files.front().content.contains("struct Record"));
}

TEST(RecordLowering, EmitsByValueDependenciesBeforeTheirUsers) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
        (schema records :header "Records.h"
            (record Sample (member position Position)
    (projections (cpp)))
            (record Position (member x float)
    (projections (cpp)))))")};

    auto const files{render_test_manifest(ctx, manifest)};
    auto const& output{files.front().content};
    EXPECT_LT(output.find("struct Position"), output.find("struct Sample"));
}

TEST(RecordLowering, ForwardDeclaresMutuallyReferringPointerRecords) {
    CompilerTestContext ctx;
    auto manifest{parse_test_manifest(ctx, R"(
        (schema records :header "Records.h"
            (record First (member next (type-ref Second :suffix "*"))
    (projections (cpp)))
            (record Second (member next (type-ref First :suffix "*"))
    (projections (cpp)))))")};
    auto const files{render_test_manifest(ctx, manifest)};
    auto const& output{files.front().content};
    expect_contains_all(output,
                        {"struct First;", "struct Second;", "Second* next;", "First* next;"});
}

TEST(RecordLowering, SoaPointerCyclesRetainSemanticEdgesInEitherSourceOrder) {
    CompilerTestContext ctx;
    std::array<std::string_view, 2> declarations{
        R"((struct A
            (member others array (type-ref B :suffix "*"))))",
        R"((struct B
            (member others array (type-ref A :suffix "*"))))"};
    for (int order{}; order < 2; ++order) {
        auto manifest{parse_test_manifest(
            ctx,
            R"((schema pointers :header "Pointers.h" :namespace example::inner )" +
                std::string{declarations[0]} + std::string{declarations[1]} + ")")};
        auto const graph{schema::resolve_type_graph(manifest)};
        auto const a{*find_test_type(graph, "pointers", "A")};
        auto const b{*find_test_type(graph, "pointers", "B")};
        expect_dependency_edge(graph, a, b);
        expect_dependency_edge(graph, b, a);
        auto const files{render_test_manifest(ctx, manifest)};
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
    CompilerTestContext ctx;
    std::string source{
        R"((schema kinds :header "Kinds.h" :source "Kinds.cpp" :header-include "Kinds.h"
        (record Uses (projections (cpp)) )"};
    for (auto const name :
         {"Record", "Packed", "Table", "Facade", "Values", "Alias", "Tag", "External"}) {
        source += "(member p" + std::string{name} + " (type-ref " + name + R"( :suffix "*")))";
    }
    source += R"((member facade_reference (type-ref Facade :suffix "&")))
        (struct LayoutOnly :layout-only true (member values array float))
        (record Record
    (projections (cpp)))
        (enum Tag std::uint8_t (value Value)
    (projections (cpp)))
        (record Packed :layout packed :bits 8 (member value std::uint8_t :bits 8)
    (projections (cpp :storage std::uint8_t)))
        (facade Facade External target (method reset void))
        (struct Values (member xs array float) (member ys array float))
        (integer-scalar Alias :signed false :minimum 0 :maximum 255 :bit-width 8
    (projections (cpp :storage std::uint8_t)))))";
    auto manifest{parse_test_manifest(ctx, source)};
    auto const files{render_test_manifest(ctx, manifest)};
    auto const& output{files.front().content};
    for (auto const name : {"Record", "Packed", "Values"}) {
        EXPECT_NE(output.find(std::string{"struct "} + name + ";"), std::string::npos) << name;
    }
    expect_contains_all(output, {"class Facade;"});
    EXPECT_FALSE(output.contains("struct Facade;"));
    for (auto const name : {"Tag", "External", "LayoutOnly"}) {
        EXPECT_EQ(output.find(std::string{"struct "} + name + ";"), std::string::npos) << name;
    }
    EXPECT_TRUE(output.contains("struct Alias;"));
}

} // namespace
} // namespace lispb::cpp
