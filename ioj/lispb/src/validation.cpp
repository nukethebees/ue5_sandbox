#include "validation.h"

#include <ioj/linear_set.h>

#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/identifiers.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/enum_arrays.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/integer_scalars.h>
#include <lispb/path_utils.h>
#include <lispb/records.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <format>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace lispb::detail {
namespace {

class Validator {
  public:
    cpp::CppExport output;

    Validator(Diagnostics& diagnostics, Strings& strings, TypeGraph const& graph)
        : diagnostics_{diagnostics}
        , graph_{graph}
        , strings_{strings} {}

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

    auto validate_soa_accessor(std::string const& name, std::string const& ctx) -> DiagnosticId {
        static constexpr std::string_view owner_members[]{
            "capacity",
            "column_reservation",
            "column_stride",
            "commitment_unit",
            "initialise_storage",
            "max_size",
            "reservation_size",
            "reserve",
            "reset",
            "resize_uninitialised",
            "size",
            "take_storage",
            "unchecked_add_uninitialised",
            "unchecked_grow",
            "unchecked_remove_at_swap",
            "unchecked_resize",
        };
        if (std::ranges::contains(owner_members, name)) {
            return diagnostics_.add<DiagnosticKind::CollidesWithGeneratedApi>({}, ctx, name);
        }

        return {};
    }

    auto validate_soa_storage(TypeId table, std::string const& prefix, std::string const& ctx)
        -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& soas{graph_.soas()};
        if (soas.members(table).empty()) {
            return diagnostics_.add<DiagnosticKind::TableMustHaveColumns>({}, graph_.name(table));
        }

