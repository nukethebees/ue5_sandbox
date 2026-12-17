#include "test_context.h"
#include "test_utilities.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_files.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/modules.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/project.h>
#include <lispb/schema/bit_width.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/facade_method_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_category_schemas.h>
#include <lispb/schema/declarations/setting_control_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_mask_dimension_schemas.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/enum_signedness.h>

#include <gtest/gtest.h>

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif

namespace lispb::cpp {
namespace {

template <typename Id>
auto first_item(Declarations& declarations, SchemaRange<Id> const range) -> Id {
    auto const items{declarations.items(range)};
    assert(!items.empty());
    return items.front();
}

template <typename T>
auto manifest_with(TestContext& ctx, T module, std::vector<TestTypeRegistration> const& types = {})
    -> Manifest {
    return lispb::Manifest{manifest_schema_version,
                           make_test_registry(ctx, types),
                           ctx.declarations,
                           {std::move(module)}};
}

template <typename Module>
void expect_invalid_module(TestContext& ctx,
                           Module const module,
                           std::string_view const diagnostic = {},
                           std::source_location const location = std::source_location::current()) {
    ::testing::ScopedTrace const trace{
        location.file_name(), static_cast<int>(location.line()), "invalid module"};
    auto const failure_result{lower_test_manifest(ctx, manifest_with(ctx, module))};
    ASSERT_FALSE(failure_result);
    auto const id{failure_result.error().get()};
    ASSERT_LE(id.value, ctx.diagnostics.size());
    EXPECT_NE(ctx.diagnostics.kind(id), DiagnosticKind::success);
    if (!diagnostic.empty()) {
        auto const message{ctx.diagnostics.message(id)};
        EXPECT_TRUE(message.contains(diagnostic)) << message;
    }
}

auto valid_soa_module(TestContext& ctx) -> lispb::ModuleHandle {
    return parse_ok(ctx, R"(
(schema soa :header "Soa.h" :source "Soa.cpp"
  (table FData (column values int32)))
)")
        .modules.front();
}

TEST(Validation, RejectsInvalidWidthsBeforeNarrowing) {
    for (auto width : {0, 65, 257}) {
        TestContext ctx;
        auto const parsed{parse_test_manifest(
            ctx,
            std::format(
                R"((schema widths :header "Widths.h" (enum Choice :bit-width {} (value First) (projections (cpp)))))",
                width))};
        ASSERT_FALSE(parsed);
        EXPECT_EQ(ctx.diagnostics.kind(parsed.error()),
                  DiagnosticKind::enum_bit_width_must_be_between_1_and_64_bits);
    }
    for (auto width : {1, 64}) {
        TestContext ctx;
        auto const manifest{parse_ok(
            ctx,
            std::format(
                R"((schema widths :header "Widths.h" (integer-scalar Index :signed false :bit-width {})))",
                width))};
        auto const& store{ctx.declarations};
        auto const scalar{
            store.items(store.normal_modules.declarations[manifest.modules.front()]).front()};
        ASSERT_TRUE(store.integer_scalars.bit_width[scalar]);
        EXPECT_EQ(store.integer_scalars.bit_width[scalar]->get(), width);
    }
}

TEST(Validation, RejectsOutOfRangeCppLiteralsBeforeLowering) {
    for (auto member :
         {"(member number double :default -9223372036854775809)",
          "(function run void (parameter number double :default -9223372036854775809))"}) {
        TestContext ctx;
        auto const manifest{parse_ok(
            ctx,
            std::format(
                R"((schema values :header "Values.h" (record Sample {} (projections (cpp)))))",
                member))};
        auto const graph{schema::resolve_type_graph(ctx.diagnostics, manifest)};
        ASSERT_FALSE(graph);
        EXPECT_EQ(ctx.diagnostics.kind(graph.error()),
                  DiagnosticKind::cpp_initializer_is_below_int64_min);
    }
}

TEST(Validation, EnumStringTablesRequireKnownUniqueCodes) {
    TestContext ctx;
    auto render = [&](std::string_view values) {
        auto const source{std::format("(schema test :header \"Test.h\" :source \"Test.cpp\" "
                                      "(enum State :helpers (to-string) {} (projections (cpp))))",
                                      values)};
        auto parsed{parse_test_manifest(ctx, source)};
        if (!parsed) {
            return ioj::err<ErrorOr<std::vector<GeneratedFile>>>(parsed.error());
        }
        return render_test_manifest(ctx, *parsed);
    };
    EXPECT_TRUE(render("(value First :value -1) (value Second :value 2)"));
    EXPECT_TRUE(render("(value First :value 3) (value Second :value 7)"));

    auto const failure_result{render("(value First :value 0) (value Second :value 0)")};
    ASSERT_FALSE(failure_result);
    auto const message{ctx.diagnostics.message(failure_result.error())};
    EXPECT_NE(message.find("known, unique codes"), std::string_view::npos);
    EXPECT_FALSE(render("(value First :value \"external_code\")"));
}

TEST(Validation, FunctionQualifiersAreSharedByRecordsAndAllSoaReceivers) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& functions_schemas{declarations.functions};
    auto& type_refs{declarations.type_refs};
    auto& normal_modules{declarations.normal_modules};
    auto& records{declarations.records};
    auto& soas{declarations.soas};
    auto& strings{ctx.strings};
    auto make_function = [&] {
        auto const function{functions_schemas.append()};
        functions_schemas.name[function] = strings.intern("read");
        functions_schemas.return_type[function] = make_test_type_ref(ctx, "int");
        functions_schemas.body_lines[function] =
            declarations.range<lispb::StringId>({strings.intern("return 7;")});
        functions_schemas.is_const[function] = true;
        functions_schemas.is_constexpr[function] = true;
        functions_schemas.is_nodiscard[function] = true;
        return function;
    };
    auto check = [&](lispb::FunctionSchemaId const& function, std::string_view const diagnostic) {
        for (int receiver{}; receiver < 4; ++receiver) {
            SCOPED_TRACE(receiver);
            SCOPED_TRACE(diagnostic);
            auto module{valid_soa_module(ctx)};
            if (receiver == 0) {
                normal_modules.declarations[module] = declarations.range<lispb::DeclarationHandle>(
                    {append_test_row(records, [&](auto const new_records) {
                        records.cpp_projection[new_records] = true;
                        records.name[new_records] = strings.intern("Record");
                        records.functions[new_records] =
                            declarations.range<lispb::FunctionSchemaId>({function});
                    })});
            } else {
                {
                    auto const soa{first_item(declarations, normal_modules.declarations[module])};

                    auto const soa_row{soas.index(soa)};
                    auto& functions{receiver == 1   ? soas.functions[soa_row]
                                    : receiver == 2 ? soas.const_view_functions[soa_row]
                                                    : soas.mutable_view_functions[soa_row]};
                    functions = declarations.range<FunctionSchemaId>({function});
                }
            }
            auto const manifest{manifest_with(ctx, module)};
            if (diagnostic.empty()) {
                EXPECT_TRUE(lispb::schema::resolve_type_graph(ctx.diagnostics, manifest));
            } else {
                auto const failure_result{
                    lispb::schema::resolve_type_graph(ctx.diagnostics, manifest)};
                ASSERT_FALSE(failure_result);
                auto const message{ctx.diagnostics.message(failure_result.error())};
                EXPECT_TRUE(message.contains(diagnostic)) << message;
            }
        }
    };
    check(make_function(), "");
    auto function{make_function()};
    functions_schemas.body_lines[functions_schemas.index(function)] = {};
    check(function, "constexpr function requires a generated header body");
    function = make_function();
    functions_schemas.definition_in_source[functions_schemas.index(function)] = true;
    check(function, "constexpr function requires a generated header body");
    function = make_function();
    functions_schemas.return_type[functions_schemas.index(function)] =
        make_test_type_ref(ctx, "void");
    functions_schemas.body_lines[functions_schemas.index(function)] =
        declarations.range<lispb::StringId>({strings.intern("return;")});
    check(function, "nodiscard function must not return void");
    functions_schemas.return_type[functions_schemas.index(function)] =
        make_test_type_ref(ctx, "auto");
    functions_schemas.trailing_return_type[functions_schemas.index(function)] =
        make_test_type_ref(ctx, "void");
    check(function, "nodiscard function must not return void");
    function = make_function();
    functions_schemas.is_static[functions_schemas.index(function)] = true;
    check(function, "must not be both static and const");
    function = make_function();
    functions_schemas.is_constexpr[functions_schemas.index(function)] = false;
    functions_schemas.is_inline[functions_schemas.index(function)] = true;
    functions_schemas.definition_in_source[functions_schemas.index(function)] = true;
    check(function, "must not be both inline and defined in the source");
    functions_schemas.is_inline[functions_schemas.index(function)] = false;
    functions_schemas.template_parameters[functions_schemas.index(function)] =
        strings.intern("typename T");
    check(function, "function templates must be defined in the header");

