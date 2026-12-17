#include "schema_sources.h"
#include "temporary_project.h"
#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"
#include <ioj/expected.h>

#include <lispb/compilation.h>
#include <lispb/cpp/indices.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/output_groups.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_control_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/declarations/type_reference_role.h>
#include <lispb/schema/declarations/type_reference_traversal.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/resolved_children.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_graph.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;
namespace {

struct ParameterDefaultCase {
    char const* parameter_type;
    char const* default_value;
};

class TemporaryManifest {
  public:
    void write_root(std::string source) { source_ = std::move(source); }
    auto load() const -> ErrorOr<Manifest> { return parse_test_manifest(ctx, source_); }
    auto load_ok(std::source_location location = std::source_location::current()) const
        -> Manifest {
        return require_success(ctx.diagnostics, load(), location);
    }
    auto graph() const -> ErrorOr<TypeGraph> {
        auto manifest{load()};
        if (!manifest) {
            return ioj::err<ErrorOr<TypeGraph>>(manifest.error());
        }
        return resolve_test_graph(ctx, *manifest);
    }
    auto store() const -> Declarations& { return ctx.declarations; }

    auto text(lispb::StringId id) const -> std::string_view { return ctx.strings.view(id); }
    template <typename Id>
    auto text(std::optional<Id> id) const -> std::optional<std::string_view> {
        return id.transform([&](auto value) { return text(value); });
    }
    mutable TestContext ctx;
  private:
    std::string source_;
};

class SourceLoaderTest : public testing::Test {
  protected:
    TemporaryManifest files_;
};

auto schema_at(Manifest const& manifest,
               std::size_t const module_index,
               std::size_t const declaration_index = 0) -> DeclarationHandle {
    auto const& store{manifest.declarations};
    auto const module{manifest.modules.at(module_index)};
    return store.items(store.output_groups.declarations[module])[declaration_index];
}

TEST_F(SourceLoaderTest, ResolvesScalarAndMappedDefaultsForCppAndS7) {
    files_.write_root(R"(
(external-type point (s7 :default #s7{#(0 0)}s7#)) (export-cpp (map point "Point" :header "Point.h")) (record Config
          (member id @NativeInt)
          (member max_count @NativeInt :default (+ 2 3))
          (member position @point :default 'default)
          (member native @NativeInt :default #cpp{}cpp#)
          (projections (s7 :tag "config")))

(export-cpp (header "Records.h" Config))
)");
    auto manifest{files_.load_ok()};
    auto const graph{resolve_ok(files_.ctx, manifest)};
    auto const constructors{
        require_success(files_.ctx.diagnostics,
                        scheme_constructors(files_.ctx.diagnostics, manifest.declarations, graph))};
    expect_contains_all(
        constructors,
        {"#(:id :max-count :position :native)", "(vector #f (lambda () 5) (lambda () #(0 0)) #f)"});
    auto const files{render_ok(files_.ctx, manifest, graph)};
    expect_contains_all(files.front().content,
                        {"int id;", "int max_count{5};", "Point position{};", "int native{};"});
}

TEST_F(SourceLoaderTest, RecordValueSemanticsSurviveParsingAndLowering) {
    auto& store{files_.store()};
    auto& record_members{store.child_occurrences};
    auto& records{store.records};
    files_.write_root(R"(
(record Value :comparison three-way
        (member absent @NativeInt)
        (member zero @NativeInt :default #cpp{}cpp#)
        (member explicit_value @NativeInt :default 7)
        (member speed @Real :default (+ 2f32 3f32))
        (function read @NativeInt :const true :noexcept true :constexpr true :nodiscard true
          :body ("return explicit_value;"))
        (function validate bool :const true :noexcept true))

(export-cpp (header "Records.h" Value))
)");
    auto manifest{files_.load_ok()};
    auto const& schema{schema_at(manifest, 0)};
    auto const members{store.items(records.members[schema])};
    EXPECT_EQ(record_members.initializer[members[0]].kind, InitializerKind::absent);
    EXPECT_EQ(files_.text(store.initializers.texts[record_members.initializer[members[1]].index]),
              "");
    EXPECT_EQ(files_.store().initializers.integers[record_members.initializer[members[2]].index],
              lispb::SignedMagnitude{7});
    EXPECT_EQ(records.comparison[schema], lispb::LanguageKeyword::three_way);
    ASSERT_EQ(records.functions[schema].size(), 2U);
    EXPECT_TRUE(store.functions.is_constexpr[store.items(records.functions[schema])[0]]);
    auto const output{render_ok(files_.ctx, manifest).front().content};
    for (auto const expected : {"int absent;",
                                "int zero{};",
                                "int explicit_value{7};",
                                "float speed{5.0f};",
                                "auto operator<=>(Value const&) const = default;",
                                "[[nodiscard]] constexpr int read() const noexcept",
                                "return explicit_value;",
                                "bool validate() const noexcept;",
                                "#include <compare>"}) {
        EXPECT_NE(output.find(expected), std::string::npos) << expected;
    }
}

TEST_F(SourceLoaderTest, DirectEvaluatedAndMacroInitializersAgree) {
    files_.write_root(R"(
(defmacro rounded () `,(+ 16777216f32 1e0f32))
      (record Values
          (member decimal_count @NativeInt :default 010)
          (member binary_count @NativeInt :default -0b1010)
          (member direct @Real :default 16777217f32)
          (member evaluated @Real :default (+ 16777216f32 1e0f32))
          (member generated @Real :default (rounded))
          (member wide @Double :default 16777217f64)
          (member exponential @Double :default +1e3))

(export-cpp (header "Records.h" Values))
)");
    auto const manifest{files_.load_ok()};
    auto const& store{files_.store()};
    auto const members{store.items(store.records.members[schema_at(manifest, 0)])};
    ASSERT_EQ(members.size(), 7u);
    for (std::size_t index{2}; index < 5; ++index) {
        auto const initializer{store.child_occurrences.initializer[members[index]]};
        ASSERT_EQ(initializer.kind, InitializerKind::float32);
        EXPECT_EQ(store.initializers.float32_values[initializer.index], 16777216.f);
    }
    auto const wide{store.child_occurrences.initializer[members[5]]};
    ASSERT_EQ(wide.kind, InitializerKind::float64);
    EXPECT_EQ(store.initializers.float64_values[wide.index], 16777217.);

    auto const output{render_ok(files_.ctx, manifest).front().content};
    expect_contains_all(output,
                        {"int decimal_count{10};",
                         "int binary_count{-10",
                         "float direct{16777216.0f};",
                         "float evaluated{16777216.0f};",
                         "float generated{16777216.0f};",
                         "double wide{16777217.0};",
                         "double exponential{1000.0};"});
}

struct InvalidSourceCase {
    char const* name;
    char const* source;
};

class SourceLoaderInvalidRecord : public testing::TestWithParam<InvalidSourceCase> {};

TEST_P(SourceLoaderInvalidRecord, RejectsInvalidDeclaration) {
    TestContext ctx;
    auto const source{std::string{R"((export-cpp (header "Test.h" Value)))"} + GetParam().source};
    auto const parsed{parse_test_manifest(ctx, source)};
    EXPECT_FALSE(parsed && lower_test_manifest(ctx, *parsed));
}

INSTANTIATE_TEST_SUITE_P(
    SourceLoader,
    SourceLoaderInvalidRecord,
    testing::Values(
        InvalidSourceCase{
            "StatementInitializer",
            R"((record Value (member x @NativeInt :default #cpp{0; int injected}cpp#)))"},
        InvalidSourceCase{"QuotedInteger", R"((record Value (member x @NativeInt :default "7")))"},
        InvalidSourceCase{"LegacyFloatSuffix", R"((record Value (member x @Real :default 5.0f)))"},
        InvalidSourceCase{"IntegerOverflow",
                          R"((record Value (member x @I32 :default 2147483648)))"},
        InvalidSourceCase{
            "ReversedMixedBounds",
            R"((record Value (member x @Double :minimum 9007199254740993 :maximum 9007199254740992.0)))"},
        InvalidSourceCase{"WrongRawTag",
                          R"((record Value (member x @NativeInt :default #s7{1}s7#)))"},
        InvalidSourceCase{"MemberMethodNameCollision",
                          R"((record Value (member x @NativeInt) (function x @NativeInt)))"},
        InvalidSourceCase{"StaticConstMethod",
                          R"((record Value (function read @NativeInt :static true :const true)))"},
        InvalidSourceCase{"ConstexprWithoutBody",
                          R"((record Value (function read @NativeInt :constexpr true)))"},
        InvalidSourceCase{
            "DuplicateMethod",
            R"((record Value (function read @NativeInt) (function read @NativeInt)))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, RecordMethodSignaturesOrderScalarWrappersEnumsAndHeaderBodyValues) {
    auto& store{files_.store()};
    files_.write_root(R"(
(record Consumer
        (function tag @Tag)
        (function count (type-ref @Count :const true :form reference))
        (function make @Auto :trailing-return-type @Provider :body ("return {};"))
        (function accept @Void (parameter value @Argument) :body ("(void)value;"))
        (function self @Consumer :body ("return *this;")))
      (record Provider)
      (record Argument)
      (enum Tag (value Value))
      (integer-scalar Count :signed false :minimum 0 :maximum 255 :bit-width 8)

(export-cpp (header "Values.h" Consumer Provider Argument Tag Count))
)");
    auto manifest{files_.load_ok()};
    auto const output{render_ok(files_.ctx, manifest).front().content};
    auto const consumer{output.find("struct Consumer {")};
    for (auto const definition :
         {"struct Provider {", "struct Argument {", "enum class Tag", "struct Count"}) {
        EXPECT_LT(output.find(definition), consumer) << definition;
    }
    EXPECT_FALSE(output.contains("struct Tag;"));
    EXPECT_TRUE(output.contains("struct Count;"));
    EXPECT_EQ(files_.text(declaration_name(
                  store,
                  store.items(store.output_groups.declarations[manifest.modules.front()]).front())),
              "Consumer");
}

TEST_F(SourceLoaderTest,
       RecordParameterDefaultsRequireCompleteTypesWithoutChangingOtherSignatures) {
    for (auto const& [parameter_type, default_value] :
         {ParameterDefaultCase{"@B", "{}"},
          ParameterDefaultCase{"(type-ref @B :const true :form reference)", "{}"},
          ParameterDefaultCase{"(type-ref @B :form pointer)", "nullptr"}}) {
        files_.write_root(std::string{R"((export-cpp (header "Values.h" A B Result C))
          (record A
            (function consume @Result (parameter value )"} +
                          parameter_type + " :default #cpp{" + default_value + R"(}cpp#))
            (function inspect @Auto :trailing-return-type @Result
              (parameter existing (type-ref @C :const true :form reference))
              (parameter value )" +
                          parameter_type + " :default #cpp{" + default_value + R"(}cpp#)))
          (record B)
          (record Result)
          (record C
))");
        auto manifest{files_.load_ok()};
        auto const graph{resolve_ok(files_.ctx, manifest)};
        auto const output{render_ok(files_.ctx, manifest, graph).front().content};
        EXPECT_LT(output.find("struct B {"), output.find("struct A {"));
        EXPECT_FALSE(output.contains("struct B;"));
        EXPECT_LT(output.find("struct Result;"), output.find("struct A {"));
        EXPECT_LT(output.find("struct C;"), output.find("struct A {"));
        expect_contains_all(output, {"struct Result {", "struct C {"});
    }
}

TEST_F(SourceLoaderTest, RecordParameterDefaultsRejectCompleteDefinitionCycles) {
    for (auto const& schema : {
             R"(
(record A (function inspect @Void
                 (parameter value (type-ref @B :const true :form reference) :default #cpp{{}}cpp#)))
               (record B (function inspect @Void
                 (parameter value (type-ref @A :const true :form reference) :default #cpp{{}}cpp#)))

(export-cpp (header "Values.h" A B))
)",
             R"(
(record A (function consume @Void (parameter value @B :default #cpp{{}}cpp#)))

(export-cpp (header "First.h" (namespace first A)))
               (record B (function consume @Void (parameter value @A :default #cpp{{}}cpp#)))

(export-cpp (header "Second.h" (namespace second B)))
)"}) {
        files_.write_root(schema);
        auto const failure_result{files_.graph()};
        ASSERT_FALSE(failure_result);
        auto const message{files_.ctx.diagnostics.message(failure_result.error())};
        EXPECT_TRUE(message.contains("complete-definition dependency cycle")) << message;
    }
}

TEST_F(SourceLoaderTest, RecordMethodCrossModuleForwardsRespectPhysicalOwnersAndExternalHeaders) {
    files_.write_root(R"(
(external-type external) (export-cpp (map external "external::Value" :header "External.h")) (record Consumer
        (function rows @Rows)
        (function value @external)
(function registered @Registered)
        (function global @Global))

(export-cpp (header "Consumers.h" (namespace consumers Consumer)))
      (table Rows (column xs @Real))
        (record Registered)

(export-cpp (header "Providers.h" (namespace providers Rows Registered)))
      (record Global)

(export-cpp (header "Global.h" Global))
)");
    auto const output{render_ok(files_.ctx, files_.load_ok()).front().content};
    expect_contains_all(output, {"struct Rows;", "providers::Rows rows();", "struct Global;"});
    EXPECT_FALSE(output.contains("#include \"Global.h\""));
    expect_contains_all(output, {"#include \"External.h\"", "struct Registered;"});
    expect_contains_none(output, {"struct Value;", "#include \"Providers.h\""});
}

TEST_F(SourceLoaderTest, RecordMethodSignaturesRejectCompleteDefinitionCycles) {
    files_.write_root(R"(
(record A (function make @B :body ("return {};")))
      (record B (function make @A :body ("return {};")))

(export-cpp (header "Values.h" A B))
)");
    {
        auto const failure_result{files_.graph()};
        ASSERT_FALSE(failure_result);
        auto const message{files_.ctx.diagnostics.message(failure_result.error())};
        EXPECT_TRUE(message.contains("complete-definition dependency cycle"));
        EXPECT_TRUE(message.contains("A -> B -> A"));
    }
    files_.write_root(R"(
(record A (function make @B :body ("return {};")))

(export-cpp (header "First.h" (namespace first A)))
      (record B (member a @A))

(export-cpp (header "Second.h" (namespace second B)))
)");
    {
        auto const failure_result{files_.graph()};
        ASSERT_FALSE(failure_result);
        auto const message{files_.ctx.diagnostics.message(failure_result.error())};
        EXPECT_TRUE(message.contains("complete-definition dependency cycle"));
        EXPECT_TRUE(message.contains("first::A -> second::B -> first::A"));
    }
}

class SourceLoaderInvalidDeclaration : public testing::TestWithParam<InvalidSourceCase> {};

TEST_P(SourceLoaderInvalidDeclaration, RejectsInvalidSyntax) {
    TestContext ctx;
    auto const source{GetParam().source};
    EXPECT_FALSE(parse_test_manifest(ctx, source));
}

INSTANTIATE_TEST_SUITE_P(
    RemovedSoaSyntax,
    SourceLoaderInvalidDeclaration,
    testing::Values(
        InvalidSourceCase{"VectorStorage", "(table Rows :storage vector (column values @Real))"},
        InvalidSourceCase{"VectorComponents",
                          "(table Rows :vector-components (values) (column values @Real))"},
        InvalidSourceCase{"SingleAllocationOwner",
                          "(table Rows (column values @Real) (single-allocation Owner))"},
        InvalidSourceCase{"FixedOwner", "(table Rows (column values @Real) (fixed FixedRows))"},
        InvalidSourceCase{"NestedSchema",
                          "(table Rows (column child @Child :nested-schema Child))"},
        InvalidSourceCase{
            "VectorSoa",
            "(vector-soa Rows :value-type float :components (xs ys) :equivalent-type @Point)"},
        InvalidSourceCase{
            "SingleAllocationAllocator",
            "(table Rows :single-allocation-allocator Allocator (column ids @NativeInt))"},
        InvalidSourceCase{"SingleAllocationVariant",
                          "(table Rows (column ids @NativeInt) (single-allocation Owner (variant "
                          "Pool Allocator)))"},
        InvalidSourceCase{"ViewName", "(table Rows :view-name Values (column ids @NativeInt))"},
        InvalidSourceCase{"ConstViewName",
                          "(table Rows :const-view-name ConstValues (column ids @NativeInt))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, ScalarExportKeepsSemanticIdentityAndDependencies) {
    files_.write_root(
        R"(
(record Vessel (member health @Health))
      (table Fleet (column healths @Health))
      (packed-record PackedHealth :bits 16 (member health @Health))
      (integer-scalar Health :signed false :minimum 0 :maximum 65534 :bit-width 16
        (code Invalid :value 65535 :sentinel true)
        (relation references @Vessel))

(export-cpp (header "Vitals.h" (namespace fixture Vessel Fleet PackedHealth Health)))
      (record Other (member health @Health))

(export-cpp (header "Consumers.h" (namespace fixture Other)))
)");
    auto manifest{files_.load_ok()};
    auto const graph{resolve_ok(files_.ctx, manifest)};
    auto const health{*find_test_type(files_.ctx.strings, graph, "Health")};
    auto const& domains{manifest.declarations.integer_domains};
    auto const domain{manifest.declarations.integer_scalars.domain[health.declaration()]};
    EXPECT_EQ(domains.bit_width[domain].get(), 16);
    EXPECT_EQ(domains.maximum_value[domain], PackedIntegerValue{65534});
    EXPECT_EQ(storage_bits(graph.bit_layout(health)), 16U);
    ASSERT_TRUE(is_valid(graph.definitions().scalar_relationships[health]));
    EXPECT_EQ(domains.named_codes[domain].size(), 1);

    auto const& definitions{graph.definitions()};
    for (auto const name : {"Vessel", "PackedHealth", "Other"}) {
        auto const record{*find_test_type(files_.ctx.strings, graph, name)};
        auto const members{definitions.records.members_of(record)};
        ASSERT_EQ(members.size(), 1U);
        EXPECT_EQ(graph.type(definitions.children.semantic_type[members.front()]), health);
    }

    auto const fleet{*find_test_type(files_.ctx.strings, graph, "Fleet")};
    auto const columns{definitions.soas.columns_of(fleet)};
    ASSERT_EQ(columns.size(), 1U);
    EXPECT_EQ(graph.type(definitions.soa_columns.semantic_type[columns.front()]), health);

    auto const generated{render_ok(files_.ctx, manifest, graph)};
    auto const& header{generated.front().content};
    expect_contains_all(header, {"struct Health", "#include <cstdint>"});
    EXPECT_LT(header.find("struct Health"), header.find("struct Vessel"));
    EXPECT_TRUE(generated.front().content.contains("struct Fleet"));
    EXPECT_FALSE(header.contains("Health_Invalid"));
}

TEST(SourceLoader, ScalarExportControlsOwningRepresentation) {
    for (auto const projected : {false, true}) {
        TemporaryManifest files_;
        auto const projection{projected ? R"((export-cpp (header "Reasons.h" Reason)))" : ""};
        files_.write_root(
            " (integer-scalar Context :minimum 0 :maximum 10 (relation references @Reason))"
            " (integer-scalar Reason :minimum 0 :maximum 10 :bit-width 8"
            " (code Unknown :value 0) (code Invalid :value 255 :sentinel true)"
            " (relation references @Context))" +
            std::string{projection});
        auto const manifest{files_.load_ok()};
        auto const graph{resolve_ok(files_.ctx, manifest)};
        auto const reason{*find_test_type(files_.ctx.strings, graph, "Reason")};
        auto const ctx{*find_test_type(files_.ctx.strings, graph, "Context")};
        auto const& relationships{graph.definitions().scalar_relationships};
        EXPECT_EQ(storage_bits(graph.bit_layout(reason)), 8U);
        EXPECT_EQ(export_ok(files_.ctx, manifest, graph).spelling(reason).value != 0, projected);
        auto const& domains{manifest.declarations.integer_domains};
        auto const domain{manifest.declarations.integer_scalars.domain[reason.declaration()]};
        EXPECT_EQ(domains.bit_width[domain].get(), 8U);
        EXPECT_EQ(domains.named_codes[domain].size(), 2U);

        auto const reason_relationship{relationships[reason]};
        auto const context_relationship{relationships[ctx]};
        ASSERT_TRUE(is_valid(reason_relationship));
        ASSERT_TRUE(is_valid(context_relationship));
        EXPECT_EQ(graph.type(reason_relationship), ctx);
        EXPECT_EQ(graph.type(context_relationship), reason);

        auto const generated{render_ok(files_.ctx, manifest, graph)};
        if (projected) {
            ASSERT_FALSE(generated.empty());
            EXPECT_TRUE(generated.front().content.contains("struct Reason"));
            EXPECT_FALSE(generated.front().content.contains("using Reason ="));
        }
    }
}

TEST_F(SourceLoaderTest, PackedDefaultsAreValidatedWithoutChangingImplicitSentinels) {
    auto& store{files_.store()};
    files_.write_root(R"(
(packed-record Order :bits 8
        (member task @Order_taskEncoding :default 1)
        (member target @Order_targetEncoding :default 0))
      (packed-record Partial :bits 8
        (member task @Partial_taskEncoding :default 1)
        (member target @Partial_targetEncoding))
      (packed-record Implicit :bits 8
        (member task @Implicit_taskEncoding))
      (packed-record Invalid :bits 8 :invalid-value 255
        (member task @Invalid_taskEncoding))
      (integer-scalar Order_taskEncoding :signed false :bit-width 1)
      (integer-scalar Order_targetEncoding :signed false :bit-width 1)
      (integer-scalar Partial_taskEncoding :signed false :bit-width 1)
      (integer-scalar Partial_targetEncoding :signed false :bit-width 1)
      (integer-scalar Implicit_taskEncoding :signed false :bit-width 1)
      (integer-scalar Invalid_taskEncoding :signed false :bit-width 1)

(export-cpp (header "Orders.h" Order Partial Implicit Invalid))
)");
    auto manifest{files_.load_ok()};
    EXPECT_EQ(store.child_occurrences
                  .packed_default[store.items(store.records.members[schema_at(manifest, 0)])[0]],
              PackedIntegerValue{1});
    auto const graph{resolve_ok(files_.ctx, manifest)};
    auto default_raw = [&](char const* name) {
        return graph.bit_layout(*find_test_type(files_.ctx.strings, graph, name)).default_raw_value;
    };
    EXPECT_EQ(default_raw("Order"), 1);
    EXPECT_EQ(default_raw("Partial"), std::nullopt);
    EXPECT_EQ(default_raw("Implicit"), 0);
    EXPECT_EQ(default_raw("Invalid"), 255);
    auto const header{render_ok(files_.ctx, manifest, graph).front().content};
    expect_contains_all(header,
                        {"Partial() noexcept = delete",
                         "PackedValueBase<Partial, ioj::PackedStorage<std::uint8_t, 8>"});
    expect_contains_none(header, {"std::bit_cast", "RawTag"});
}

TEST_F(SourceLoaderTest, ExternalIntegerDomainsDrivePackedWidths) {
    files_.write_root(R"(
(integer-scalar index :bit-width 8 :maximum 254 (code invalid :value 255 :sentinel true))
 (export-cpp (map index "NativeIndex"))
 (packed-record Packed :bits 32
        (member index @index)
        (member subset @Packed_subsetEncoding))
      (integer-scalar Packed_subsetEncoding :signed false :bit-width 24)

(export-cpp (header "Example.h" Packed))
)");
    auto manifest{files_.load_ok()};
    auto const graph{resolve_ok(files_.ctx, manifest)};
    auto const packed{*find_test_type(files_.ctx.strings, graph, "Packed")};
    auto const& layout{graph.bit_layout(packed)};
    ASSERT_EQ(layout.placements.size(), 2U);
    EXPECT_EQ(layout.placements[0].bits, 8U);
    EXPECT_EQ(layout.placements[1].bits, 24U);
    auto const output{render_ok(files_.ctx, manifest, graph)};
    ASSERT_EQ(output.size(), 1);
    EXPECT_FALSE(output[0].content.contains("struct NativeIndex"));
    EXPECT_TRUE(output[0].content.contains("PackedField<storage_type, NativeIndex, 0, 8>"));
}

TEST_F(SourceLoaderTest, ExternalIntegerDefaultsCoverFull64BitDomains) {
    files_.write_root(R"((integer-scalar signed64 :signed true :bit-width 64)
 (integer-scalar unsigned64 :bit-width 64)
 (export-cpp (map signed64 "std::int64_t" :header "cstdint") (map unsigned64 "std::uint64_t" :header "cstdint")))");
    auto const graph{require_success(files_.ctx.diagnostics, files_.graph())};
    auto const& store{files_.store()};
    auto const signed_domain{
        integer_domain(store, *find_test_type(files_.ctx.strings, graph, "signed64"))};
    auto const unsigned_domain{
        integer_domain(store, *find_test_type(files_.ctx.strings, graph, "unsigned64"))};
    ASSERT_TRUE(signed_domain.has_value());
    ASSERT_TRUE(unsigned_domain.has_value());
    EXPECT_EQ(store.integer_domains.minimum_value[*signed_domain],
              PackedIntegerValue::from_parts(true, std::uint64_t{1} << 63));
    EXPECT_EQ(store.integer_domains.maximum_value[*unsigned_domain],
              PackedIntegerValue{(std::numeric_limits<std::uint64_t>::max)()});
}

TEST_F(SourceLoaderTest, NormalModuleKeepsMixedDeclarationOrderAndResolvesTypes) {
    auto& store{files_.store()};
    auto& output_groups{store.output_groups};
    files_.write_root(R"(
(enum State
    (value Alive)
    (value Dead))
  (integer-scalar Health
    :signed false
    :minimum 0
    :maximum 100)
  (record Snapshot
    (member state @State)
    (member health @Health))

(export-cpp (header "Mixed.h" (namespace example State Health Snapshot)))
)");

    auto manifest{files_.load_ok()};
    ASSERT_TRUE(resolve_test_graph(files_.ctx, manifest));
    auto const& module{manifest.modules.front()};
    auto const declarations{store.items(output_groups.declarations[module])};
    ASSERT_EQ(declarations.size(), 3);
    EXPECT_EQ(files_.text(declaration_name(store, declarations[0])), "State");
    EXPECT_EQ(files_.text(declaration_name(store, declarations[1])), "Health");
    EXPECT_EQ(files_.text(declaration_name(store, declarations[2])), "Snapshot");

    auto const graph{resolve_ok(files_.ctx, manifest)};
    auto const snapshot{find_test_type(files_.ctx.strings, graph, "Snapshot")};
    ASSERT_TRUE(snapshot.has_value());
    auto const members{graph.definitions().records.members_of(*snapshot)};
    ASSERT_EQ(members.size(), 2);
    EXPECT_EQ(
        files_.text(graph.name(graph.type(graph.definitions().children.semantic_type[members[0]]))),
        "State");
    EXPECT_EQ(
        files_.text(graph.name(graph.type(graph.definitions().children.semantic_type[members[1]]))),
        "Health");

    auto const generated{render_ok(files_.ctx, manifest, graph)};
    ASSERT_EQ(generated.size(), 1);
    auto const enum_position{generated.front().content.find("enum class State")};
    auto const record_position{generated.front().content.find("struct Snapshot")};
    EXPECT_NE(enum_position, std::string::npos);
    EXPECT_NE(record_position, std::string::npos);
    EXPECT_LT(enum_position, record_position);
}

TEST_F(SourceLoaderTest, OrdersPhysicalDependenciesWithoutChangingDeclarationIndices) {
    auto& store{files_.store()};
    files_.write_root(R"(
(record Outer (member payload @Payload))
  (integer-scalar Index :signed false :minimum 0 :maximum 255)
  (record Payload (member inner @Inner))
  (record Inner (member value @Real (relation references @Outer)))

(export-cpp (header "Mixed.h" Outer Payload Inner))
)");
    auto manifest{files_.load_ok()};
    auto const graph{resolve_ok(files_.ctx, manifest)};
    ASSERT_TRUE(find_test_type(files_.ctx.strings, graph, "Inner").has_value());
    auto const files_out{render_ok(files_.ctx, manifest, graph)};
    auto const& header{files_out.front().content};
    EXPECT_LT(header.find("struct Inner"), header.find("struct Payload"));
    EXPECT_LT(header.find("struct Payload"), header.find("struct Outer"));
    auto const& declarations{store.output_groups.declarations[manifest.modules.front()]};
    ASSERT_EQ(declarations.size(), 3U);
    EXPECT_EQ(files_.text(declaration_name(store, store.items(declarations)[0])), "Outer");
    EXPECT_EQ(files_.text(declaration_name(store, store.items(declarations)[1])), "Payload");
    EXPECT_EQ(files_.text(declaration_name(store, store.items(declarations)[2])), "Inner");
    EXPECT_FALSE(header.contains("struct Index"));
}

TEST_F(SourceLoaderTest, NormalModuleRejectsCrossKindGeneratedCppNameCollision) {
    files_.write_root(R"(
(enum f_data
    (value One))
  (table FData
    (column items @I32))

(export-cpp (header "Mixed.h" f_data FData))
)");

    EXPECT_FALSE(resolve_test_graph(files_.ctx, files_.load_ok()));
}

TEST_F(SourceLoaderTest, ReadsCommentsAndTypedSoa) {
    auto& store{files_.store()};
    auto& semantic_relations{store.semantic_relations};
    auto& soa_members{store.soa_members};
    files_.write_root(R"(
; Shared type definition.
 (external-type handle) (export-cpp (map handle "FHandle" :header "Handle.h"))
(table FData
    (column handles @handle
      (relation offset_into @FData :unit elements)))

(export-cpp (header "Generated.h" FData))
)");
    auto manifest{files_.load_ok()};

    ASSERT_EQ(manifest.modules.size(), 1);
    auto const& schema{schema_at(manifest, 0)};
    auto const& member{store.items(store.soas.members[schema])[0]};
    EXPECT_TRUE(render_ok(files_.ctx, manifest).front().content.contains("FHandle"));
    ASSERT_TRUE(soa_members.relationship[member].has_value());
    auto const relation_row{*soa_members.relationship[member]};
    EXPECT_EQ(semantic_relations.kind[relation_row], lispb::LanguageKeyword::offset_into);
    EXPECT_EQ(files_.text(store.type_refs.name[semantic_relations.target[relation_row]]), "FData");
    EXPECT_EQ(semantic_relations.unit[relation_row], lispb::LanguageKeyword::elements);
}

TEST_F(SourceLoaderTest, OrdinarySoaNeedsNoSourceOutput) {
    files_.write_root(R"(
(table Data (column values @I32))

(export-cpp (header "NativeData.h" Data))
)");
    auto const output{render_ok(files_.ctx, files_.load_ok()).front().content};
    expect_contains_all(output, {"struct Data", "soa::Owner<"});
}

TEST_F(SourceLoaderTest, NativeIntegerSpellingsPreserveExplicitExternalTypes) {
    files_.write_root(R"(
(external-type engine_integer) (export-cpp (map engine_integer "int32" :header "EngineInteger.h")) (record Values
          (member signed_value @I32)
          (member unsigned_value @U16)
          (member engine_value @engine_integer))

(export-cpp (header "Values.h" Values))
)");
    auto const output{render_ok(files_.ctx, files_.load_ok()).front().content};
    expect_contains_all(output,
                        {"#include <cstdint>",
                         "std::int32_t signed_value",
                         "std::uint16_t unsigned_value",
                         "int32 engine_value",
                         "#include \"EngineInteger.h\""});
}

TEST_F(SourceLoaderTest, ReadsPackedValueModule) {
    auto& store{files_.store()};
    auto& packed_fields{store.child_occurrences};
    auto& packed_named_codes{store.packed_named_codes};
    auto& packed_values{store.records};
    auto& semantic_relations{store.semantic_relations};
    auto& type_refs{store.type_refs};
    files_.write_root(R"(
(packed-record FighterState :bits 32
    :bit-order msb-first
    :invalid-value 0x7fffffff
    (member entity_index @FighterState_entity_indexEncoding
      (relation index_into @FighterState))
    (member state @State))
(integer-scalar State :bit-width 12)
      (integer-scalar FighterState_entity_indexEncoding :signed false :minimum 0 :maximum 1000000 (code Player :value 42) (code Invalid :value 1048575 :sentinel true))

(export-cpp (header "Packed.h" (namespace project FighterState)))
)");

    auto manifest{files_.load_ok()};
    ASSERT_EQ(manifest.modules.size(), 1U);
    auto const& value{schema_at(manifest, 0)};
    EXPECT_EQ(files_.text(packed_values.name[value]), "FighterState");
    EXPECT_EQ(packed_values.bit_order[value], lispb::LanguageKeyword::msb_first);
    EXPECT_EQ(packed_values.invalid_value[value], std::uint64_t{0x7fffffff});
    EXPECT_TRUE(packed_values.packed[value]);
    ASSERT_EQ(packed_values.members[value].size(), 2);
    auto const& index{store.items(packed_values.members[value])[0]};
    auto const index_row{index};

    auto const scalar{find_test_type(files_.ctx.strings,
                                     resolve_ok(files_.ctx, manifest),
                                     "FighterState_entity_indexEncoding")
                          ->declaration()};
    auto const& domains{store.integer_domains};
    auto const domain{store.integer_scalars.domain[scalar]};
    EXPECT_EQ(domains.minimum_value[domain], 0U);
    EXPECT_EQ(domains.maximum_value[domain], 1'000'000U);
    ASSERT_EQ(domains.named_codes[domain].size(), 2U);
    auto const codes{store.items(domains.named_codes[domain])};
    auto const player_row{codes[0]};
    auto const invalid_row{codes[1]};
    EXPECT_EQ(files_.text(packed_named_codes.name[player_row]), "Player");
    EXPECT_EQ(packed_named_codes.value[player_row], 42U);
    EXPECT_FALSE(packed_named_codes.sentinel[player_row]);
    EXPECT_EQ(files_.text(packed_named_codes.name[invalid_row]), "Invalid");
    EXPECT_EQ(packed_named_codes.value[invalid_row], 1'048'575U);
    EXPECT_TRUE(packed_named_codes.sentinel[invalid_row]);
    ASSERT_TRUE(packed_fields.relationship[index_row].has_value());
    EXPECT_EQ(semantic_relations.kind[*packed_fields.relationship[index_row]],
              lispb::LanguageKeyword::index_into);
    EXPECT_EQ(
        files_.text(
            type_refs.name[semantic_relations.target[*packed_fields.relationship[index_row]]]),
        "FighterState");
}

TEST_F(SourceLoaderTest, ReadsSignedArbitraryWidthPackedField) {
    auto& store{files_.store()};
    auto& packed_fields{store.child_occurrences};
    auto& packed_named_codes{store.packed_named_codes};
    auto& packed_values{store.records};
    files_.write_root(R"(
(packed-record SignedDelta :bits 32
    (member delta @SignedDelta_deltaEncoding))
      (integer-scalar SignedDelta_deltaEncoding :signed true :minimum -100 :maximum 100 (code Origin :value 0) (code Unknown :value -128 :sentinel true))

(export-cpp (header "Packed.h" SignedDelta))
)");

    auto manifest{files_.load_ok()};
    auto const& value{schema_at(manifest, 0)};
    EXPECT_FALSE(packed_values.bit_order[value].has_value());
    auto const& delta{store.items(packed_values.members[value])[0]};
    EXPECT_EQ(files_.text(store.type_refs.name[packed_fields.type[delta]]),
              "SignedDelta_deltaEncoding");

    auto const scalar{find_test_type(files_.ctx.strings,
                                     resolve_ok(files_.ctx, manifest),
                                     "SignedDelta_deltaEncoding")
                          ->declaration()};
    auto const& domains{store.integer_domains};
    auto const domain{store.integer_scalars.domain[scalar]};
    EXPECT_EQ(domains.minimum_value[domain], PackedIntegerValue{-100});
    EXPECT_EQ(domains.maximum_value[domain], PackedIntegerValue{100});
    ASSERT_EQ(domains.named_codes[domain].size(), 2U);
    EXPECT_EQ(packed_named_codes.value[store.items(domains.named_codes[domain])[0]],
              PackedIntegerValue{0});
    EXPECT_EQ(packed_named_codes.value[store.items(domains.named_codes[domain])[1]],
              PackedIntegerValue{-128});
    EXPECT_TRUE(packed_named_codes.sentinel[store.items(domains.named_codes[domain])[1]]);
}

INSTANTIATE_TEST_SUITE_P(
    PackedRecords,
    SourceLoaderInvalidDeclaration,
    testing::Values(InvalidSourceCase{"UnknownBitOrder",
                                      "(packed-record Value :bits 32 :bit-order byte-first (member "
                                      "value @U32))"},
                    InvalidSourceCase{
                        "NegativeInvalidValue",
                        "(packed-record Value :bits 8 :invalid-value -1 (member value "
                        "@U8))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, ReadsStandaloneIntegerScalarDomain) {
    auto& store{files_.store()};
    auto& integer_scalars{store.integer_scalars};
    auto& packed_named_codes{store.packed_named_codes};
    auto& semantic_relations{store.semantic_relations};
    auto& type_refs{store.type_refs};
    files_.write_root(R"(
(integer-scalar DamageReason
    :signed false
    :minimum 0
    :maximum 10
    (code Unknown :value 0)
    (code Invalid :value 15 :sentinel true)
    (relation index_into @EntityTable))
  (integer-scalar EntityTable
    :signed false
    :minimum 0
    :maximum 1023
    :bit-width 10)
  (integer-scalar PayloadOffset
    :signed false
    :minimum 0
    :maximum 65535
    :bit-width 16
    (relation offset_into @EntityTable :unit bytes))

(export-cpp (header "SemanticValues.h" (namespace project DamageReason)))
)");

    auto manifest{files_.load_ok()};
    ASSERT_EQ(manifest.modules.size(), 1U);
    auto const& scalar{schema_at(manifest, 0)};
    EXPECT_EQ(files_.text(integer_scalars.name[scalar]), "DamageReason");
    auto const& domains{store.integer_domains};
    auto const domain{integer_scalars.domain[scalar]};
    EXPECT_FALSE(domains.signedness[domain]);
    EXPECT_EQ(domains.minimum_value[domain], PackedIntegerValue{0});
    EXPECT_EQ(domains.maximum_value[domain], PackedIntegerValue{10});
    EXPECT_EQ(domains.bit_width[domain].get(), 4U);
    ASSERT_EQ(domains.named_codes[domain].size(), 2U);
    EXPECT_EQ(packed_named_codes.value[store.items(domains.named_codes[domain])[1]],
              PackedIntegerValue{15});
    EXPECT_TRUE(packed_named_codes.sentinel[store.items(domains.named_codes[domain])[1]]);
    ASSERT_TRUE(integer_scalars.relationship[scalar].has_value());
    EXPECT_EQ(semantic_relations.kind[*integer_scalars.relationship[scalar]],
              lispb::LanguageKeyword::index_into);
    EXPECT_EQ(files_.text(
                  type_refs.name[semantic_relations.target[*integer_scalars.relationship[scalar]]]),
              "EntityTable");
    EXPECT_FALSE(semantic_relations.unit[*integer_scalars.relationship[scalar]].has_value());
    auto const offset{
        find_test_type(files_.ctx.strings, resolve_ok(files_.ctx, manifest), "PayloadOffset")
            ->declaration()};
    ASSERT_TRUE(integer_scalars.relationship[offset].has_value());
    EXPECT_EQ(semantic_relations.kind[*integer_scalars.relationship[offset]],
              lispb::LanguageKeyword::offset_into);
    EXPECT_EQ(semantic_relations.unit[*integer_scalars.relationship[offset]],
              lispb::LanguageKeyword::bytes);
}

TEST_F(SourceLoaderTest, ReadsExplicitEnumBitWidth) {
    auto& store{files_.store()};
    auto& enums{store.enums};
    files_.write_root(R"(
(enum State
    :helpers (to-string traits)
    :bit-width 3
    :signed false
    (value Idle :value 0)
    (value Active :value 7))

(export-cpp (header "States.h" State))
)");

    auto manifest{files_.load_ok()};
    auto const& schema{schema_at(manifest, 0)};
    EXPECT_EQ(enums.bit_width[schema], 3);
    EXPECT_EQ(enums.signedness[schema], EnumSignedness::unsigned_);
    EXPECT_TRUE(std::ranges::equal(
        store.items(enums.helpers[schema]),
        std::array{lispb::LanguageKeyword::to_string, lispb::LanguageKeyword::traits}));
}

TEST_F(SourceLoaderTest, ReadsExplicitSignedEnumDomain) {
    auto& store{files_.store()};
    auto& enums{store.enums};
    files_.write_root(R"(
(enum Delta
    :signed true
    (value Below :value -1)
    (value Above :value 1))

(export-cpp (header "States.h" Delta))
)");

    auto manifest{files_.load_ok()};
    auto const& schema{schema_at(manifest, 0)};
    EXPECT_EQ(enums.signedness[schema], EnumSignedness::signed_);
    EXPECT_FALSE(enums.bit_width[schema].has_value());
}

TEST_F(SourceLoaderTest, ReadsNamedEnumSentinels) {
    auto& store{files_.store()};
    auto& enumerators{store.enumerators};
    files_.write_root(R"(
(enum State
    (value Ready :value 0)
    (value Invalid :value 0xff :sentinel true)
    (value Pending :value 0xfe :sentinel true))

(export-cpp (header "States.h" State))
)");

    auto manifest{files_.load_ok()};
    auto const& values{store.enums.values[schema_at(manifest, 0)]};
    ASSERT_EQ(values.size(), 3U);
    EXPECT_FALSE(enumerators.sentinel[store.items(values)[0]]);
    EXPECT_TRUE(enumerators.sentinel[store.items(values)[1]]);
    EXPECT_TRUE(enumerators.sentinel[store.items(values)[2]]);
}

INSTANTIATE_TEST_SUITE_P(
    EnumOptions,
    SourceLoaderInvalidDeclaration,
    testing::Values(InvalidSourceCase{"EnumBackingType", "(enum State std::uint8_t (value Idle))"},
                    InvalidSourceCase{"CppStorage",
                                      "(enum State (value Idle) (projections (cpp :storage @U8)))"},
                    InvalidSourceCase{
                        "AutoStorage",
                        "(integer-scalar Index :bit-width 24 (projections (cpp :storage @Auto)))"},
                    InvalidSourceCase{"BitWidthOutsideNativeRange",
                                      "(enum State :bit-width 65 (value Idle))"},
                    InvalidSourceCase{"UnknownHelper",
                                      R"((enum State :helpers (unknown) (value Idle :value 0)))"},
                    InvalidSourceCase{"NonListHelpers",
                                      R"((enum State :helpers traits (value Idle :value 0)))"}),
    [](auto const& info) { return info.param.name; });

TEST_F(SourceLoaderTest, StoresIntegerEnumCodesAndRejectsOpaqueInitializers) {
    auto& store{files_.store()};
    auto& enumerators{store.enumerators};
    auto& enums{store.enums};
    files_.write_root(R"schema(
(enum State
    (value Zero :value 0)
    (value High :value 0x7f))

(export-cpp (header "Enums.h" State))
)schema");

    auto manifest{files_.load_ok()};
    auto const& values{enums.values[schema_at(manifest, 0)]};
    ASSERT_EQ(values.size(), 2);
    EXPECT_EQ(enumerators.initializer[store.items(values)[0]], lispb::SignedMagnitude{0});
    EXPECT_EQ(enumerators.initializer[store.items(values)[1]], lispb::SignedMagnitude{0x7f});

    files_.write_root(R"schema(
(enum State
    (value Invalid :value -1))

(export-cpp (header "Enums.h" State))
)schema");
    auto const negative_manifest{files_.load_ok()};
    auto const& negative_values{enums.values[schema_at(negative_manifest, 0)]};
    EXPECT_EQ(enumerators.initializer[store.items(negative_values)[0]], lispb::SignedMagnitude{-1});

    files_.write_root(R"schema(
(enum State
    (value Invalid :value "static_cast<uint8>(1)"))

(export-cpp (header "Enums.h" State))
)schema");
    EXPECT_FALSE(files_.load());
}

TEST_F(SourceLoaderTest, LoadsStructuredTypeReferencesAndFacadeStorage) {
    auto& store{files_.store()};
    auto& facade_methods{store.functions};
    auto& facades{store.facades};
    files_.write_root(R"(
(external-type target) (external-type vector)
(facade FFacade @target target
    :target-storage reference
    :target-access protected
    :bind-access protected
    :method-access private
    :definitions-in-source true
    (protected
      (method get (type-ref @vector :const true :form reference)
        :const true
        :target-name get_value
        (parameter index @I32 :default 0)))
    (method reset @Void))

(export-cpp (header "Facade.h" :source "Facade.cpp" (namespace project FFacade)))
)");

    auto manifest{files_.load_ok()};
    auto const& facade{schema_at(manifest, 0)};
    EXPECT_TRUE(facades.reference_target[facade]);
    EXPECT_TRUE(facades.definitions_in_source[facade]);
    EXPECT_EQ(facades.target_access[facade], lispb::LanguageKeyword::protected_);
    EXPECT_EQ(facades.bind_access[facade], lispb::LanguageKeyword::protected_);
    EXPECT_EQ(facades.method_access[facade], lispb::LanguageKeyword::private_);
    auto const method_row{store.items(facades.methods[facade])[0]};
    auto const result{facade_methods.return_type[method_row]};
    EXPECT_EQ(store.type_refs.form[result], LanguageKeyword::reference);
    EXPECT_TRUE(store.type_refs.is_const[result]);
    EXPECT_EQ(files_.text(*facade_methods.target_name[method_row]), "get_value");
    EXPECT_TRUE(facade_methods.is_const[method_row]);
    EXPECT_EQ(facade_methods.access[method_row], lispb::LanguageKeyword::protected_);
    EXPECT_FALSE(facade_methods.access[store.items(facades.methods[facade])[1]]);
}

TEST_F(SourceLoaderTest, LoadsOpaqueCppBlocksAndKeepsQuotedBodiesCompatible) {
    auto& store{files_.store()};
    auto& facades{store.facades};
    auto& functions{store.functions};
    auto& module_settings_store{store.module_settings_store};
    auto& output_groups{store.output_groups};
    auto& soas{store.soas};
    files_.write_root(
        "(export-cpp (header \"Generated.h\"\n"
        "  :prelude #cpp{class FForward;\r\n"
        "#define GENERATED_PATH \"C:\\\\generated\"}cpp# FData))\n"
        "  (table FData\n"
        "    (column values @I32)\n"
        "    (function update @Void\n"
        "      :body #cpp{if (dt <= 0.0f) {\n"
        "    return;\n"
        "}\n"
        "\n"
        "values[0] += dt;}cpp#\n"
        "      (parameter dt @Real))\n"
        "    (function reset @Void\n"
        "      :body (\"values[0] = 0;\")))\n"
        "(export-cpp (header \"Facade.h\" FFacade))\n"
        "  (facade FFacade @NativeTarget target\n"
        "    :validation #cpp{checkf(target != nullptr, TEXT(\"missing target\"));}cpp#)");

    auto manifest{files_.load_ok()};
    ASSERT_EQ(manifest.modules.size(), 2);
    auto const& soa{manifest.modules[0]};
    auto const module_row{output_groups.settings[soa]};
    auto const prelude{store.items(module_settings_store.prelude_lines[module_row])};
    ASSERT_EQ(prelude.size(), 1);
    EXPECT_EQ(files_.text(prelude[0]),
              "class FForward;\r\n#define GENERATED_PATH \"C:\\\\generated\"");
    auto const& data{schema_at(manifest, 0)};
    ASSERT_EQ(soas.functions[data].size(), 2);
    auto const members{store.items(soas.functions[data])};
    auto const update_body{store.items(functions.body_lines[members[0]])};
    ASSERT_EQ(update_body.size(), 1);
    EXPECT_EQ(files_.text(update_body[0]), "if (dt <= 0.0f) {\n    return;\n}\n\nvalues[0] += dt;");
    auto const reset_body{store.items(functions.body_lines[members[1]])};
    ASSERT_EQ(reset_body.size(), 1);
    EXPECT_EQ(files_.text(reset_body[0]), "values[0] = 0;");

    auto const& facade{schema_at(manifest, 1)};
    ASSERT_EQ(facades.validation_lines[facade].size(), 1);
    EXPECT_EQ(files_.text(store.items(facades.validation_lines[facade])[0]),
              "checkf(target != nullptr, TEXT(\"missing target\"));");
}

TEST_F(SourceLoaderTest, AcceptsEmptyCppBodyAndRejectsWrongRawTag) {
    auto& store{files_.store()};
    auto& functions{store.functions};
    files_.write_root(R"(
(table FData
    (function empty @Void :body #cpp{}cpp#))

(export-cpp (header "Generated.h" FData))
)");
    auto manifest{files_.load_ok()};
    auto const& function{store.items(store.soas.functions[schema_at(manifest, 0)])[0]};
    ASSERT_EQ(functions.body_lines[function].size(), 1);
    EXPECT_EQ(files_.text(store.items(functions.body_lines[function])[0]), "");

    auto const file{files_.ctx.sources.add("test.lispb", R"(
(export-cpp (header "Generated.h" FData))

  (table FData
    (function wrong bool :body #hlsl{return 0;}hlsl#))
)")};
    auto const failure_result{analyze_module_source(files_.ctx, file)};
    ASSERT_FALSE(failure_result);
    auto const message{files_.ctx.diagnostics.message(failure_result.error())};
    EXPECT_TRUE(message.contains("body requires a #cpp raw literal; got #hlsl"));
    auto const rendered{files_.ctx.diagnostics.render(files_.ctx.sources, files_.ctx.expansions)};
    ASSERT_EQ(rendered.size(), 1u);
    EXPECT_TRUE(rendered.front().contains("test.lispb:5:32"));
}

TEST_F(SourceLoaderTest, RejectsRawLiteralForOrdinaryTextField) {
    files_.write_root("(export-cpp (header #cpp{Generated.h}cpp# Foo))");

    EXPECT_FALSE(files_.load());
}

TEST_F(SourceLoaderTest, LoadsSettingsControls) {
    auto& store{files_.store()};
    auto& setting_controls{store.setting_controls};
    auto& settings{store.settings};
    auto& settings_modules{store.settings_modules};
    files_.write_root(R"(
(record VideoSettings (member resolution_scale @Real))
  (record Preferences (member video @VideoSettings))

(export-cpp (header "Preferences.h" VideoSettings Preferences))
(settings-module settings
  :header "Settings.h"
  :storage @Preferences
  (category video "Video")
  (setting resolution_scale "Resolution Scale"
    :category video
    :device keyboard-mouse
    (control float-range :min 50.0 :max 100.0 :step 0.5)))
)");

    auto manifest{files_.load_ok()};
    auto const module{manifest.modules.back()};
    ASSERT_EQ(settings_modules.settings_list[module].size(), 1);
    EXPECT_EQ(settings.device[store.items(settings_modules.settings_list[module])[0]],
              lispb::LanguageKeyword::keyboard_mouse);
    EXPECT_EQ(setting_controls
                  .kind[settings.control[store.items(settings_modules.settings_list[module])[0]]],
              lispb::LanguageKeyword::float_range);
    EXPECT_EQ(setting_controls
                  .step[settings.control[store.items(settings_modules.settings_list[module])[0]]],
              0.5);
}

TEST_F(SourceLoaderTest, SettingsCanUseAPreviouslyDeclaredRecord) {
    files_.write_root(R"(
(record VideoSettings (member vsync bool))
  (record User-Preferences (member video @VideoSettings))

(export-cpp (header "Preferences.h" (namespace game VideoSettings User-Preferences)))
(settings-module settings :header "Settings.h" :source "Settings.cpp" :namespace game
  :storage @User_Preferences
  (category video "Video")
  (setting vsync "VSync" :category video (control toggle)))
)");
    auto const manifest{files_.load_ok()};
    auto const graph{resolve_ok(files_.ctx, manifest)};
    auto const module{manifest.modules.back()};
    auto const& store{manifest.declarations};
    auto const setting{store.items(store.settings_modules.settings_list[module])[0]};
    auto const record{store.items(store.output_groups.declarations[manifest.modules.front()])[0]};
    auto const member{store.items(store.records.members[record])[0]};
    EXPECT_EQ(graph.setting(setting).member, member);
}

TEST_F(SourceLoaderTest, OrdinarySoaPreservesLogicalApi) {
    auto& store{files_.store()};
    auto& soas{store.soas};
    files_.write_root(R"(
(table Rows
    :export-specifier API :using-declarations ("Value = float")
    :equivalent-type @ValueRow
    (column values @Real)
    (function first @Real :const true :body #cpp{return $column(values)[0];}cpp#)
    (function noop @Void :body ())
    (view-function read @Real :body #cpp{return $column(values)[0];}cpp#)
    (mutable-view-function write @Void :body #cpp{$column(values)[0] = 1;}cpp#))

(export-cpp (header "Api.h" :source "Api.cpp" Rows))
)");
    auto manifest{files_.load_ok()};
    auto const& schema{schema_at(manifest, 0)};
    ASSERT_EQ(soas.const_view_functions[schema].size(), 1U);
    EXPECT_TRUE(store.functions.is_const[store.items(soas.const_view_functions[schema])[0]]);
    ASSERT_EQ(soas.mutable_view_functions[schema].size(), 1U);
    auto const generated{render_ok(files_.ctx, manifest)};
    auto const& output{generated.front().content};
    expect_contains_all(output, {"struct API Rows", "soa::Owner<"});
    EXPECT_TRUE(output.contains("return this->values()[0];"));
    EXPECT_FALSE(output.contains("struct Rows {"));
    EXPECT_TRUE(output.contains("void noop() {"));
}

TEST_F(SourceLoaderTest, ReadOnlyViewFunctionRejectsMutableReceiver) {
    files_.write_root(R"(
(table Rows
    (column values @Real)
    (view-function read @Real :const false :body #cpp{return 0;}cpp#))

(export-cpp (header "Api.h" Rows))
)");
    auto const failure_result{files_.load()};
    ASSERT_FALSE(failure_result);
    auto const message{files_.ctx.diagnostics.message(failure_result.error())};
    EXPECT_TRUE(message.contains("view-function must be const"));
}

} // namespace
} // namespace lispb::cpp