        for (auto const member : soas.members(table)) {
            auto const path{prefix + snake_case(view(soas.column_name[member]))};
            auto const type{soas.column_type[member]};
            if (type.kind() == TypeKind::Table) {
                RETURN_IF_ERROR(validate_soa_storage(type, path + "_", ctx));
                continue;
            }

            RETURN_IF_ERROR(require_representation(type, "member " + path));
            RETURN_IF_ERROR(require_identifier(path, ctx));
            RETURN_IF_ERROR(validate_soa_accessor(path, ctx));

            if (path == "base") {
                return diagnostics_.add<DiagnosticKind::CollidesWithGeneratedApi>(
                    {}, ctx, path + "_");
            }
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

    auto require_representation(TypeId type, std::string_view use) -> DiagnosticId {
        if (output.representation(type).type == cpp::CppTypeId{}) {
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

        if (owner.kind() == TypeKind::Record) {
            auto const invalid{graph_.records().invalid_value[owner.record().value()]};
            if (invalid && *invalid > integer_mask(cpp::storage_bits(bits))) {
                return diagnostics_.add<DiagnosticKind::InvalidValueExceedsTheOwningStorage>(
                    {}, view(graph_.name(owner)));
            }
        }

        return {};
    }

    auto validate_record(lispb::TypeId const& record) -> DiagnosticId {
        using Result = DiagnosticId;

        assert(record.kind() == TypeKind::Record);
        auto const row{record.record().value()};
        auto const& records{graph_.records()};

        auto const record_context{std::format("Record '{}'", text(graph_.name(record)))};

        if (records.packed[row] && records.generate_member_names[row]) {
            return diagnostics_
                .add<DiagnosticKind::PackedRecordDoesNotSupportNativeRecordMemberNames>({});
        }

        if (auto const key{records.accessor_enum[row]}) {
            RETURN_IF_ERROR(require_representation(*key, "enum accessor"));
        }

        for (auto const member : records.members(record)) {
            if (!records.packed[row]) {
                RETURN_IF_ERROR(require_representation(
                    records.member_type[member], "member " + text(records.member_name[member])));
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
                view(records.initializer_values.texts[initializer.index]).find_first_of(";\r\n#") !=
                    std::string::npos) {
                return diagnostics_
                    .add<DiagnosticKind::RecordInitializerMustBeABraceInitializerExpressionList>(
                        {});
            }
        }

        return {};
    }

    auto validate_output(cpp::ResolvedHeader const& module, std::set<std::string>& generated_names)
        -> DiagnosticId {
        using Result = DiagnosticId;

        auto const& settings{module.file};
        auto const namespace_name{settings.namespace_name};
        auto const prefix{namespace_name.value ? text(namespace_name) + "::" : std::string{}};

        for (auto const declaration : module.declarations) {
            auto const name{graph_.name(declaration)};
            RETURN_IF_ERROR(require_identifier(pascal_case(view(name)), "type name"));
            if (output.packed_owner(graph_, declaration)) {
                RETURN_IF_ERROR(validate_packed_owner(declaration));
            }

            if (declaration.kind() == TypeKind::Enumeration) {
                auto const& enums{graph_.enums()};
                auto const values{enums.values(declaration)};
                ioj::LinearSet<std::string> enumerators;
                enumerators.reserve(values.size());

                for (auto item : values) {
                    auto enumerator{pascal_case(view(enums.enumerator_name[item]))};
                    RETURN_IF_ERROR(require_identifier(enumerator, "enumerator name"));
                    if (!enumerators.insert(std::move(enumerator))) {
                        return diagnostics_.add<DiagnosticKind::GeneratedCppNameCollisionInModule>(
                            {}, text(settings.header), enumerator);
                    }
                }
            }

            for (auto const generated_name : generated_cpp_names(strings_, graph_, declaration)) {
                auto const relative_name{text(generated_name)};
                auto const qualified_name{prefix + relative_name};
                if (!generated_names.insert(qualified_name).second) {
                    return diagnostics_.add<DiagnosticKind::GeneratedCppNameCollisionInModule>(
                        {}, text(settings.header), text(generated_name));
                }
            }

            {
                auto const value{declaration};

                switch (value.kind()) {
                    case TypeKind::Enumeration:
                        break;
                    case TypeKind::EnumArray: {
                        auto const& arrays{graph_.enum_arrays()};
                        auto const row{value.enum_array().value()};
                        RETURN_IF_ERROR(require_representation(arrays.index_type[row], "index"));
                        RETURN_IF_ERROR(require_representation(arrays.value_type[row], "value"));
                        break;
                    }
                    case TypeKind::TaggedUnion:
                        break;
                    case TypeKind::Record: {

                        RETURN_IF_ERROR(validate_record(value));

                        break;
                    }
                    case TypeKind::IntegerScalar: {
                        auto const domain{value};
                        for (auto const& code : graph_.integer_scalars()
                                                    .named_codes[domain.integer_scalar().value()]) {
                            RETURN_IF_ERROR(
                                require_identifier(snake_case(view(code.name)), "integer code"));
                        }
                        break;
                    }
                    case TypeKind::Table:
                        RETURN_IF_ERROR(
                            validate_soa_storage(value, {}, std::format("SOA '{}'", view(name))));
                        break;
                    default:
                        std::unreachable();
                }
            }
        }

        return {};
    }

    auto run(cpp::Requests requests, cpp::CppTypes& types, TypeLayouts& layouts) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(
            output.resolve(diagnostics_, strings_, graph_, std::move(requests), types, layouts));

        std::set<std::string> generated_names;
        ioj::LinearSet<std::string> output_paths;
        output_paths.reserve(output.headers.size());

        for (auto const& header : output.headers) {
            auto const& file{header.file};
            RETURN_IF_ERROR(validate_settings(file));
            auto const path{text(file.header)};
            if (!output_paths.insert(output_path_key(std::filesystem::path{path}))) {
                return diagnostics_.add<DiagnosticKind::DuplicateGeneratedOutputPath>({}, path);
            }
            RETURN_IF_ERROR(validate_output(header, generated_names));
        }
        return {};
    }

  private:
    Diagnostics& diagnostics_;
    TypeGraph const& graph_;
    lispb::Strings& strings_;
};

} // namespace

auto resolve_cpp_export(Diagnostics& diagnostics,
                        Strings& strings,
                        TypeGraph const& graph,
                        cpp::Requests requests,
                        cpp::CppTypes& types,
                        TypeLayouts& layouts) -> ErrorOr<cpp::CppExport> {
    using Result = ErrorOr<cpp::CppExport>;
    Validator validator{diagnostics, strings, graph};
    RETURN_IF_ERROR(validator.run(std::move(requests), types, layouts));
    return ok<Result>(std::move(validator.output));
}

} // namespace lispb::detail