    function = make_function();
    functions_schemas.return_type[functions_schemas.index(function)] =
        append_test_row(type_refs, [&](auto const new_type_refs) {
            type_refs.name[new_type_refs] = strings.intern("void");
            type_refs.suffix[new_type_refs] = strings.intern("*");
        });
    functions_schemas.body_lines[functions_schemas.index(function)] =
        declarations.range<lispb::StringId>({strings.intern("return nullptr;")});
    check(function, "");
    functions_schemas.return_type[functions_schemas.index(function)] =
        make_test_type_ref(ctx, "auto");
    functions_schemas.trailing_return_type[functions_schemas.index(function)] =
        append_test_row(type_refs, [&](auto const new_type_refs) {
            type_refs.name[new_type_refs] = strings.intern("void");
            type_refs.suffix[new_type_refs] = strings.intern("*");
        });
    check(function, "");
    functions_schemas.is_constexpr[functions_schemas.index(function)] = false;
    functions_schemas.body_lines[functions_schemas.index(function)] = {};
    check(function, "");
}

auto valid_mask_soa_module(TestContext& ctx) -> lispb::ModuleHandle {
    return parse_ok(ctx, R"(
(schema soa :header "Soa.h" :source "Soa.cpp"
  (table FData :field-mask-name FFieldMask :field-enum-name EField
    (column masks FFieldMask)
    (column values int32 :mask-field true)))
)")
        .modules.front();
}

auto valid_facade_module(TestContext& ctx) -> lispb::ModuleHandle {
    return parse_ok(ctx, R"(
(schema facade :header "Facade.h"
  (facade FFacade FTarget target
    (method reset void)))
)")
        .modules.front();
}

auto normal_module(TestContext& ctx,
                   std::vector<DeclarationHandle> const& declarations,
                   std::optional<std::string_view> source = std::nullopt) -> lispb::ModuleHandle {
    auto& strings{ctx.strings};
    auto& modules{ctx.declarations.normal_modules};
    auto& settings{ctx.declarations.module_settings_store};
    auto const module{modules.append()};
    auto const module_row{modules.index(module)};
    auto const config{settings.append()};
    auto const settings_row{settings.index(config)};
    settings.name[settings_row] = strings.intern("mixed");
    settings.header[settings_row] = strings.intern("Mixed.h");
    settings.source[settings_row] = source ? std::optional{strings.intern(*source)} : std::nullopt;
    modules.settings[module_row] = config;
    modules.declarations[module_row] = ctx.declarations.range(declarations);
    return module;
}

auto plain_soa(TestContext& ctx, std::string name = "Data") -> lispb::DeclarationHandle {
    auto& declarations{ctx.declarations};
    auto& soas{declarations.soas};
    auto& soa_members{declarations.soa_members};
    auto& strings{ctx.strings};
    return append_test_row(soas, [&](auto const new_soas) {
        soas.name[new_soas] = strings.intern(std::move(name));
        soas.members[new_soas] = declarations.range<lispb::SoaMemberId>(
            {append_test_row(soa_members, [&](auto const new_soa_members) {
                soa_members.name[new_soa_members] = strings.intern("values");
                soa_members.type[new_soa_members] = make_test_type_ref(ctx, "int32");
            })});
    });
}

auto valid_enum_module(TestContext& ctx) -> ModuleHandle {
    return parse_ok(ctx, R"(
      (schema enums :header "Enums.h" :source "Enums.cpp"
        (enum EMode
          (value Value) (projections (cpp))))
    )")
        .modules.front();
}

auto enum_module_with_helpers(TestContext& ctx) -> ModuleHandle {
    return parse_ok(ctx, R"(
      (schema native_enums :header "NativeEnums.h" :namespace project
        (enum NativeMode
          (value Idle :value 0 :serialized-name "idle") (projections (cpp))))
    )")
        .modules.front();
}

auto valid_integer_scalar_module(TestContext& ctx) -> lispb::ModuleHandle {
    return parse_ok(ctx, R"(
(schema scalars :header "Scalars.h"
  (integer-scalar DamageReason :signed false :minimum 0 :maximum 10
    (code Unknown :value 0)
    (code Invalid :value 15 :sentinel true)))
)")
        .modules.front();
}

TEST(Validation, RejectsInvalidEnumDefinitions) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& enums{declarations.enums};
    auto& enumerators{declarations.enumerators};
    auto& strings{ctx.strings};
    auto module{valid_enum_module(ctx)};
    enums.values[first_item(declarations, normal_modules.declarations[module])] = {};

    expect_invalid_module(ctx, module);

    module = valid_enum_module(ctx);
    {
        auto const row_0{first_item(declarations, normal_modules.declarations[module])};

        enums.values[row_0] = [&] {
            auto const original_items{declarations.items(enums.values[row_0])};
            auto rows{std::vector(original_items.begin(), original_items.end())};
            rows.push_back(append_test_row(enumerators, [&](auto const new_enumerators) {
                enumerators.name[new_enumerators] = strings.intern("Value");
            }));
            return declarations.range(rows);
        }();
    }
    expect_invalid_module(ctx, module);

