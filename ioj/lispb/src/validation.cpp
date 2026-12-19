#include "validation.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/identifiers.h>
#include <lispb/declaration_schema.h>
#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/path_utils.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/semantic_model.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::detail {
namespace {

class Validator {
  public:
    cpp::CppExport output;

    Validator(Diagnostics& diagnostics, TypeGraph const& graph, SemanticModel const& semantic)
        : diagnostics_{diagnostics}
        , graph_{graph}
        , semantic_{semantic}
        , strings_{diagnostics.strings()} {}

    auto text(lispb::StringId id) const -> std::string { return std::string{strings_.view(id)}; }

    auto view(lispb::StringId id) const -> std::string_view { return strings_.view(id); }

    auto require_qualified_identifier(lispb::StringId id, std::string const& ctx) -> DiagnosticId {
        return require_qualified_identifier(view(id), ctx);
    }

    auto require_value(std::string_view value, std::string const& ctx) -> DiagnosticId {
        if (value.empty()) {
            return diagnostics_.add<DiagnosticKind::MustNotBeEmpty>({}, ctx);
        }

        return {};
    }

    auto is_generated_storage_member_name(std::string_view const value) -> bool {
        static constexpr std::string_view names[]{
            "allocated_bytes",
            "apply_permutation",
            "capacity",
            "column_at",
            "column_count",
            "column_types",
            "columns",
            "compact_view_for",
            "const_view",
            "copy_element",
            "copy_elements",
            "data",
            "each_column",
            "equivalent_values",
            "generated_set",
            "has_strided_columns",
            "implementation_type",
            "is_empty",
            "left",
            "memory_resource",
            "nested_at",
            "num",
            "physical_pointers",
            "resolve",
            "resolved_view_for",
            "resolved_view_type",
            "right",
            "slice",
            "soa_schema",
            "sort",
            "stable_sort",
            "validate",
            "view",
            "with_columns",
            "writable_equivalent",
        };
        static_assert(std::ranges::is_sorted(names));

        return std::ranges::binary_search(names, value);
    }

    auto is_generated_mutation_name(std::string_view const value) -> bool {
        static constexpr std::string_view names[]{
            "add",
            "add_defaulted",
            "add_uninitialised",
            "append_from",
            "remove_at_swap",
            "reserve",
            "reset",
            "set",
            "set_num",
            "set_num_uninitialised",
        };
        static_assert(std::ranges::is_sorted(names));

        return std::ranges::binary_search(names, value);
    }

    auto reject_generated_name_collision(std::string_view const value, std::string const& ctx)
        -> DiagnosticId {
        if (is_generated_storage_member_name(value) || is_generated_mutation_name(value)) {
            return diagnostics_.add<DiagnosticKind::CollidesWithGeneratedApi>({}, ctx, value);
        }

        return {};
    }

    auto require_identifier(std::string_view value, std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_value(value, ctx));

        if (!is_identifier_spelling(value)) {
            return diagnostics_.add<DiagnosticKind::MustBeACppIdentifier>({}, ctx, value);
        }

        if (cpp::is_reserved_identifier(value)) {
            return diagnostics_.add<DiagnosticKind::MustNotBeAReservedCppIdentifier>(
                {}, ctx, value);
        }

        return {};
    }

