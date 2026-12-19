#include "validation.h"

#include <ioj/enum_traits.h>

#include <lispb/bit_width.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/identifiers.h>
#include <lispb/cpp/indices.h>
#include <lispb/declaration_schema.h>
#include <lispb/diagnostics.h>
#include <lispb/enums.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/identifier_spelling.h>
#include <lispb/indices.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/path_utils.h>
#include <lispb/records.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_model.h>
#include <lispb/soas.h>
#include <lispb/strings.h>
#include <lispb/tagged_unions.h>
#include <lispb/type_graph.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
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
            return diagnostics_.add<DiagnosticKind::must_not_be_empty>({}, ctx);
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
            return diagnostics_.add<DiagnosticKind::collides_with_generated_api>({}, ctx, value);
        }

        return {};
    }

    auto require_identifier(std::string_view value, std::string const& ctx) -> DiagnosticId {
        using Result = DiagnosticId;

        RETURN_IF_ERROR(require_value(value, ctx));

        if (!is_identifier_spelling(value)) {
            return diagnostics_.add<DiagnosticKind::must_be_a_cpp_identifier>({}, ctx, value);
        }

        if (cpp::is_reserved_identifier(value)) {
            return diagnostics_.add<DiagnosticKind::must_not_be_a_reserved_cpp_identifier>(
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
            return diagnostics_.add<DiagnosticKind::must_be_a_qualified_cpp_identifier>(
                {}, ctx, value);
        }

        return {};
    }

    auto validate_settings(cpp::FileOptions const& settings) -> DiagnosticId {
        using Result = DiagnosticId;

        if (text(settings.header).empty()) {
            return diagnostics_.add<DiagnosticKind::module_header_must_not_be_empty>(
                {}, text(settings.header));
        }

        if (settings.namespace_name.value) {
            RETURN_IF_ERROR(require_qualified_identifier(
                settings.namespace_name,
                std::format("Module '{}' namespace", text(settings.header))));
        }

        return {};
    }

    auto validate_initializer(cpp::CppTypes& types,
                              SchemaInitializer initializer,
                              TypeExpression reference,
                              std::string const& context,
                              bool emit_cpp) -> DiagnosticId {
        if (initializer.kind == InitializerKind::target) {
            return {};
        }

        auto const type{types.unqualified_type(output.lower_type(graph_, types, reference))};
        auto const integer{types.integer_type(type)};
        auto const& values{semantic_.initializers};
        auto const kind{initializer.kind};

        if (type == types.std.bool_) {
            if (kind != InitializerKind::boolean) {
                return diagnostics_.add<DiagnosticKind::requires_a_boolean_initializer>({},
                                                                                        context);
            }
        } else if (integer.is_valid()) {
            if (kind != InitializerKind::integer) {
                return diagnostics_.add<DiagnosticKind::requires_an_integer_initializer>({},
                                                                                         context);
            }

            auto const number{values.integers[initializer.index]};
            auto const bits{static_cast<std::uint32_t>(bit_count(integer.width()))};
            auto const fits{packed_integer_fits(number, bits, integer.is_signed())};
            if (!fits) {
                return diagnostics_.add<DiagnosticKind::integer_initializer_is_out_of_range>(
                    {}, context);
            }
        } else if (type == types.std.f32 || type == types.std.f64) {
            if (kind != InitializerKind::float64 && kind != InitializerKind::float32 &&
                kind != InitializerKind::integer) {
                return diagnostics_.add<DiagnosticKind::requires_a_numeric_initializer>({},
                                                                                        context);
            }

            if (kind == InitializerKind::float64 && type == types.std.f32 &&
                std::abs(values.float64_values[initializer.index]) >
                    std::numeric_limits<float>::max()) {
                return diagnostics_.add<DiagnosticKind::initializer_exceeds_float_range>({},
                                                                                         context);
            }
        }

        if (emit_cpp && kind == InitializerKind::integer) {
            auto const number{values.integers[initializer.index]};
            if (number.negative && !packed_integer_as_signed(number)) {
                return diagnostics_.add<DiagnosticKind::cpp_initializer_is_below_int64_min>({});
            }
        }

        return {};
    }

    auto validate_packed(TypeId owner) -> DiagnosticId {
        using Result = DiagnosticId;
        using K = LanguageKeyword;
        auto const owner_row{owner.index()};
        auto const bits{graph_.bit_width(owner)};
        auto const name{text(graph_.name(owner))};
        if (!bits || bits > 64) {
            return diagnostics_
                .add<DiagnosticKind::packed_cpp_owners_require_an_encoding_between_1_and_64>({},
                                                                                             name);
        }
        std::set<std::string> names{"Base",
                                    "extract",
                                    "insert",
                                    "storage",
                                    "storage_type",
                                    "packed_integer_tag",
                                    "raw_value",
                                    "from_raw",
                                    "from_canonical_raw",
                                    "is_valid",
                                    "value_"};
        if (owner.kind() == K::record) {
            if (auto const invalid{graph_.records.invalid_value[owner_row]}) {
                if (*invalid > integer_mask(cpp::storage_bits(bits))) {
                    return diagnostics_
                        .add<DiagnosticKind::invalid_value_exceeds_the_owning_storage>({}, name);
                }
                names.insert("invalid_value");
            }
            if (is_valid(graph_.records.accessor_enum[owner_row])) {
                names.insert({"get", "set"});
            }
        } else if (owner.kind() == K::integer_scalar) {
            names.insert({"value_type", "value_layout", "value", "set_value", "is_valid_value"});
        }

        if (!names.insert(name).second) {
            return diagnostics_
                .add<DiagnosticKind::owning_type_name_collides_with_generated_cpp_member>(
                    {}, name, name);
        }
        if (owner.kind() == K::integer_scalar) {
            for (auto const& code : graph_.integer_scalars.named_codes[owner_row]) {
                if (!names.insert(text(code.name)).second) {
                    return diagnostics_.add<DiagnosticKind::projected_scalar_cpp_name_collision>(
                        {}, text(code.name), name);
                }
            }
            return {};
        }

        auto const& records{graph_.records};
        auto visit = [&](auto&& self,
                         TypeId type,
                         std::string const& prefix,
                         bool writable) -> DiagnosticId {
            auto field = [&](std::string_view field_name,
                             TypeId target,
                             bool mutable_field,
                             bool payload) -> DiagnosticId {
                auto const path{prefix + soa_namespace_name(field_name)};
                auto const kind{target.kind()};
                auto const typed{output.packed_owner(graph_, target)};
                if (payload && (kind != K::tagged_union || typed) &&
                    !names.insert("make_" + path).second) {
                    return diagnostics_
                        .add<DiagnosticKind::flattened_packed_factory_name_collision>(
                            {}, path, name);
                }
                if (!is_valid(target)) {
                    return {};
                }
                auto const row{target.index()};
                if (kind == K::enum_ && graph_.enums.signedness[row]) {
                    return diagnostics_
                        .add<DiagnosticKind::packed_enum_members_require_an_unsigned_encoding>(
                            {}, text(graph_.name(target)));
                }
                auto add = [&](std::string const& symbol) -> DiagnosticId {
                    if (!names.insert(symbol).second) {
                        return diagnostics_
                            .add<DiagnosticKind::flattened_packed_cpp_name_collision_at>(
                                {}, path, symbol, name);
                    }
                    return {};
                };
                RETURN_IF_ERROR(add(path + "_layout"));
                if (typed || (kind != K::record && kind != K::tagged_union)) {
                    RETURN_IF_ERROR(add(path));
                    if (mutable_field) {
                        RETURN_IF_ERROR(add("set_" + path));
                    }
                }
                if (kind == K::integer_scalar || kind == K::enum_) {
                    RETURN_IF_ERROR(add("is_valid_" + path));
                }
                if (kind == K::integer_scalar) {
                    for (auto const& code : graph_.integer_scalars.named_codes[row]) {
                        RETURN_IF_ERROR(add(path + "_" + text(code.name)));
                    }
                }
                if (typed && (payload || kind == K::tagged_union)) {
                    return {};
                }
                if (kind == K::record && graph_.records.invalid_value[row]) {
                    RETURN_IF_ERROR(add(path + "_invalid_value"));
                }
                if (kind == K::record || kind == K::tagged_union) {
                    return self(self, target, path + "_", mutable_field);
                }
                return {};
            };
            if (type.kind() == K::record) {
                for (auto member : graph_.records.members(type)) {
                    RETURN_IF_ERROR(field(view(records.member_name[member]),
                                          records.member_type.type(member),
                                          writable,
                                          false));
                }
            } else {
                auto const tag{graph_.tagged_unions.tags[type.index()]};
                RETURN_IF_ERROR(field("kind", tag, false, false));
                auto const values{graph_.enums.values(tag)};
                std::size_t ordinal{};
                for (auto payload : graph_.tagged_unions.cases(type)) {
                    auto const value{values[ordinal++]};
                    RETURN_IF_ERROR(
                        field(view(graph_.enums.enumerator_name[value]), payload, false, true));
                }
            }
            return {};
        };
        return visit(visit, owner, "", true);
    }

    auto validate_record(lispb::TypeId const& record, cpp::CppTypes& types) -> DiagnosticId {
        using Result = DiagnosticId;

        assert(record.kind() == LanguageKeyword::record);
        auto const row{record.index()};
        auto const& records{graph_.records};

        auto const record_context{std::format("Record '{}'", text(graph_.name(record)))};

        if (records.packed[row] && records.generate_member_names[row]) {
            return diagnostics_
                .add<DiagnosticKind::packed_record_does_not_support_native_record_member_names>({});
        }

        if (records.generate_member_names[row]) {
            auto const record_name{text(graph_.name(record))};
            if (record_name == "member_names") {
                return diagnostics_
                    .add<DiagnosticKind::generated_member_names_conflicts_with_record_name>(
                        {}, record_name);
            }
        }

        for (auto const member : records.members(record)) {
            auto const ctx{
                std::format("{} member '{}'", record_context, text(records.member_name[member]))};

            if (records.packed[row] &&
                (records.member_s7[member].minimum.kind != BoundKind::absent ||
                 records.member_s7[member].maximum.kind != BoundKind::absent)) {
                return diagnostics_
                    .add<DiagnosticKind::packed_member_bounds_belong_to_its_scalar_definition>({},
                                                                                               ctx);
            }

            RETURN_IF_ERROR(require_identifier(view(records.member_name[member]), ctx));
            auto const initializer{records.member_initializer[member]};
            if (initializer.kind != InitializerKind::absent &&
                initializer.kind != InitializerKind::type_default) {
                RETURN_IF_ERROR(validate_initializer(
                    types,
                    initializer,
                    records.member_type[member],
                    std::format("{} member {}", record_context, text(records.member_name[member])),
                    !records.packed[row]));
            }

            if (initializer.kind == InitializerKind::target &&
                view(semantic_.initializers.texts[initializer.index]).find_first_of(";\r\n#") !=
                    std::string::npos) {
                return diagnostics_.add<
                    DiagnosticKind::record_initializer_must_be_a_brace_initializer_expression_list>(
                    {});
            }
        }

        auto const used = [&](std::string_view name) {
            return std::ranges::contains(records.members(record),
                                         strings_.find(name),
                                         [&](std::uint32_t id) { return records.member_name[id]; });
        };

        if (records.generate_member_names[row] && used("member_names")) {
            return diagnostics_
                .add<DiagnosticKind::generated_member_names_conflicts_with_member_name>(
                    {}, "member_names");
        }

        if (is_valid(records.accessor_enum[row])) {
            for (auto name : {"get", "set"}) {
                if (view(graph_.name(record)) == name || used(name)) {
                    return diagnostics_.add<DiagnosticKind::enum_accessor_conflicts_with>(
                        {}, record_context, name);
                }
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
            RETURN_IF_ERROR(
                require_identifier(soa_namespace_name(schema_name), ctx + " namespace"));

            if (soas.members(schema).empty()) {
                return diagnostics_.add<DiagnosticKind::table_must_have_columns>({}, schema_name);
            }

            auto mapped_members{std::size_t{}};

            for (auto const member : soas.members(schema)) {
                if (soas.column_equivalent_member[member].value) {
                    ++mapped_members;
                    if (!is_valid(soas.equivalent_type.type(row))) {
                        return diagnostics_
                            .add<DiagnosticKind::
                                     soa_equivalent_member_mapping_requires_an_equivalent_type>({});
                    }
                } else if (soas.column_equivalent_accessor[member]) {
                    return diagnostics_
                        .add<DiagnosticKind::soa_equivalent_accessor_requires_a_member_mapping>({});
                }

                auto const ctx{std::format(
                    "Table '{}' column '{}'", schema_name, text(soas.column_name[member]))};
                auto const name{view(soas.column_name[member])};
                RETURN_IF_ERROR(require_identifier(name, ctx));
                if (name == "validate" || name == "capacity_blocks") {
                    return diagnostics_.add<DiagnosticKind::member_collides_with_compact_view_api>(
                        {}, name);
                }

                RETURN_IF_ERROR(reject_generated_name_collision(
                    text(soas.column_name[member]),
                    std::format("Table '{}' column name", schema_name)));
            }

            RETURN_IF_ERROR(soas.visit_names(
                strings_, schema, [&](std::string const& name, TypeId) -> DiagnosticId {
                    if (name == "column_count" || name.contains("__") || name.ends_with('_')) {
                        return diagnostics_
                            .add<DiagnosticKind::
                                     single_allocation_leaf_would_generate_reserved_identifiers>(
                                {}, name);
                    }
                    return {};
                }));

            if (mapped_members != 0 && mapped_members != soas.member_ranges[row].count) {
                return diagnostics_
                    .add<DiagnosticKind::soa_equivalent_member_mappings_must_cover_every_column>(
                        {});
            }
        }

        return {};
    }

    auto validate_output(cpp::ResolvedHeader const& module,

                         std::map<std::string, TypeId>& generated_names,
                         cpp::CppTypes& types) -> DiagnosticId {
        using Result = DiagnosticId;

        std::vector<lispb::TypeId> schemas;

        std::set<lispb::StringId> local_generated_names;
        auto const& settings{module.file};
        auto const namespace_name{settings.namespace_name};
        auto const prefix{namespace_name.value ? text(namespace_name) + "::" : std::string{}};

        for (auto const declaration : module.order) {
            if (output.packed_owner(graph_, declaration)) {
                RETURN_IF_ERROR(validate_packed(declaration));
            }

            auto const name{graph_.name(declaration)};
            RETURN_IF_ERROR(require_identifier(view(name), "type name"));
            if (declaration.kind() == LanguageKeyword::enum_) {
                auto const& enums{graph_.enums};
                for (auto item : enums.values(declaration)) {
                    for (auto group : enums.enumerator_groups[item]) {
                        RETURN_IF_ERROR(require_identifier(view(group), "enum group"));
                    }
                    RETURN_IF_ERROR(
                        require_identifier(view(enums.enumerator_name[item]), "enumerator name"));
                }
            }

            for (auto const generated_name : generated_cpp_names(strings_, graph_, declaration)) {
                auto const relative_name{text(generated_name)};
                auto const qualified_name{prefix + relative_name};
                auto const [existing,
                            inserted]{generated_names.emplace(qualified_name, declaration)};
                // Preserve ordinary cross-module ambiguity handling while reserving SoA scopes.
                auto const soa_collision{!inserted &&
                                         (declaration.kind() == LanguageKeyword::table ||
                                          existing->second.kind() == LanguageKeyword::table)};
                if (!local_generated_names.insert(generated_name).second || soa_collision) {
                    return diagnostics_.add<DiagnosticKind::generated_cpp_name_collision_in_module>(
                        {}, text(settings.header), text(generated_name));
                }
            }

            {
                auto const value{declaration};

                switch (value.kind()) {
                    case LanguageKeyword::enum_:
                        break;
                    case LanguageKeyword::enum_array:
                        break;
                    case LanguageKeyword::record: {

                        RETURN_IF_ERROR(validate_record(value, types));

                        break;
                    }
                    case LanguageKeyword::tagged_union: {
                        auto const values{
                            graph_.enums.values(graph_.tagged_unions.tags[value.index()])};
                        std::size_t ordinal{};
                        for (auto payload : graph_.tagged_unions.cases(value)) {
                            auto const item{values[ordinal++]};
                            if (is_valid(payload)) {
                                RETURN_IF_ERROR(require_identifier(
                                    soa_namespace_name(text(graph_.enums.enumerator_name[item])),
                                    "case accessor"));
                            }
                        }
                        break;
                    }
                    case LanguageKeyword::integer_scalar: {
                        auto const domain{value};
                        for (auto const& code :
                             graph_.integer_scalars.named_codes[domain.index()]) {
                            RETURN_IF_ERROR(require_identifier(view(code.name), "integer code"));
                        }
                        break;
                    }
                    case LanguageKeyword::table: {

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
        std::map<std::string, TypeId> generated_names;
        RETURN_IF_ERROR(output.resolve(diagnostics_, graph_, std::move(requests), types));

        for (auto const& header : output.headers) {
            auto const& file{header.file};
            RETURN_IF_ERROR(validate_settings(file));
            auto const path{text(file.header)};
            if (!output_paths.insert(output_path_key(std::filesystem::path{path})).second) {
                return diagnostics_.add<DiagnosticKind::duplicate_generated_output_path>({}, path);
            }
            RETURN_IF_ERROR(validate_output(header, generated_names, types));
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