    module = valid_enum_module(ctx);
    enumerators.name[first_item(
        declarations,
        enums.values[first_item(declarations, normal_modules.declarations[module])])] =
        strings.intern("bad-name");

    expect_invalid_module(ctx, module);
}

struct EnumValueCase {
    std::string_view name;
    lispb::SignedMagnitude initializer;
};

struct EnumDomainCase {
    char const* name;
    std::optional<std::uint8_t> bit_width;
    schema::EnumSignedness signedness;
    std::vector<EnumValueCase> values;
    std::string_view expected_type;
};

using EnumDomainValidation = testing::TestWithParam<EnumDomainCase>;

TEST_P(EnumDomainValidation, AppliesWidthAndSignednessToKnownValues) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& modules{declarations.normal_modules};
    auto& enums{declarations.enums};
    auto& enumerators{declarations.enumerators};
    auto& strings{ctx.strings};
    auto const& test_case{GetParam()};
    auto const module{valid_enum_module(ctx)};
    {
        auto const enumeration{first_item(declarations, modules.declarations[module])};

        enums.bit_width[enumeration] =
            test_case.bit_width.transform([](auto width) { return BitWidth::make(width); });
        enums.signedness[enumeration] = test_case.signedness;
        if (!test_case.values.empty()) {
            std::vector<EnumeratorId> values;
            for (auto const& [name, initializer] : test_case.values) {
                auto const value{enumerators.append()};
                enumerators.name[value] = strings.intern(name);
                enumerators.initializer[value] = initializer;
                values.push_back(value);
            }
            enums.values[enumeration] = declarations.range(values);
        }
    }

    if (test_case.expected_type.empty()) {
        expect_invalid_module(ctx, module);
        return;
    }

    auto const files{render_ok(ctx, manifest_with(ctx, module))};
    ASSERT_FALSE(files.empty());
    EXPECT_TRUE(files.front().content.contains(
        std::format("using EModeUnderlying = {};", test_case.expected_type)));
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         EnumDomainValidation,
                         testing::Values(EnumDomainCase{"InsufficientUnsignedWidth",
                                                        2,
                                                        schema::EnumSignedness::unspecified,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        {}},
                                         EnumDomainCase{"SufficientUnsignedWidth",
                                                        3,
                                                        schema::EnumSignedness::unspecified,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        "std::uint8_t"},
                                         EnumDomainCase{"NegativeUnsignedValue",
                                                        std::nullopt,
                                                        schema::EnumSignedness::unsigned_,
                                                        {{"Negative", -1}, {"Positive", 1}},
                                                        {}},
                                         EnumDomainCase{"InsufficientSignedWidth",
                                                        3,
                                                        schema::EnumSignedness::signed_,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        {}},
                                         EnumDomainCase{"SufficientSignedWidth",
                                                        4,
                                                        schema::EnumSignedness::signed_,
                                                        {{"Zero", 0}, {"Seven", 7}},
                                                        "std::int8_t"},
                                         EnumDomainCase{"ByteLimit",
                                                        std::nullopt,
                                                        schema::EnumSignedness::unspecified,
                                                        {{"Maximum", 255}},
                                                        "std::uint8_t"},
                                         EnumDomainCase{"AboveByteLimit",
                                                        std::nullopt,
                                                        schema::EnumSignedness::unspecified,
                                                        {{"Maximum", 256}},
                                                        "std::uint16_t"},
                                         EnumDomainCase{"SignedByteLimits",
                                                        std::nullopt,
                                                        schema::EnumSignedness::unspecified,
                                                        {{"Minimum", -128}, {"Maximum", 127}},
                                                        "std::int8_t"},
                                         EnumDomainCase{"AboveSignedByteLimit",
                                                        std::nullopt,
                                                        schema::EnumSignedness::unspecified,
                                                        {{"Minimum", -128}, {"Maximum", 128}},
                                                        "std::int16_t"}),
                         [](testing::TestParamInfo<EnumDomainCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsInvalidIntegerScalarDomainsAndNamedCodes) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& integer_scalars{declarations.integer_scalars};
    auto& packed_named_codes{declarations.packed_named_codes};
    auto& strings{ctx.strings};
    auto module{valid_integer_scalar_module(ctx)};
    integer_scalars.bit_width[first_item(declarations, normal_modules.declarations[module])] =
        BitWidth::make(3);

    expect_invalid_module(ctx, module);

    module = valid_integer_scalar_module(ctx);
    integer_scalars.minimum_value[first_item(declarations, normal_modules.declarations[module])] =
        -1;

    expect_invalid_module(ctx, module);

    module = valid_integer_scalar_module(ctx);
    packed_named_codes.value[declarations.items(integer_scalars.named_codes[first_item(
        declarations, normal_modules.declarations[module])])[1]] = 10;

    expect_invalid_module(ctx, module);

    module = valid_integer_scalar_module(ctx);
    packed_named_codes.value[declarations.items(integer_scalars.named_codes[first_item(
        declarations, normal_modules.declarations[module])])[0]] = 11;

    expect_invalid_module(ctx, module);

    module = valid_integer_scalar_module(ctx);
    packed_named_codes.name[declarations.items(integer_scalars.named_codes[first_item(
        declarations, normal_modules.declarations[module])])[1]] = strings.intern("Unknown");

    expect_invalid_module(ctx, module);

    module = valid_integer_scalar_module(ctx);
    packed_named_codes.value[declarations.items(integer_scalars.named_codes[first_item(
        declarations, normal_modules.declarations[module])])[1]] = 0;

    expect_invalid_module(ctx, module);

    module = valid_integer_scalar_module(ctx);
    declarations.module_settings_store.source[normal_modules.settings[module]] =
        strings.intern("Scalars.cpp");

    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));

    module = valid_integer_scalar_module(ctx);
    auto const lowered{lower_ok(ctx, manifest_with(ctx, module))};
    EXPECT_TRUE(lowered.empty());
    EXPECT_TRUE(render_modules(ctx.diagnostics, ctx.ir, lowered).value().empty());
}