    auto require_qualified_identifier(std::string_view value, std::string const& ctx)
        -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_value(value, ctx));

        if (!is_qualified_identifier_spelling(value, [](std::string_view part) noexcept {
                return is_identifier_spelling(part) && !cpp::is_reserved_identifier(part);
            })) {
            return diagnostics_.add<DiagnosticKind::MustBeAQualifiedCppIdentifier>({}, ctx, value);
        }

        return {};
    }

    auto validate_settings(cpp::FileOptions const& settings) -> DiagnosticId {
        using Result = DiagnosticId;

        if (text(settings.header).empty()) {
            return diagnostics_.add<DiagnosticKind::ModuleHeaderMustNotBeEmpty>(
                {}, text(settings.header));
        }

        if (settings.namespace_name.value) {
            RETURN_IF_ERROR(require_qualified_identifier(
                settings.namespace_name,
                std::format("Module '{}' namespace", text(settings.header))));
        }

        return {};
    }

    auto require_representation(TypeId type, std::string_view use, bool nested = false)
        -> DiagnosticId {
        auto const rep{output.representation(graph_, type)};
        if (rep.type == cpp::CppTypeId{} || (nested && rep.header == cpp::HeaderId{})) {
            return diagnostics_.add<DiagnosticKind::MissingCppOwner>(
                {}, view(graph_.name(type)), use);
        }

        return {};
    }

    auto validate_packed_owner(TypeId owner) -> DiagnosticId {
        auto const bits{graph_.bit_width(owner)};
        if (!bits || bits > 64) {
            return diagnostics_.add<DiagnosticKind::PackedCppOwnersRequireAnEncodingBetween1And64>(
                {}, view(graph_.name(owner)));
        }

        if (owner.kind() == LanguageKeyword::Record) {
            auto const invalid{graph_.records.invalid_value[owner.index()]};
            if (invalid && *invalid > integer_mask(cpp::storage_bits(bits))) {
                return diagnostics_.add<DiagnosticKind::InvalidValueExceedsTheOwningStorage>(
                    {}, view(graph_.name(owner)));
            }
        }

        return {};
    }

    auto validate_record(lispb::TypeId const& record) -> DiagnosticId {
        using Result = DiagnosticId;

        assert(record.kind() == LanguageKeyword::Record);
        auto const row{record.index()};
        auto const& records{graph_.records};

        auto const record_context{std::format("Record '{}'", text(graph_.name(record)))};

        if (records.packed[row] && records.generate_member_names[row]) {
            return diagnostics_
                .add<DiagnosticKind::PackedRecordDoesNotSupportNativeRecordMemberNames>({});
        }

        if (auto const key{records.accessor_enum[row]}; is_valid(key)) {
            RETURN_IF_ERROR(require_representation(key, "enum accessor"));
        }

        for (auto const member : records.members(record)) {
            if (!records.packed[row]) {
                RETURN_IF_ERROR(
                    require_representation(records.member_type.type(member),
                                           "member " + text(records.member_name[member])));
            }

            auto const ctx{
                std::format("{} member '{}'", record_context, text(records.member_name[member]))};

            auto const name{snake_case(view(records.member_name[member]))};
            RETURN_IF_ERROR(require_identifier(name, ctx));
            if (records.generate_member_names[row] && name == "member_names") {
                return diagnostics_
                    .add<DiagnosticKind::GeneratedMemberNamesConflictsWithMemberName>({}, name);
            }

            auto const initializer{records.member_initializer[member]};
            if (initializer.kind == InitializerKind::target &&
                view(semantic_.initializers.texts[initializer.index]).find_first_of(";\r\n#") !=
                    std::string::npos) {
                return diagnostics_
                    .add<DiagnosticKind::RecordInitializerMustBeABraceInitializerExpressionList>(
                        {});
            }
        }

        return {};
    }

    auto validate_soa(std::span<lispb::TypeId const> schemas) -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& soas{graph_.soas};

        for (auto const& schema : schemas) {
            auto const row{schema.index()};
            auto const schema_name{text(graph_.name(schema))};

            auto const ctx{std::format("SOA '{}'", schema_name)};
            RETURN_IF_ERROR(require_identifier(snake_case(schema_name), ctx + " namespace"));

            if (soas.members(schema).empty()) {
                return diagnostics_.add<DiagnosticKind::TableMustHaveColumns>({}, schema_name);
            }

            auto const equivalent{soas.equivalent_type.type(row)};
            if (is_valid(equivalent)) {
                RETURN_IF_ERROR(require_representation(equivalent, "equivalent type"));
            }

            auto mapped_members{std::size_t{}};

            for (auto const member : soas.members(schema)) {
                RETURN_IF_ERROR(require_representation(soas.column_type.type(member),
                                                       "member " + text(soas.column_name[member]),
                                                       is_valid(soas.nested(member))));

                if (soas.column_equivalent_member[member].value) {
                    RETURN_IF_ERROR(
                        require_identifier(snake_case(view(soas.column_equivalent_member[member])),
                                           "equivalent member"));
                    ++mapped_members;
                    if (!is_valid(equivalent)) {
                        return diagnostics_.add<
                            DiagnosticKind::SoaEquivalentMemberMappingRequiresAnEquivalentType>({});
                    }
                } else if (soas.column_equivalent_accessor[member]) {
                    return diagnostics_
                        .add<DiagnosticKind::SoaEquivalentAccessorRequiresAMemberMapping>({});
                }

                auto const ctx{std::format(
                    "Table '{}' column '{}'", schema_name, text(soas.column_name[member]))};
                auto const name{snake_case(view(soas.column_name[member]))};
                RETURN_IF_ERROR(require_identifier(name, ctx));
                if (name == "validate" || name == "capacity_blocks") {
                    return diagnostics_.add<DiagnosticKind::MemberCollidesWithCompactViewApi>({},
                                                                                              name);
                }

                RETURN_IF_ERROR(reject_generated_name_collision(
                    name, std::format("Table '{}' column name", schema_name)));
            }

            RETURN_IF_ERROR(soas.visit_names(
                strings_, schema, [&](std::string const& path, TypeId) -> DiagnosticId {
                    auto const name{snake_case(path)};
                    if (name == "column_count" || name.contains("__") || name.ends_with('_')) {
                        return diagnostics_.add<
                            DiagnosticKind::SingleAllocationLeafWouldGenerateReservedIdentifiers>(
                            {}, name);
                    }
                    return {};
                }));

            if (mapped_members != 0 && mapped_members != soas.member_ranges[row].count) {
                return diagnostics_
                    .add<DiagnosticKind::SoaEquivalentMemberMappingsMustCoverEveryColumn>({});
            }
        }

        return {};
    }

    auto validate_output(cpp::ResolvedHeader const& module,
                         std::set<std::string>& generated_names,
                         std::set<std::string>& overloads) -> DiagnosticId {
        using Result = DiagnosticId;

        std::vector<lispb::TypeId> schemas;

        auto const& settings{module.file};
        auto const namespace_name{settings.namespace_name};
        auto const prefix{namespace_name.value ? text(namespace_name) + "::" : std::string{}};

        auto reserve_function = [&](std::string const& name) -> DiagnosticId {
            auto const qualified{prefix + name};
            if (generated_names.contains(qualified)) {
                return diagnostics_.add<DiagnosticKind::GeneratedCppNameCollisionInModule>(
                    {}, text(settings.header), name);
            }

            overloads.insert(qualified);
            return {};
        };

        for (auto const declaration : module.declarations) {
            auto const name{graph_.name(declaration)};
            RETURN_IF_ERROR(require_identifier(pascal_case(view(name)), "type name"));
            if (output.packed_owner(graph_, declaration)) {
                RETURN_IF_ERROR(validate_packed_owner(declaration));
            }

            if (declaration.kind() == LanguageKeyword::Enum) {
                auto const& enums{graph_.enums};
                for (auto helper : enums.helpers[declaration.index()]) {
                    if (helper == LanguageKeyword::CycleNext ||
                        helper == LanguageKeyword::CyclePrevious ||
                        is_schema_enum_helper_string_conversion(helper)) {
                        RETURN_IF_ERROR(reserve_function(snake_case(to_serialized_string(helper))));
                    }
                }

                std::set<std::string> enumerators;
                for (auto item : enums.values(declaration)) {
                    for (auto group : enums.enumerator_groups[item]) {
                        RETURN_IF_ERROR(reserve_function("is_" + snake_case(view(group))));
                    }
                    auto const enumerator{pascal_case(view(enums.enumerator_name[item]))};
                    RETURN_IF_ERROR(require_identifier(enumerator, "enumerator name"));
                    if (!enumerators.insert(enumerator).second) {
                        return diagnostics_.add<DiagnosticKind::GeneratedCppNameCollisionInModule>(
                            {}, text(settings.header), enumerator);
                    }
                }
            }

            for (auto const generated_name : generated_cpp_names(strings_, graph_, declaration)) {
                auto const relative_name{text(generated_name)};
                auto const qualified_name{prefix + relative_name};
                auto const inserted{generated_names.insert(qualified_name).second};
                if (!inserted || overloads.contains(qualified_name)) {
                    return diagnostics_.add<DiagnosticKind::GeneratedCppNameCollisionInModule>(
                        {}, text(settings.header), text(generated_name));
                }
            }

            {
                auto const value{declaration};

                switch (value.kind()) {
                    case LanguageKeyword::Enum:
                        break;
                    case LanguageKeyword::EnumArray: {
                        auto const& arrays{graph_.enum_arrays};
                        auto const row{value.index()};
                        RETURN_IF_ERROR(
                            require_representation(arrays.index_type.type(row), "index"));
                        RETURN_IF_ERROR(
                            require_representation(arrays.value_type.type(row), "value"));
                        break;
                    }
                    case LanguageKeyword::TaggedUnion:
                        break;
                    case LanguageKeyword::Record: {

                        RETURN_IF_ERROR(validate_record(value));

                        break;
                    }
                    case LanguageKeyword::IntegerScalar: {
                        auto const domain{value};
                        for (auto const& code :
                             graph_.integer_scalars.named_codes[domain.index()]) {
                            RETURN_IF_ERROR(
                                require_identifier(snake_case(view(code.name)), "integer code"));
                        }
                        break;
                    }
                    case LanguageKeyword::Table: {

                        schemas.push_back(value);
                        break;
                    }
                    default:
                        std::unreachable();
                }
            }
        }

        if (!schemas.empty()) {
            RETURN_IF_ERROR(validate_soa(schemas));
        }

        return {};
    }

    auto run(cpp::Requests requests, cpp::CppTypes& types) -> DiagnosticId {
        using Result = DiagnosticId;

        std::set<std::string> output_paths;
        std::set<std::string> generated_names;
        std::set<std::string> overloads;
        RETURN_IF_ERROR(output.resolve(diagnostics_, graph_, std::move(requests), types));

        for (auto const& header : output.headers) {
            auto const& file{header.file};
            RETURN_IF_ERROR(validate_settings(file));
            auto const path{text(file.header)};
            if (!output_paths.insert(output_path_key(std::filesystem::path{path})).second) {
                return diagnostics_.add<DiagnosticKind::DuplicateGeneratedOutputPath>({}, path);
            }
            RETURN_IF_ERROR(validate_output(header, generated_names, overloads));
        }
        return {};
    }

  private:
    Diagnostics& diagnostics_;
    TypeGraph const& graph_;
    SemanticModel const& semantic_;
    lispb::Strings& strings_;
};

} // namespace

auto resolve_cpp_export(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        SemanticModel const& semantic,
                        cpp::Requests requests,
                        cpp::CppTypes& types) -> ErrorOr<cpp::CppExport> {
    using Result = ErrorOr<cpp::CppExport>;
    Validator validator{diagnostics, graph, semantic};
    RETURN_IF_ERROR(validator.run(std::move(requests), types));
    return ok<Result>(std::move(validator.output));
}

} // namespace lispb::detail