TEST(Validation, LogicalScalarNeedsNoCppProjectionOrNamedCodes) {
    TestContext ctx;
    EXPECT_TRUE(schema::resolve_type_graph(ctx.diagnostics, parse_ok(ctx, R"(
      (schema values
        (integer-scalar Index :bit-width 24)
        (integer-scalar Delta :bit-width 16 :signed true)
        (integer-scalar Health :bit-width 8 :minimum 0 :maximum 100))
    )")));
}

TEST(Validation, EmptyEditableModulesDoNotEmitCppWithoutDeclarations) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& module_settings_store{declarations.module_settings_store};
    auto& normal_modules{declarations.normal_modules};
    auto& strings{ctx.strings};
    auto settings = [&](std::string const& name) {
        return append_test_row(module_settings_store, [&](auto const new_module_settings_store) {
            module_settings_store.name[new_module_settings_store] = strings.intern(name);
            module_settings_store.header[new_module_settings_store] = strings.intern(name + ".h");
        });
    };
    auto module{append_test_row(normal_modules, [&](auto const new_normal_modules) {
        normal_modules.settings[new_normal_modules] = settings("empty");
    })};
    EXPECT_TRUE(render_modules(ctx.diagnostics, ctx.ir, lower_ok(ctx, manifest_with(ctx, module))));
    module_settings_store.source[normal_modules.settings[module]] = strings.intern("empty.cpp");

    EXPECT_EQ(render_modules(ctx.diagnostics, ctx.ir, lower_ok(ctx, manifest_with(ctx, module)))
                  .value()
                  .size(),
              0U);
}

TEST(Validation, ValidatesMemberRelationshipUnits) {
    struct Case {
        lispb::LanguageKeyword kind;
        std::optional<lispb::LanguageKeyword> unit;
        char const* diagnostic;
    };
    for (auto const soa : {false, true}) {
        for (auto const test :
             {Case{lispb::LanguageKeyword::references, std::nullopt, ""},
              Case{lispb::LanguageKeyword::offset_into, std::nullopt, "requires an explicit unit"},
              Case{lispb::LanguageKeyword::references,
                   lispb::LanguageKeyword::elements,
                   "unit is only valid for 'offset_into'"},
              Case{lispb::LanguageKeyword::offset_into, lispb::LanguageKeyword::bytes, ""}}) {
            SCOPED_TRACE(soa);
            SCOPED_TRACE(test.diagnostic);
            TestContext ctx;
            auto manifest{parse_ok(ctx,
                                   soa ? R"(
              (schema values :header "Values.h"
                (table Target (column values std::uint32_t))
                (table User (column values std::uint32_t)))
            )"
                                       : R"(
              (schema values :header "Values.h"
                (record Target (member value std::uint32_t) (projections (cpp)))
                (record User (member value std::uint32_t) (projections (cpp))))
            )")};
            auto& declarations{ctx.declarations};
            auto const module{manifest.modules.front()};
            auto const owner{
                declarations.items(declarations.normal_modules.declarations[module])[1]};
            auto const relation{declarations.semantic_relations.append()};
            declarations.semantic_relations.kind[relation] = test.kind;
            declarations.semantic_relations.unit[relation] = test.unit;
            declarations.semantic_relations.target[relation] = make_test_type_ref(ctx, "Target");
            if (soa) {
                auto const member{first_item(declarations, declarations.soas.members[owner])};
                declarations.soa_members.relationship[member] = relation;
            } else {
                auto const member{first_item(declarations, declarations.records.members[owner])};
                declarations.child_occurrences.relationship[member] = relation;
            }
            if (std::string_view{test.diagnostic}.empty()) {
                EXPECT_TRUE(lower_test_manifest(ctx, manifest));
            } else {
                expect_invalid_module(ctx, module, test.diagnostic);
            }
        }
    }
}

TEST(Validation, RequiresUnsignedIndexCountAndOffsetIntegerScalars) {
    struct Case {
        lispb::LanguageKeyword kind;
        bool signedness;
        std::optional<lispb::LanguageKeyword> unit;
        char const* diagnostic;
    };
    for (auto const test :
         {Case{lispb::LanguageKeyword::index_into,
               true,
               std::nullopt,
               "requires an unsigned integer scalar"},
          Case{lispb::LanguageKeyword::count_of,
               true,
               std::nullopt,
               "requires an unsigned integer scalar"},
          Case{lispb::LanguageKeyword::offset_into,
               true,
               lispb::LanguageKeyword::bytes,
               "requires an unsigned integer scalar"},
          Case{lispb::LanguageKeyword::references, false, std::nullopt, ""},
          Case{lispb::LanguageKeyword::offset_into,
               false,
               std::nullopt,
               "requires an explicit unit"},
          Case{lispb::LanguageKeyword::index_into,
               false,
               lispb::LanguageKeyword::elements,
               "unit is only valid for 'offset_into'"},
          Case{lispb::LanguageKeyword::offset_into, false, lispb::LanguageKeyword::bytes, ""}}) {
        SCOPED_TRACE(test.diagnostic);
        TestContext ctx;
        auto const module{valid_integer_scalar_module(ctx)};
        auto& declarations{ctx.declarations};
        auto& scalars{declarations.integer_scalars};
        auto const scalar{
            first_item(declarations, declarations.normal_modules.declarations[module])};
        if (test.signedness) {
            scalars.signedness[scalar] = true;
            scalars.minimum_value[scalar] = -10;
            scalars.maximum_value[scalar] = 10;
            scalars.named_codes[scalar] = {};
        }
        auto const relation{declarations.semantic_relations.append()};
        declarations.semantic_relations.kind[relation] = test.kind;
        declarations.semantic_relations.unit[relation] = test.unit;
        declarations.semantic_relations.target[relation] =
            make_test_type_ref(ctx, "@scalars/DamageReason");
        scalars.relationship[scalar] = relation;
        if (std::string_view{test.diagnostic}.empty()) {
            EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));
        } else {
            expect_invalid_module(ctx, module, test.diagnostic);
        }
    }
}

TEST(Validation, ValidatesEnumModuleConfiguration) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& module_settings_store{declarations.module_settings_store};
    auto& strings{ctx.strings};
    auto module{valid_enum_module(ctx)};
    auto settings_row{module_settings_store.index(normal_modules.settings[module])};
    module_settings_store.namespace_name[settings_row] = strings.intern("project");
    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));
    module_settings_store.namespace_name[settings_row] = strings.intern("project::");
    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsInvalidEnumHelpers) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& enums{declarations.enums};
    for (auto const& helpers :
         {std::vector{lispb::LanguageKeyword::traits, lispb::LanguageKeyword::traits},
          std::vector{static_cast<lispb::LanguageKeyword>(999)},
          std::vector{lispb::LanguageKeyword::to_serialized_string},
          std::vector{lispb::LanguageKeyword::try_parse_serialized}}) {
        auto invalid{enum_module_with_helpers(ctx)};
        enums.helpers[first_item(declarations, normal_modules.declarations[invalid])] =
            declarations.range<lispb::LanguageKeyword>(helpers);

        declarations.enumerators
            .serialized_name[first_item(
                declarations,
                enums.values[first_item(declarations, normal_modules.declarations[invalid])])]
            .reset();

        EXPECT_FALSE(lower_test_manifest(ctx, manifest_with(ctx, invalid)));
    }
}

TEST(Validation, RejectsIncompleteOrAmbiguousSerializedEnumNames) {
    for (auto const value : {"(value Other)", "(value Other :serialized-name \"idle\")"}) {
        TestContext ctx;
        auto const source{std::format(R"((schema test :header "Test.h"
            (enum Mode :helpers (try-parse-serialized)
              (value Idle :serialized-name "idle") {} (projections (cpp)))))",
                                      value)};
        auto const parsed{parse_test_manifest(ctx, source)};
        EXPECT_FALSE(parsed && render_test_manifest(ctx, *parsed));
    }
}

TEST(Validation, RejectsEnumArrayIndicesWithoutIndexingSupport) {
    for (auto const index : {"int", "@Key"}) {
        TestContext ctx;
        auto const source{std::format(R"((schema test :header "Test.h"
            (enum Key (value Idle) (projections (cpp)))
            (enum-array Values :index {} :value int (projections (cpp)))))",
                                      index)};
        auto const manifest{parse_ok(ctx, source)};
        EXPECT_FALSE(lower_test_manifest(ctx, manifest)) << index;
    }
}

TEST(Validation, RejectsInvalidEnumArrayDefinitions) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& enums{declarations.enums};
    auto& enumerators{declarations.enumerators};
    auto& strings{ctx.strings};
    auto module{valid_enum_module(ctx)};
    enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

    enumerators.initializer[first_item(
        declarations,
        enums.values[first_item(declarations, normal_modules.declarations[module])])] = 0;

    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));

    for (auto const code : {2, 0, -1}) {
        SCOPED_TRACE(code);
        module = valid_enum_module(ctx);
        enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

        enums.values[first_item(declarations, normal_modules.declarations[module])] =
            declarations.range<lispb::EnumeratorId>(
                {append_test_row(enumerators,
                                 [&](auto const new_enumerators) {
                                     enumerators.name[new_enumerators] = strings.intern("First");
                                     enumerators.initializer[new_enumerators] = 0;
                                 }),
                 append_test_row(enumerators, [&](auto const new_enumerators) {
                     enumerators.name[new_enumerators] = strings.intern("Second");
                     enumerators.initializer[new_enumerators] = code;
                 })});

        expect_invalid_module(ctx, module);
    }

    module = enum_module_with_helpers(ctx);
    enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

    enums.values[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::EnumeratorId>(
            {append_test_row(enumerators,
                             [&](auto const new_enumerators) {
                                 enumerators.name[new_enumerators] = strings.intern("First");
                                 enumerators.initializer[new_enumerators] = 0x0;
                             }),
             append_test_row(enumerators, [&](auto const new_enumerators) {
                 enumerators.name[new_enumerators] = strings.intern("Second");
                 enumerators.initializer[new_enumerators] = 1;
             })});

    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));

    module = valid_enum_module(ctx);
    enums.count[first_item(declarations, normal_modules.declarations[module])] =
        strings.intern("Value");

    expect_invalid_module(ctx, module);

    module = valid_enum_module(ctx);
    enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

    enums.count[first_item(declarations, normal_modules.declarations[module])] =
        strings.intern("Missing");

    expect_invalid_module(ctx, module);

    module = valid_enum_module(ctx);
    enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

    {
        auto const row_0{first_item(declarations, normal_modules.declarations[module])};

        enums.values[row_0] = [&] {
            auto const original_items{declarations.items(enums.values[row_0])};
            auto rows{std::vector(original_items.begin(), original_items.end())};
            rows.push_back(append_test_row(enumerators, [&](auto const new_enumerators) {
                enumerators.name[new_enumerators] = strings.intern("COUNT");
                enumerators.initializer[new_enumerators] = std::nullopt;
                enumerators.display_name[new_enumerators] = std::nullopt;
            }));
            return declarations.range(rows);
        }();
    }
    {
        auto const row_0{first_item(declarations, normal_modules.declarations[module])};

        enums.values[row_0] = [&] {
            auto const original_items{declarations.items(enums.values[row_0])};
            auto rows{std::vector(original_items.begin(), original_items.end())};
            rows.push_back(append_test_row(enumerators, [&](auto const new_enumerators) {
                enumerators.name[new_enumerators] = strings.intern("After");
            }));
            return declarations.range(rows);
        }();
    }
    enums.count[first_item(declarations, normal_modules.declarations[module])] =
        strings.intern("COUNT");

    expect_invalid_module(ctx, module);

    module = valid_enum_module(ctx);
    enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

    {
        auto const row_0{first_item(declarations, normal_modules.declarations[module])};

        enums.values[row_0] = [&] {
            auto const original_items{declarations.items(enums.values[row_0])};
            auto rows{std::vector(original_items.begin(), original_items.end())};
            rows.push_back(append_test_row(enumerators, [&](auto const new_enumerators) {
                enumerators.name[new_enumerators] = strings.intern("COUNT");
            }));
            return declarations.range(rows);
        }();
    }
    enums.count[first_item(declarations, normal_modules.declarations[module])] =
        strings.intern("COUNT");

    expect_invalid_module(ctx, module);

    module = valid_enum_module(ctx);
    enums.enum_array[first_item(declarations, normal_modules.declarations[module])] = true;

    enums.values[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::EnumeratorId>(
            {append_test_row(enumerators, [&](auto const new_enumerators) {
                enumerators.name[new_enumerators] = strings.intern("COUNT");
                enumerators.initializer[new_enumerators] = std::nullopt;
                enumerators.display_name[new_enumerators] = std::nullopt;
            })});

    enums.count[first_item(declarations, normal_modules.declarations[module])] =
        strings.intern("COUNT");

    expect_invalid_module(ctx, module);
}

TEST(Validation, RequiresKnownSemanticFactsWhenEnumBackingIsDerived) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& enums{declarations.enums};
    auto& enumerators{declarations.enumerators};
    auto& strings{ctx.strings};
    auto module{enum_module_with_helpers(ctx)};
    {
        auto const row_0{first_item(declarations, normal_modules.declarations[module])};

        enums.values[row_0] = [&] {
            auto const original_items{declarations.items(enums.values[row_0])};
            auto rows{std::vector(original_items.begin(), original_items.end())};
            rows.push_back(append_test_row(enumerators, [&](auto const new_enumerators) {
                enumerators.name[new_enumerators] = strings.intern("Active");
            }));
            return declarations.range(rows);
        }();
    }

    enums.bit_width[first_item(declarations, normal_modules.declarations[module])] =
        BitWidth::make(12);

    enums.signedness[first_item(declarations, normal_modules.declarations[module])] =
        schema::EnumSignedness::unsigned_;

    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));
    enumerators.initializer[first_item(
        declarations,
        enums.values[first_item(declarations, normal_modules.declarations[module])])] =
        std::numeric_limits<std::uint64_t>::max();

    auto const enumeration{first_item(declarations, normal_modules.declarations[module])};
    enumerators.initializer[declarations.items(enums.values[enumeration]).back()].reset();
    enums.bit_width[first_item(declarations, normal_modules.declarations[module])].reset();

    enums.signedness[first_item(declarations, normal_modules.declarations[module])] =
        schema::EnumSignedness::unspecified;

    EXPECT_FALSE(lower_test_manifest(ctx, manifest_with(ctx, module)));
}

TEST(Validation, RejectsEmptyModuleOutputs) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& settings{declarations.module_settings_store};
    auto const module{valid_soa_module(ctx)};
    auto const row{settings.index(normal_modules.settings[module])};
    settings.header[row] = {};

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsEmptyNamespace) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& settings{declarations.module_settings_store};
    auto const module{valid_soa_module(ctx)};
    auto const row{settings.index(declarations.normal_modules.settings[module])};
    settings.namespace_name[row] = ctx.strings.intern("");

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsDuplicateModuleNames) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& settings{declarations.module_settings_store};
    auto& strings{ctx.strings};
    auto const first{valid_soa_module(ctx)};
    auto const second{valid_soa_module(ctx)};
    auto const row{settings.index(normal_modules.settings[second])};
    settings.header[row] = strings.intern("Other.h");
    settings.source[row] = strings.intern("Other.cpp");
    lispb::Manifest const manifest{
        manifest_schema_version, make_test_registry(ctx), declarations, {first, second}};

    EXPECT_FALSE(lower_test_manifest(ctx, manifest));
}

TEST(Validation, RejectsInvalidTypeDependencySpellings) {
    TestContext ctx;
    auto empty_header{ctx.cpp_types.intern("FValue", {ctx.cpp_types.dependency("FValue", "")})};
    EXPECT_FALSE(lower_test_manifest(
        ctx, manifest_with(ctx, valid_soa_module(ctx), {{"value", empty_header}})));
}

TEST(Validation, RejectsDuplicateSoaMembers) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& soas{declarations.soas};
    auto& soa_members{declarations.soa_members};
    auto& strings{ctx.strings};
    auto module{valid_soa_module(ctx)};
    {
        auto const row_0{first_item(declarations, normal_modules.declarations[module])};

        soas.members[row_0] = [&] {
            auto const original_items{declarations.items(soas.members[row_0])};
            auto rows{std::vector(original_items.begin(), original_items.end())};
            rows.push_back(append_test_row(soa_members, [&](auto const new_soa_members) {
                soa_members.name[new_soa_members] = strings.intern("values");
                soa_members.type[new_soa_members] = make_test_type_ref(ctx, "float");
            }));
            return declarations.range(rows);
        }();
    }

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsIncompleteSoaFieldMaskDeclarations) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& soas{declarations.soas};
    auto module{valid_mask_soa_module(ctx)};
    soas.field_enum_name[first_item(declarations, normal_modules.declarations[module])].reset();

    expect_invalid_module(ctx, module);

    module = valid_mask_soa_module(ctx);
    soas.field_mask_name[first_item(declarations, normal_modules.declarations[module])].reset();

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsInvalidSoaFieldMaskMembers) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& soas{declarations.soas};
    auto& soa_members{declarations.soa_members};
    auto module{valid_mask_soa_module(ctx)};
    soa_members.type[first_item(
        declarations,
        soas.members[first_item(declarations, normal_modules.declarations[module])])] =
        make_test_type_ref(ctx, "uint8");

    expect_invalid_module(ctx, module);

    module = valid_mask_soa_module(ctx);
    auto const soa{first_item(declarations, normal_modules.declarations[module])};
    soa_members.mask_field[declarations.items(soas.members[soa]).back()] = false;
    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soa_members.mask_field[first_item(
        declarations,
        soas.members[first_item(declarations, normal_modules.declarations[module])])] = true;

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsInvalidSoaMaskDimensions) {
    auto check = [](std::string_view dimensions, std::string_view diagnostic) {
        TestContext ctx;
        auto const manifest{parse_ok(ctx,
                                     std::format(R"(
            (schema soa :header "Soa.h" :source "Soa.cpp"
              (table FData :field-mask-name FFieldMask :field-enum-name EField
                (column masks FFieldMask)
                (column values int32 :mask-field true :mask-dimensions {}))))",
                                                 dimensions))};
        expect_invalid_module(ctx, manifest.modules.front(), diagnostic);
    };
    check(R"(((field_index "4") (field_index "2")))", "duplicate dimension names");
    check(R"(((field-index "4")))", "must be a C++ identifier");
}

struct InvalidSchemaTextCase {
    char const* name;
    std::string_view value;
};

using InvalidSoaMemberName = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(InvalidSoaMemberName, RejectsReservedNamesAndGeneratedApiCollisions) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto const module{valid_soa_module(ctx)};
    auto const soa{declarations.items(declarations.normal_modules.declarations[module]).front()};
    auto const member{declarations.items(declarations.soas.members[soa]).front()};
    declarations.soa_members.name[member] = ctx.strings.intern(GetParam().value);

    expect_invalid_module(ctx, module);
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         InvalidSoaMemberName,
                         testing::Values(InvalidSchemaTextCase{"Keyword", "class"},
                                         InvalidSchemaTextCase{"DoubleUnderscore", "__generated"},
                                         InvalidSchemaTextCase{"ReservedPrefix", "_Reserved"},
                                         InvalidSchemaTextCase{"Num", "num"},
                                         InvalidSchemaTextCase{"Reset", "reset"},
                                         InvalidSchemaTextCase{"CopyElement", "copy_element"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsUnknownSoaTypeReferences) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& soas{declarations.soas};
    auto module{valid_soa_module(ctx)};
    declarations.soa_members.type[first_item(
        declarations,
        soas.members[first_item(declarations, normal_modules.declarations[module])])] =
        make_test_type_ref(ctx, "@missing");

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsCollidingGeneratedSoaTypeNames) {
    TestContext ctx;
    auto const manifest{parse_ok(ctx, R"(
      (schema soa :header "Soa.h" :source "Soa.cpp"
        (table FData (column values int32))
        (table F_Data (column values int32))))")};
    expect_invalid_module(ctx, manifest.modules.front());
}

TEST(Validation, RejectsReservedSoaNamespaceNames) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto module{valid_soa_module(ctx)};
    declarations.soas.name[first_item(declarations, normal_modules.declarations[module])] =
        ctx.strings.intern("Class");

    expect_invalid_module(ctx, module);
}

using BlankSoaUsingDeclaration = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(BlankSoaUsingDeclaration, RejectsBlankDeclarations) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto const module{valid_soa_module(ctx)};
    auto const soa{declarations.items(declarations.normal_modules.declarations[module]).front()};
    declarations.soas.using_declarations[soa] =
        declarations.range<StringId>({ctx.strings.intern(GetParam().value)});

    expect_invalid_module(ctx, module);
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         BlankSoaUsingDeclaration,
                         testing::Values(InvalidSchemaTextCase{"Empty", ""},
                                         InvalidSchemaTextCase{"Whitespace", " \t\r\n"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsUnknownCustomSoaDependencies) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& soas{declarations.soas};
    auto& functions_schemas{declarations.functions};

    auto& strings{ctx.strings};
    auto module{valid_soa_module(ctx)};
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("reset_values");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.dependencies[new_functions] =
                    declarations.range<lispb::StringId>({strings.intern("missing")});
            })});

    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("reset_values");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.dependencies[new_functions] =
                    declarations.range<lispb::StringId>({strings.intern(" \t")});
            })});

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsInvalidCustomSoaFunctionDefinitions) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& soas{declarations.soas};
    auto& functions_schemas{declarations.functions};

    auto& strings{ctx.strings};
    auto module{valid_soa_module(ctx)};
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("class");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.is_inline[new_functions] = true;
            })});

    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("update");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.is_inline[new_functions] = true;
                functions_schemas.definition_in_source[new_functions] = true;
            })});

    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("invalid_static_const");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.is_const[new_functions] = true;
                functions_schemas.is_static[new_functions] = true;
            })});

    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("invalid_trailing_return");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.trailing_return_type[new_functions] =
                    make_test_type_ref(ctx, "int32");
            })});

    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("invalid_template");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.template_parameters[new_functions] = strings.intern(" \t");
            })});

    expect_invalid_module(ctx, module);

    module = valid_soa_module(ctx);
    soas.functions[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FunctionSchemaId>(
            {append_test_row(functions_schemas, [&](auto const new_functions) {
                functions_schemas.name[new_functions] = strings.intern("invalid_requires");
                functions_schemas.return_type[new_functions] = make_test_type_ref(ctx, "void");
                functions_schemas.requires_clause[new_functions] = strings.intern(" \t");
            })});

    expect_invalid_module(ctx, module);
}

using SoaFunctionNameCollision = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(SoaFunctionNameCollision, RejectsGeneratedApiAndTypeNames) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto const module{valid_soa_module(ctx)};
    auto const soa{declarations.items(declarations.normal_modules.declarations[module]).front()};
    auto& functions{declarations.functions};
    auto const function{functions.append()};
    functions.name[function] = ctx.strings.intern(GetParam().value);
    functions.return_type[function] = make_test_type_ref(ctx, "void");
    functions.is_inline[function] = true;
    declarations.soas.functions[soa] = declarations.range<FunctionSchemaId>({function});

    expect_invalid_module(ctx, module);
}

INSTANTIATE_TEST_SUITE_P(Validation,
                         SoaFunctionNameCollision,
                         testing::Values(InvalidSchemaTextCase{"Sort", "sort"},
                                         InvalidSchemaTextCase{"GetView", "view"},
                                         InvalidSchemaTextCase{"TypeName", "FData"}),
                         [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) {
                             return info.param.name;
                         });

TEST(Validation, RejectsOutOfLineFacadesWithoutSourceOutput) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto module{valid_facade_module(ctx)};
    declarations.facades
        .definitions_in_source[first_item(declarations, normal_modules.declarations[module])] =
        true;

    expect_invalid_module(ctx, module);
}

TEST(Validation, AllowsInlineFacadesInModulesWithSourceOutput) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto module{valid_facade_module(ctx)};
    declarations.module_settings_store.source[normal_modules.settings[module]] =
        ctx.strings.intern("Facade.cpp");

    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));
}

TEST(Validation, RejectsFacadeMethodsCollidingWithBind) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules{declarations.normal_modules};
    auto& facade_methods{declarations.facade_methods};

    auto& parameters_schemas{declarations.parameters};
    auto& strings{ctx.strings};
    auto module{valid_facade_module(ctx)};
    declarations.facades.methods[first_item(declarations, normal_modules.declarations[module])] =
        declarations.range<lispb::FacadeMethodId>(
            {append_test_row(facade_methods, [&](auto const new_facade_methods) {
                facade_methods.name[new_facade_methods] = strings.intern("bind");
                facade_methods.return_type[new_facade_methods] = make_test_type_ref(ctx, "void");
                facade_methods.parameters[new_facade_methods] =
                    declarations.range<lispb::ParameterId>(
                        {append_test_row(parameters_schemas, [&](auto const new_parameters) {
                            parameters_schemas.type[new_parameters] =
                                make_test_type_ref(ctx, "FTarget&");
                            parameters_schemas.name[new_parameters] = strings.intern("target");
                        })});
            })});

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsInvalidFacadeFriendAndMemberCollisions) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& normal_modules_schemas{declarations.normal_modules};
    auto& facades{declarations.facades};
    auto& strings{ctx.strings};
    auto module{valid_facade_module(ctx)};
    EXPECT_FALSE(parse_test_manifest(ctx, R"((schema facade :header "Facade.h"
      (facade FFacade :target FTarget :friend-kind union (method reset void))))"));

    module = valid_facade_module(ctx);
    facades.friends[first_item(
        declarations, normal_modules_schemas.declarations[normal_modules_schemas.index(module)])] =
        declarations.range<lispb::StringId>({strings.intern("class")});

    expect_invalid_module(ctx, module);

    module = valid_facade_module(ctx);
    facades.target_member_name[first_item(
        declarations, normal_modules_schemas.declarations[normal_modules_schemas.index(module)])] =
        strings.intern("bind");

    expect_invalid_module(ctx, module);

    module = valid_facade_module(ctx);
    declarations.facade_methods.name[first_item(
        declarations,
        facades.methods[first_item(
            declarations,
            normal_modules_schemas.declarations[normal_modules_schemas.index(module)])])] =
        facades.target_member_name[declarations
                                       .items(normal_modules_schemas.declarations
                                                  [declarations.normal_modules.index(module)])
                                       .front()];

    expect_invalid_module(ctx, module);
}

TEST(Validation, RejectsInvalidSettingsDefinitions) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto const manifest{parse_ok(ctx, R"(
(schema preferences :header "Preferences.h"
  (record VideoSettings (member vsync bool) (projections (cpp)))
  (record Preferences (member video VideoSettings) (projections (cpp))))
(settings-module settings :header "Settings.h" :source "Settings.cpp"
  :storage Preferences
  (category video "Video")
  (setting vsync "VSync" :category video (control toggle)))
)")};
    auto const module{manifest.modules.back()};
    auto const setting{
        declarations.items(declarations.settings_modules.settings_list[module]).front()};
    auto& settings_schemas{declarations.settings};
    auto& kind{declarations.setting_controls.kind[settings_schemas.control[setting]]};
    settings_schemas.category[setting] = ctx.strings.intern("missing");
    expect_invalid_module(ctx, module);
    settings_schemas.category[setting] = ctx.strings.intern("video");
    kind = lispb::LanguageKeyword::choice;
    expect_invalid_module(ctx, module);
    kind = lispb::LanguageKeyword::custom;
    expect_invalid_module(ctx, module);
}

TEST(Validation, NormalModuleReservesGeneratedNamesAcrossDeclarationKinds) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& enums{declarations.enums};

    auto& enumerators{declarations.enumerators};
    auto& records{declarations.records};
    auto& record_members{declarations.child_occurrences};
    auto& soas{declarations.soas};
    auto& soa_members{declarations.soa_members};
    auto& strings{ctx.strings};
    auto const vector{plain_soa(ctx, "Foo")};
    auto module = normal_module(
        ctx,
        {vector,
         append_test_row(enums,
                         [&](auto const new_enums) {
                             enums.cpp_projection[new_enums] = true;
                             enums.name[new_enums] = strings.intern("foo");
                             enums.values[new_enums] = declarations.range<lispb::EnumeratorId>(
                                 {append_test_row(enumerators, [&](auto const new_enumerators) {
                                     enumerators.name[new_enumerators] = strings.intern("One");
                                 })});
                         })},
        "Mixed.cpp");
    expect_invalid_module(ctx, module);

    module = normal_module(
        ctx,
        {vector,
         append_test_row(
             records,
             [&](auto const new_records) {
                 records.cpp_projection[new_records] = true;
                 records.name[new_records] = strings.intern("foo");
                 records.members[new_records] = declarations.range<lispb::ChildOccurrenceId>(
                     {append_test_row(record_members, [&](auto const new_record_members) {
                         record_members.name[new_record_members] = strings.intern("value");
                         record_members.type[new_record_members] = make_test_type_ref(ctx, "int32");
                     })});
             })},
        "Mixed.cpp");
    expect_invalid_module(ctx, module);

    auto soa = append_test_row(soas, [&](auto const new_soas) {
        soas.name[new_soas] = strings.intern("Data");
        soas.members[new_soas] = declarations.range<lispb::SoaMemberId>(
            {append_test_row(soa_members, [&](auto const new_soa_members) {
                soa_members.name[new_soa_members] = strings.intern("values");
                soa_members.type[new_soa_members] = make_test_type_ref(ctx, "int32");
            })});
    });
    module = normal_module(
        ctx,
        {soa,
         append_test_row(enums,
                         [&](auto const new_enums) {
                             enums.cpp_projection[new_enums] = true;
                             enums.name[new_enums] = strings.intern("data");
                             enums.values[new_enums] = declarations.range<lispb::EnumeratorId>(
                                 {append_test_row(enumerators, [&](auto const new_enumerators) {
                                     enumerators.name[new_enumerators] = strings.intern("One");
                                 })});
                         })},
        "Mixed.cpp");
    expect_invalid_module(ctx, module);

    module = normal_module(
        ctx,
        {append_test_row(enums,
                         [&](auto const new_enums) {
                             enums.cpp_projection[new_enums] = true;
                             enums.name[new_enums] = strings.intern("State");
                             enums.values[new_enums] = declarations.range<lispb::EnumeratorId>(
                                 {append_test_row(enumerators, [&](auto const new_enumerators) {
                                     enumerators.name[new_enumerators] = strings.intern("One");
                                 })});
                         }),
         append_test_row(records, [&](auto const new_records) {
             records.cpp_projection[new_records] = true;
             records.name[new_records] = strings.intern("Snapshot");
             records.members[new_records] = declarations.range<lispb::ChildOccurrenceId>(
                 {append_test_row(record_members, [&](auto const new_record_members) {
                     record_members.name[new_record_members] = strings.intern("value");
                     record_members.type[new_record_members] = make_test_type_ref(ctx, "int32");
                 })});
         })});
    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));
}

TEST(Validation, NormalModuleAppliesSourceRequirementsPerDeclaration) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& facades{declarations.facades};

    auto& facade_methods{declarations.facade_methods};
    auto& strings{ctx.strings};
    auto facade = append_test_row(facades, [&](auto const new_facades) {
        facades.name[new_facades] = strings.intern("InlineFacade");
        facades.target_type[new_facades] = make_test_type_ref(ctx, "int32");
        facades.target_member_name[new_facades] = strings.intern("target");
        facades.methods[new_facades] = declarations.range<lispb::FacadeMethodId>(
            {append_test_row(facade_methods, [&](auto const new_facade_methods) {
                facade_methods.name[new_facade_methods] = strings.intern("reset");
                facade_methods.return_type[new_facade_methods] = make_test_type_ref(ctx, "void");
            })});
    });
    auto module = normal_module(ctx, {facade}, "Mixed.cpp");
    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));

    facades.definitions_in_source[facade] = true;
    module = normal_module(ctx, {facade});
    expect_invalid_module(ctx, module);
}

TEST(Validation, NormalModuleCanMixIndependentEnumApis) {
    TestContext ctx;
    auto& declarations{ctx.declarations};
    auto& enums{declarations.enums};

    auto& enumerators{declarations.enumerators};
    auto& strings{ctx.strings};
    auto module = normal_module(
        ctx,
        {append_test_row(enums,
                         [&](auto const new_enums) {
                             enums.cpp_projection[new_enums] = true;
                             enums.name[new_enums] = strings.intern("NativeMode");
                             enums.values[new_enums] = declarations.range<lispb::EnumeratorId>(
                                 {append_test_row(enumerators, [&](auto const new_enumerators) {
                                     enumerators.name[new_enumerators] = strings.intern("One");
                                 })});
                         }),
         append_test_row(enums, [&](auto const new_enums) {
             enums.cpp_projection[new_enums] = true;
             enums.name[new_enums] = strings.intern("PlainMode");
             enums.values[new_enums] = declarations.range<lispb::EnumeratorId>(
                 {append_test_row(enumerators, [&](auto const new_enumerators) {
                     enumerators.name[new_enumerators] = strings.intern("One");
                 })});
         })});
    EXPECT_TRUE(lower_test_manifest(ctx, manifest_with(ctx, module)));
}

using IncompleteEquivalentType = testing::TestWithParam<InvalidSchemaTextCase>;

TEST_P(IncompleteEquivalentType, RejectsIncompleteMappings) {
    TestContext ctx;
    auto manifest{
        parse_ok(ctx, std::format("(schema test :header \"Test.h\" {})", GetParam().value))};
    EXPECT_FALSE(lower_test_manifest(ctx, std::move(manifest)));
}

INSTANTIATE_TEST_SUITE_P(
    Validation,
    IncompleteEquivalentType,
    testing::Values(
        InvalidSchemaTextCase{"MissingType", "(table Rows (column xs float :equivalent-member x))"},
        InvalidSchemaTextCase{"MissingMember",
                              "(table Rows :equivalent-type Pair (column xs float "
                              ":equivalent-accessor true))"},
        InvalidSchemaTextCase{"UnmappedMember",
                              "(table Rows :equivalent-type Pair (column xs float "
                              ":equivalent-member x) (column ys float))"},
        InvalidSchemaTextCase{"ConstructorWithoutType",
                              "(table Rows :equivalent-constructor make_pair (column xs float))"}),
    [](testing::TestParamInfo<InvalidSchemaTextCase> const& info) { return info.param.name; });

} // namespace
} // namespace lispb::cpp

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
