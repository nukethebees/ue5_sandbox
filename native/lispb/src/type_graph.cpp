#include <lispb/schema/type_graph.h>

#include "packed_value_internal.h"
#include "validation.h"

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/record_kind.h>
#include <lispb/indices.h>
#include <lispb/schema.h>
#include <lispb/schema/child_occurrences.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/external_scalar_id.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/schema/declarations/facade_method_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/fixed_point_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/integer_varint_schemas.h>
#include <lispb/schema/declarations/linear_quantized_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/mini_float_schemas.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_kind.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
#include <lispb/schema/declarations/optional_presence_bit_schemas.h>
#include <lispb/schema/declarations/optional_sentinel_schemas.h>
#include <lispb/schema/declarations/packed_bit_order.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/packed_named_code_schemas.h>
#include <lispb/schema/declarations/parameter_schemas.h>
#include <lispb/schema/declarations/physical_type_form.h>
#include <lispb/schema/declarations/physical_type_use.h>
#include <lispb/schema/declarations/record_schemas.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/semantic_relation_schemas.h>
#include <lispb/schema/declarations/setting_schemas.h>
#include <lispb/schema/declarations/settings_module_schemas.h>
#include <lispb/schema/declarations/soa_member_kind.h>
#include <lispb/schema/declarations/soa_member_schemas.h>
#include <lispb/schema/declarations/soa_schemas.h>
#include <lispb/schema/declarations/tagged_union_schemas.h>
#include <lispb/schema/declarations/type_reference_category.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/declarations/type_reference_part.h>
#include <lispb/schema/declarations/type_reference_role.h>
#include <lispb/schema/declarations/type_reference_traversal.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/declarations/umbrella_module_schemas.h>
#include <lispb/schema/declarations/union_schemas.h>
#include <lispb/schema/enum_types.h>
#include <lispb/schema/external_types.h>
#include <lispb/schema/facade_types.h>
#include <lispb/schema/fixed_point_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/integer_varint_types.h>
#include <lispb/schema/linear_quantized_types.h>
#include <lispb/schema/mini_float_types.h>
#include <lispb/schema/optional_presence_bit_types.h>
#include <lispb/schema/optional_sentinel_types.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/tagged_union_types.h>
#include <lispb/schema/type_definition_id.h>
#include <lispb/schema/type_definition_kind.h>
#include <lispb/schema/type_definitions.h>
#include <lispb/schema/type_identity.h>
#include <lispb/schema/type_origin.h>
#include <lispb/schema/union_types.h>
#include <lispb/strings.h>
#include <lispb/type_dependency_edge.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lispb::schema {

TypeGraph::TypeGraph(lispb::Declarations& declarations, lispb::cpp::CppTypes& cpp_types)
    : declarations_{&declarations}
    , cpp_types_{&cpp_types} {}
auto TypeGraph::strings() const -> Strings& {
    return declarations().strings();
}

auto forward_declaration_kind(TypeId const node, TypeGraph const& graph)
    -> std::optional<lispb::cpp::RecordKind> {
    if (graph.origin(node) != TypeOrigin::declaration) {
        return std::nullopt;
    }
    switch (graph.definition(node).kind()) {
        case TypeDefinitionKind::union_type:
            return graph.declarations().unions.layout[graph.source_declaration(node)] ==
                           lispb::LayoutKind::packed
                     ? lispb::cpp::RecordKind::struct_
                     : lispb::cpp::RecordKind::union_;
        case TypeDefinitionKind::facade:
            return lispb::cpp::RecordKind::class_;
        case TypeDefinitionKind::soa:
            if (graph.strings().view(graph.cpp_spelling(node)).empty()) {
                return std::nullopt;
            }
            [[fallthrough]];
        case TypeDefinitionKind::record:
        case TypeDefinitionKind::tagged_union:
        case TypeDefinitionKind::integer_scalar:
        case TypeDefinitionKind::fixed_point:
        case TypeDefinitionKind::linear_quantized:
        case TypeDefinitionKind::mini_float:
        case TypeDefinitionKind::optional_sentinel:
        case TypeDefinitionKind::optional_presence_bit:
            return lispb::cpp::RecordKind::struct_;
        default:
            return std::nullopt;
    }
}

auto uses_forward_declaration(ResolvedOccurrenceId const reference,
                              TypeGraph const& graph,
                              lispb::TypeReferenceKind const kind) -> bool {
    auto const& occurrences{graph.occurrences()};
    auto const row{occurrences.index(reference)};
    auto const form{occurrences.physical_form[row]};
    return kind != lispb::TypeReferenceKind::complete_definition &&
           occurrences.physical_flags[row].names_semantic_type() &&
           ((kind == lispb::TypeReferenceKind::function_declaration &&
             form == lispb::PhysicalTypeForm::value) ||
            form == lispb::PhysicalTypeForm::object_pointer ||
            form == lispb::PhysicalTypeForm::lvalue_reference ||
            form == lispb::PhysicalTypeForm::rvalue_reference) &&
           forward_declaration_kind(occurrences.type[row], graph).has_value();
}

auto uses_cross_module_signature_forward_declaration(ResolvedOccurrenceId const reference,
                                                     lispb::TypeReferenceKind const kind,
                                                     TypeGraph const& graph) -> bool {
    return kind == lispb::TypeReferenceKind::function_declaration &&
           graph.cpp_types()
               .dependencies(graph.occurrences().cpp_type[graph.occurrences().index(reference)])
               .empty() &&
           uses_forward_declaration(reference, graph, kind);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-multimap"
#endif
class TypeGraphBuilder {
  public:
    explicit TypeGraphBuilder(lispb::Manifest const& manifest)
        : manifest_{manifest}
        , store_{manifest.declarations}
        , graph_{store_, manifest.types.cpp_types} {}

    auto build() -> TypeGraph {
        declare_types();
        graph_.enum_domains_ = analyze_enum_domains(manifest_);
        bind_registered_types();
        resolve_type_uses();
        lispb::detail::validate_integer_domains(manifest_, graph_);
        resolve_definitions(true);
        validate_nested_soa_types();
        lispb::detail::validate_manifest(manifest_, graph_);
        resolve_definitions(false);
        validate_aggregate_cycles();
        validate_discriminators();
        graph_.bit_layouts_ = resolve_bit_layouts(graph_);
        build_edges();
        graph_.complete_dependencies_ = lispb::detail::complete_dependencies(graph_);
        lispb::detail::validate_complete_definition_cycles(graph_, graph_.complete_dependencies_);
        return std::move(graph_);
    }
  private:
    auto str(StringId const id) const -> std::string {
        return std::string{store_.strings().view(id)};
    }
    auto text(std::string_view const value) -> StringId { return store_.strings().intern(value); }
    auto qualified_name(lispb::ModuleSettingsId const& module, StringId const name) -> StringId {
        return store_.module_settings_store.namespace_name[module]
                 ? store_.strings().intern(
                       std::format("{}::{}",
                                   str(*store_.module_settings_store.namespace_name[module]),
                                   str(name)))
                 : name;
    }
    auto declaration_name(TypeId const id) const -> std::string { return str(graph_.name(id)); }

    auto add_type(TypeIdentity const identity,
                  StringId const spelling,
                  TypeDefinitionId const definition,
                  lispb::ModuleHandle const module = {},
                  lispb::DeclarationHandle const source = {}) -> TypeId {
        auto const id{TypeId{static_cast<std::uint32_t>(graph_.definitions_ids_.size())}};
        graph_.origins_.push_back(identity.origin);
        graph_.module_names_.push_back(identity.module_name);
        graph_.namespace_names_.push_back(identity.namespace_name);
        graph_.names_.push_back(identity.name);
        graph_.cpp_spellings_.push_back(spelling);
        graph_.definitions_ids_.push_back(definition);
        graph_.modules_.push_back(module);
        graph_.source_declarations_.push_back(source);
        return id;
    }

    void declare(lispb::ModuleHandle const module,
                 lispb::DeclarationHandle const source,
                 StringId const name,
                 TypeDefinitionId const definition,
                 bool const has_physical_name) {
        auto const module_settings{store_.module_settings(module)};
        auto const logical{qualified_name(module_settings, name)};
        auto const id{add_type(
            {.origin = TypeOrigin::declaration,
             .module_name = store_.module_settings_store.name[module_settings],
             .namespace_name =
                 store_.module_settings_store.namespace_name[module_settings].value_or(StringId{}),
             .name = name},
            has_physical_name ? logical : StringId{},
            definition,
            module,
            source)};
        declarations_.push_back(id);
        graph_.declarations_by_module_name_.emplace(TypeGraph::ModuleDeclarationName{module, name},
                                                    id);
        if (logical.value) {
            graph_.declarations_by_spelling_.emplace(logical, id);
        }
        declarations_by_name_.emplace(name, id);
    }

    void declare_types() {
        for (auto const module_id : manifest_.modules) {
            auto const module_settings{store_.module_settings(module_id)};
            if (!modules_by_name_
                     .emplace(store_.module_settings_store.name[module_settings], module_id)
                     .second) {
                throw std::invalid_argument{
                    std::format("Duplicate module name: {}",
                                str(store_.module_settings_store.name[module_settings]))};
            }
            module_headers_.emplace(
                module_id,
                store_.module_settings_store.header_include[module_settings].value_or(text(
                    std::filesystem::path{str(store_.module_settings_store.header[module_settings])}
                        .filename()
                        .generic_string())));
            if (module_id.kind() != lispb::ModuleKind::normal) {
                continue;
            }
            auto const module{module_id};
            std::set<StringId> names;
            for (auto const source : store_.expanded_declarations(module)) {
                auto const name{lispb::declaration_name(store_, source)};
                if (!names.insert(name).second) {
                    throw std::invalid_argument{
                        std::format("Duplicate declaration name: {}", str(name))};
                }
                auto const kind{[&]() -> TypeDefinitionKind {
                    switch (source.kind()) {
                        case lispb::DeclarationKind::enumeration:
                            return TypeDefinitionKind::enumeration;
                        case lispb::DeclarationKind::integer_scalar:
                            return TypeDefinitionKind::integer_scalar;
                        case lispb::DeclarationKind::linear_quantized:
                            return TypeDefinitionKind::linear_quantized;
                        case lispb::DeclarationKind::integer_varint:
                            return TypeDefinitionKind::integer_varint;
                        case lispb::DeclarationKind::fixed_point:
                            return TypeDefinitionKind::fixed_point;
                        case lispb::DeclarationKind::mini_float:
                            return TypeDefinitionKind::mini_float;
                        case lispb::DeclarationKind::optional_sentinel:
                            return TypeDefinitionKind::optional_sentinel;
                        case lispb::DeclarationKind::optional_presence_bit:
                            return TypeDefinitionKind::optional_presence_bit;
                        case lispb::DeclarationKind::record:
                            return TypeDefinitionKind::record;
                        case lispb::DeclarationKind::union_type:
                            return TypeDefinitionKind::union_type;
                        case lispb::DeclarationKind::tagged_union:
                            return TypeDefinitionKind::tagged_union;
                        case lispb::DeclarationKind::facade:
                            return TypeDefinitionKind::facade;
                        case lispb::DeclarationKind::soa:
                            return TypeDefinitionKind::soa;
                        default:
                            std::unreachable();
                    }
                }()};
                auto const definition{TypeDefinitionId{
                    (static_cast<std::uint32_t>(kind) << TypeDefinitionId::kind_shift) |
                    TypeDefinitionId::index_mask}};
                auto const has_physical_name{[&] {
                    switch (source.kind()) {
                        case lispb::DeclarationKind::record:
                            return store_.records.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::union_type:
                            return store_.unions.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::tagged_union:
                            return store_.tagged_unions.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::enumeration:
                            return store_.enums.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::integer_scalar:
                            return store_.integer_scalars.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::linear_quantized:
                            return store_.linear_quantizeds.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::fixed_point:
                            return store_.fixed_points.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::mini_float:
                            return store_.mini_floats.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::integer_varint:
                            return store_.integer_varints.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::optional_sentinel:
                            return store_.optional_sentinels.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::optional_presence_bit:
                            return store_.optional_presence_bits.cpp_projection[source].has_value();
                        case lispb::DeclarationKind::soa:
                            return !store_.soas.layout_only[source];
                        default:
                            return true;
                    }
                }()};
                declare(module_id, source, name, definition, has_physical_name);
            }
        }
    }

    auto external_type(lispb::ExternalScalarId const metadata) -> TypeDefinitionId {
        auto& externals{graph_.definitions_.externals};
        auto const external{externals.append()};
        if (metadata.kind() == lispb::ExternalScalarKind::integer) {
            auto const& registered{manifest_.types.registered};
            auto const source{registered.integer_index(metadata)};
            auto& scalars{graph_.definitions_.integer_scalars};
            auto const scalar{scalars.append()};
            scalars.signedness[scalar] = registered.integer_signedness[source];
            scalars.minimum_value[scalar] = registered.integer_minimums[source];
            scalars.maximum_value[scalar] = registered.integer_maximums[source];
            scalars.bit_width[scalar] = registered.integer_widths[source];
            scalars.named_codes[scalar] = registered.integer_codes[source];
            externals.integer_semantics[externals.index(external)] = scalar;
        }

        return external;
    }

    void bind_registered_types() {
        auto& strings{store_.strings()};
        for (auto const& [name, registered] : manifest_.types.entries) {
            auto const spelling{strings.intern(manifest_.types.cpp_types.spelling_id(
                manifest_.types.registered
                    .cpp_type[manifest_.types.registered.index(registered)]))};
            auto const spelling_text{str(spelling)};
            auto const separator{spelling_text.rfind("::")};
            auto const declared_name{
                strings.find(separator == std::string::npos
                                 ? std::string_view{spelling_text}
                                 : std::string_view{spelling_text}.substr(separator + 2))};
            std::optional<TypeId> match;
            if (auto const module{modules_by_name_.find(name)}; module != modules_by_name_.end()) {
                match = graph_.find_declared(module->second, declared_name);
            }
            if (!match) {
                auto const [begin, end]{graph_.declarations_by_spelling_.equal_range(spelling)};
                if (begin != end) {
                    if (std::next(begin) != end) {
                        throw std::invalid_argument{
                            std::format("Registered type '@{}' ambiguously matches multiple "
                                        "declarations of '{}'",
                                        str(name),
                                        spelling_text)};
                    }
                    match = begin->second;
                } else {
                    auto const [local_begin,
                                local_end]{declarations_by_name_.equal_range(spelling)};
                    if (local_begin != local_end && std::next(local_begin) == local_end) {
                        match = local_begin->second;
                    }
                }
            }
            if (match) {
                if (manifest_.types.registered
                        .semantics[manifest_.types.registered.index(registered)]
                        .kind() != lispb::ExternalScalarKind::none) {
                    throw std::invalid_argument{std::format(
                        "External scalar registration '@{}' matches a LispB declaration",
                        str(name))};
                }
                graph_.registered_types_.emplace(name, *match);
            } else {
                auto const id{add_type(
                    {.origin = TypeOrigin::registered_external, .name = name},
                    spelling,
                    external_type(manifest_.types.registered
                                      .semantics[manifest_.types.registered.index(registered)]))};
                graph_.registered_types_.emplace(name, id);
            }
        }
    }

    auto raw_external(StringId const name) -> TypeId {
        if (auto const found{raw_external_types_.find(name)}; found != raw_external_types_.end()) {
            return found->second;
        }
        auto const metadata{lispb::external_scalar_schema(manifest_.types, str(name))};
        // Keep occurrence qualifiers and emission dependencies on the resolved use.
        auto const spelling{lispb::native_spelling(str(name))};
        auto const id{add_type({.origin = TypeOrigin::cpp_spelling, .name = name},
                               text(spelling),
                               external_type(metadata.value_or(lispb::ExternalScalarId{})))};
        raw_external_types_.emplace(name, id);
        return id;
    }

    auto add_occurrence(TypeId const type,
                        lispb::cpp::CppTypeId const cpp_type,
                        lispb::PhysicalTypeUse const physical) -> ResolvedOccurrenceId {
        auto& occurrences{graph_.occurrences_};
        auto const id{occurrences.append()};
        auto const row{occurrences.index(id)};
        occurrences.type[row] = type;
        occurrences.cpp_type[row] = cpp_type;
        occurrences.physical_form[row] = physical.form;
        occurrences.object_spelling[row] = physical.object_spelling;
        occurrences.physical_flags[row] = physical.flags;
        return id;
    }

    auto bind_reference(lispb::TypeRefId const reference_id, lispb::ModuleHandle const module)
        -> ResolvedOccurrenceId {
        TypeGraph::ModuleTypeReference const key{module, reference_id};
        if (graph_.bindings_.contains(key)) {
            return graph_.resolved(module, reference_id);
        }
        auto const reference{reference_id};
        auto const found{graph_.find_reference(reference_id, module)};
        lispb::ResolvedCppTypeUse resolved;
        TypeId semantic_type;
        if (found) {
            semantic_type = *found;
            auto const spelling{str(graph_.cpp_spelling(*found))};
            auto& types{manifest_.types.cpp_types};
            if (spelling.empty()) {
                resolved.cpp_type = types.intern("");
                auto const plain{!store_.type_refs.nested[reference] &&
                                 str(store_.type_refs.suffix[reference]).empty()};
                resolved.physical.form =
                    plain ? lispb::PhysicalTypeForm::value : lispb::PhysicalTypeForm::unsupported;
                resolved.physical.flags.set_names_semantic_type(plain);
            } else {
                auto base{types.reference(types.intern(spelling))};
                auto const* logical{store_.type_refs.logical(reference)};
                if (logical && manifest_.types.find(logical->spelling)) {
                    base = lispb::resolve_type_use(reference, manifest_.types).cpp_type;
                } else {
                    std::string suffix;
                    if (store_.type_refs.nested[reference]) {
                        suffix += "::" + str(*store_.type_refs.nested[reference]);
                    }
                    suffix += str(store_.type_refs.suffix[reference]);
                    if (!suffix.empty()) {
                        base = types.decorate(base, "", suffix);
                    }
                }
                resolved.cpp_type = base;
                resolved.physical = lispb::classify_physical_type_use(types, base);
                resolved.physical.flags.set_names_semantic_type(
                    !store_.type_refs.nested[reference].has_value());
            }
        } else {
            if (store_.type_refs.logical(reference)) {
                throw std::invalid_argument{std::format("Unknown logical type reference: {}",
                                                        str(store_.type_refs.name[reference]))};
            }
            resolved = lispb::resolve_type_use(reference, manifest_.types);
            semantic_type = raw_external(store_.type_refs.name[reference]);
        }
        auto const result{add_occurrence(semantic_type, resolved.cpp_type, resolved.physical)};
        graph_.bindings_.emplace(key, result);
        return result;
    }

    auto resolve_ref(lispb::TypeRefId const reference, lispb::ModuleHandle const module) const
        -> ResolvedOccurrenceId {
        return graph_.resolved(module, reference);
    }
    auto resolve_cpp_occurrence(ResolvedOccurrenceId const target,
                                lispb::TypeRefId const reference_id,
                                lispb::ModuleHandle const module,
                                lispb::TypeReferenceRole const& location,
                                lispb::TypeReferenceKind const kind,
                                bool const record_signature,
                                bool const preserve_existing) -> ResolvedOccurrenceId {
        auto const node{graph_.occurrences().type[graph_.occurrences().index(target)]};
        if (graph_.origin(node) != TypeOrigin::declaration) {
            return target;
        }
        if (store_.strings().view(graph_.cpp_spelling(node)).empty()) {
            throw std::invalid_argument{
                std::format("Logical layout schema '{}' has no C++ owner for {}",
                            str(graph_.name(node)),
                            lispb::type_reference_role_text(store_.strings(), location))};
        }
        auto const* logical{store_.type_refs.logical(reference_id)};
        auto const registered_reference{logical && manifest_.types.find(logical->spelling)};
        if (graph_.module(node) == module || registered_reference ||
            (record_signature &&
             uses_cross_module_signature_forward_declaration(target, kind, graph_))) {
            return target;
        }
        auto& types{manifest_.types.cpp_types};
        auto const existing{
            types.dependencies(graph_.occurrences().cpp_type[graph_.occurrences().index(target)])};
        std::vector<lispb::cpp::TypeDependencyId> dependencies{existing.begin(), existing.end()};
        auto const dependency{types.dependency(str(graph_.cpp_spelling(node)),
                                               str(module_headers_.at(graph_.module(node))))};
        if (std::ranges::find(dependencies, dependency) == dependencies.end()) {
            dependencies.push_back(dependency);
        }
        auto const row{graph_.occurrences().index(target)};
        auto const cpp_type{
            types.with_dependencies(graph_.occurrences().cpp_type[row], dependencies)};
        if (!preserve_existing) {
            graph_.occurrences_.cpp_type[row] = cpp_type;
            return target;
        }
        if (cpp_type == graph_.occurrences().cpp_type[row]) {
            return target;
        }
        auto& occurrences{graph_.occurrences_};
        auto const occurrence{occurrences.append()};
        auto const new_row{occurrences.index(occurrence)};
        occurrences.type[new_row] = occurrences.type[row];
        occurrences.cpp_type[new_row] = cpp_type;
        occurrences.physical_form[new_row] = occurrences.physical_form[row];
        occurrences.object_spelling[new_row] = occurrences.object_spelling[row];
        occurrences.physical_flags[new_row] = occurrences.physical_flags[row];
        return occurrence;
    }

    void add_use(lispb::ModuleHandle const module,
                 lispb::DeclarationHandle const declaration,
                 lispb::TypeReferenceCategory const category,
                 ResolvedOccurrenceId const target,
                 lispb::TypeReferenceKind const kind = lispb::TypeReferenceKind::ordinary) {
        graph_.use_modules_.push_back(module);
        graph_.use_owners_.push_back(
            declaration.value
                ? graph_.find_declared(module, lispb::declaration_name(store_, declaration))
                : std::nullopt);
        graph_.use_categories_.push_back(category);
        graph_.use_targets_.push_back(target);
        graph_.use_kinds_.push_back(kind);
    }

    void resolve_type_uses() {
        for (auto const module_id : manifest_.modules) {
            if (module_id.kind() == lispb::ModuleKind::normal) {
                auto const module{module_id};
                auto const& links{store_.normal_modules.links[module]};
                if (!links.name.empty()) {
                    auto const key{graph_.occurrences().type[bind_reference(links.key, module)]};
                    for (auto const& table : links.tables) {
                        auto const target{bind_reference(table.type, module)};
                        auto const type{graph_.occurrences().type[target]};
                        if (graph_.origin(type) != TypeOrigin::declaration ||
                            graph_.source_declaration(type).kind() != DeclarationKind::soa ||
                            store_.soas.layout_only[graph_.source_declaration(type)]) {
                            throw std::invalid_argument{
                                std::format("Linked table '{}' requires a SoA owner", table.name)};
                        }
                        graph_.bindings_.at({module, table.type}) =
                            resolve_cpp_occurrence(target,
                                                   table.type,
                                                   module,
                                                   {},
                                                   TypeReferenceKind::ordinary,
                                                   false,
                                                   false);
                        if (table.layout == LinkedTable::Layout::Dense) {
                            auto const members{
                                store_.items(store_.soas.members[graph_.source_declaration(type)])};
                            auto const found{std::ranges::find_if(members, [&](auto member) {
                                return str(store_.soa_members.name[member]) == table.reverse;
                            })};
                            if (found == members.end() ||
                                store_.soa_members.kind[*found] != SoaMemberKind::array ||
                                graph_.occurrences().type[bind_reference(
                                    store_.soa_members.type[*found], graph_.module(type))] != key) {
                                throw std::invalid_argument{std::format(
                                    "Linked table '{}' requires a reverse key array '{}'",
                                    table.name,
                                    table.reverse)};
                            }
                        }
                    }
                }
                for (auto const declaration : store_.expanded_declarations(module)) {
                    lispb::visit_type_references(
                        store_,
                        declaration,
                        [&](lispb::TypeReferenceRole const& role,
                            lispb::TypeRefId const reference,
                            lispb::TypeReferenceKind const kind) {
                            auto const preserve_existing{
                                graph_.bindings_.contains({module_id, reference})};
                            auto target{bind_reference(reference, module_id)};
                            auto emitted{role.part != lispb::TypeReferencePart::relationship};
                            if (declaration.kind() == lispb::DeclarationKind::record) {
                                emitted = emitted &&
                                          store_.records.cpp_projection[declaration].has_value() &&
                                          (store_.records.layout[declaration] !=
                                               lispb::LayoutKind::packed ||
                                           role.category == lispb::TypeReferenceCategory::function);
                            } else if (declaration.kind() == lispb::DeclarationKind::tagged_union) {
                                auto const dependency{graph_.occurrences().type[target]};
                                emitted =
                                    !graph_.strings().view(graph_.cpp_spelling(dependency)).empty();
                            } else if (declaration.kind() == lispb::DeclarationKind::union_type) {
                                emitted =
                                    emitted &&
                                    store_.unions.cpp_projection[declaration].has_value() &&
                                    store_.unions.layout[declaration] != lispb::LayoutKind::packed;
                            } else if (declaration.kind() ==
                                           lispb::DeclarationKind::integer_scalar ||
                                       declaration.kind() ==
                                           lispb::DeclarationKind::linear_quantized ||
                                       declaration.kind() ==
                                           lispb::DeclarationKind::integer_varint ||
                                       declaration.kind() ==
                                           lispb::DeclarationKind::optional_sentinel ||
                                       declaration.kind() ==
                                           lispb::DeclarationKind::optional_presence_bit) {
                                emitted = false;
                            }
                            if (declaration.kind() == lispb::DeclarationKind::soa &&
                                role.category == lispb::TypeReferenceCategory::member &&
                                role.part == lispb::TypeReferencePart::direct) {
                                auto const soa{declaration};
                                auto const member{
                                    store_.items(store_.soas.members[soa])[role.index]};
                                emitted =
                                    store_.soa_members.kind[member] != lispb::SoaMemberKind::nested;
                            }
                            if (emitted) {
                                target = resolve_cpp_occurrence(target,
                                                                reference,
                                                                module_id,
                                                                role,
                                                                kind,
                                                                declaration.kind() ==
                                                                    lispb::DeclarationKind::record,
                                                                preserve_existing);
                            }
                            graph_.bindings_.at({module_id, reference}) = target;
                            add_use(module_id, declaration, role.category, target, kind);
                        });
                    auto registration = [&](lispb::TypeReferenceCategory const category,
                                            StringId const name) {
                        auto const registered{manifest_.types.find(store_.strings().view(name))};
                        if (!registered) {
                            return;
                        }
                        auto const semantic{graph_.find_registered(name)};
                        assert(semantic);
                        auto physical{lispb::classify_physical_type_use(
                            manifest_.types.cpp_types,
                            manifest_.types.registered
                                .cpp_type[manifest_.types.registered.index(*registered)])};
                        physical.flags.set_names_semantic_type(physical.form ==
                                                               lispb::PhysicalTypeForm::value);
                        add_use(module_id,
                                declaration,
                                category,
                                add_occurrence(
                                    *semantic,
                                    manifest_.types.registered
                                        .cpp_type[manifest_.types.registered.index(*registered)],
                                    physical));
                    };
                    auto functions =
                        [&](lispb::TypeReferenceCategory const category,
                            lispb::SchemaRange<lispb::FunctionSchemaId> const methods) {
                            for (auto const method_id : store_.items(methods)) {
                                auto const method{method_id};
                                for (auto const name :
                                     store_.items(store_.functions.dependencies[method])) {
                                    registration(category, name);
                                }
                            }
                        };
                    switch (declaration.kind()) {
                        case lispb::DeclarationKind::facade:
                            for (auto const name : store_.items(
                                     store_.facades.validation_dependencies[declaration])) {
                                registration(lispb::TypeReferenceCategory::validation_dependency,
                                             name);
                            }
                            break;
                        case lispb::DeclarationKind::record:
                            functions(lispb::TypeReferenceCategory::function,
                                      store_.records.functions[declaration]);
                            break;
                        case lispb::DeclarationKind::soa:
                            functions(lispb::TypeReferenceCategory::function,
                                      store_.soas.functions[declaration]);
                            functions(lispb::TypeReferenceCategory::const_view_function,
                                      store_.soas.const_view_functions[declaration]);
                            functions(lispb::TypeReferenceCategory::view_function,
                                      store_.soas.mutable_view_functions[declaration]);
                            break;
                        default:
                            break;
                    }
                }
            } else if (module_id.kind() == lispb::ModuleKind::settings) {
                auto const module{module_id};
                for (auto const setting_id :
                     store_.items(store_.settings_modules.settings_list[module])) {
                    auto const setting{setting_id};
                    auto const target{
                        bind_reference(store_.settings.value_type[setting], module_id)};
                    add_use(module_id, {}, lispb::TypeReferenceCategory::setting, target);
                }
            }
        }
    }

    auto relationship(std::optional<lispb::SemanticRelationId> const source,
                      lispb::ModuleHandle const module,
                      std::string_view const ctx) -> ResolvedOccurrenceId {
        if (!source) {
            return {};
        }
        auto const relation{*source};
        auto const target{resolve_ref(store_.semantic_relations.target[relation], module)};
        if (graph_.origin(graph_.occurrences().type[graph_.occurrences().index(target)]) !=
            TypeOrigin::declaration) {
            throw std::invalid_argument{std::format(
                "{} relationship target '{}' must resolve to a declared semantic type",
                ctx,
                str(store_.type_refs.name[store_.semantic_relations.target[relation]]))};
        }
        return target;
    }

    auto resolve_normal_definition(lispb::ModuleHandle const module_id,
                                   lispb::DeclarationHandle const source) -> TypeDefinitionId {
        auto& definitions{graph_.definitions_};
        auto const& occurrences{graph_.occurrences()};
        auto const& integer_scalars{definitions.integer_scalars};
        switch (source.kind()) {
            case lispb::DeclarationKind::enumeration: {
                auto& enums{definitions.enums};
                auto const& schemas{store_.enums};

                auto const result{enums.append()};
                auto const row{enums.index(result)};
                enums.domain[row] = graph_.enum_domains_.find(source);
                enums.underlying_type[row] =
                    schemas.underlying_type[source]
                        .transform([&](auto id) { return resolve_ref(id, module_id); })
                        .value_or(ResolvedOccurrenceId{});
                enums.bit_width[row] = schemas.bit_width[source];
                return result;
            }
            case lispb::DeclarationKind::integer_scalar: {
                auto const& schemas{store_.integer_scalars};
                auto const& codes{store_.packed_named_codes};

                auto minimum{schemas.minimum_value[source]};
                auto maximum{schemas.maximum_value[source]};
                for (auto const code_id : store_.items(schemas.named_codes[source])) {
                    auto const code{code_id};
                    if (codes.value[code] < minimum) {
                        minimum = codes.value[code];
                    }
                    if (maximum < codes.value[code]) {
                        maximum = codes.value[code];
                    }
                }
                auto& scalars{definitions.integer_scalars};
                auto const result{scalars.append()};
                auto const scalar_index{scalars.index(result)};
                scalars.signedness[scalar_index] = schemas.signedness[source];
                scalars.minimum_value[scalar_index] = schemas.minimum_value[source];
                scalars.maximum_value[scalar_index] = schemas.maximum_value[source];
                scalars.bit_width[scalar_index] =
                    schemas.bit_width[source].value_or(*lispb::minimum_packed_integer_bits(
                        minimum, maximum, schemas.signedness[source]));
                scalars.named_codes[scalar_index] = schemas.named_codes[source];
                scalars.relationship[scalar_index] =
                    relationship(schemas.relationship[source], module_id, "Integer scalar");
                if (auto const& projection{schemas.cpp_projection[source]};
                    projection && projection->storage.value != 0) {
                    scalars.cpp_representation[scalar_index] =
                        resolve_ref(projection->storage, module_id);
                }
                return result;
            }
            case lispb::DeclarationKind::linear_quantized: {
                auto& types{definitions.linear_quantized};
                auto const& schemas{store_.linear_quantizeds};

                auto const scalar{resolve_ref(schemas.source[source], module_id)};
                if (!integer_domain(graph_, occurrences.type[occurrences.index(scalar)])) {
                    throw std::invalid_argument{std::format(
                        "Linear quantization '{}' source must have a declared integer domain",
                        str(schemas.name[source]))};
                }
                auto const result{types.append()};
                auto const row{types.index(result)};
                types.source[row] = scalar;
                types.bit_width[row] = schemas.bit_width[source];
                types.reserved_codes[row] = schemas.reserved_codes[source];
                return result;
            }
            case lispb::DeclarationKind::integer_varint: {
                auto& types{definitions.integer_varints};
                auto const& schemas{store_.integer_varints};

                auto const scalar{resolve_ref(schemas.source[source], module_id)};
                if (!integer_domain(graph_, occurrences.type[occurrences.index(scalar)])) {
                    throw std::invalid_argument{std::format(
                        "Integer varint '{}' source must have a declared integer domain",
                        str(schemas.name[source]))};
                }
                auto const result{types.append()};
                auto const row{types.index(result)};
                types.source[row] = scalar;
                return result;
            }
            case lispb::DeclarationKind::fixed_point: {
                auto& points{definitions.fixed_points};
                auto const& schemas{store_.fixed_points};

                auto const result{points.append()};
                auto const row{points.index(result)};
                points.form[row] = schemas.form[source];
                points.signedness[row] = schemas.signedness[source];
                points.total_bits[row] = schemas.total_bits[source];
                points.fractional_bits[row] = schemas.fractional_bits[source];
                points.rounding[row] = schemas.rounding[source];
                if (schemas.form[source] == lispb::FixedPointForm::range) {
                    points.value_range[row] = {*schemas.minimum_value[source],
                                               *schemas.maximum_value[source]};
                }
                return result;
            }
            case lispb::DeclarationKind::mini_float: {
                auto& floats{definitions.mini_floats};
                auto const& schemas{store_.mini_floats};

                auto const result{floats.append()};
                auto const row{floats.index(result)};
                floats.sign_bits[row] = schemas.sign_bits[source];
                floats.exponent_bits[row] = schemas.exponent_bits[source];
                floats.significand_bits[row] = schemas.significand_bits[source];
                return result;
            }
            case lispb::DeclarationKind::optional_sentinel: {
                auto& types{definitions.optional_sentinels};
                auto const& schemas{store_.optional_sentinels};

                auto const resolved{resolve_ref(schemas.source[source], module_id)};
                auto const scalar{
                    integer_domain(graph_, occurrences.type[occurrences.index(resolved)])};
                if (!scalar) {
                    throw std::invalid_argument{
                        std::format("Optional sentinel representation '{}' source must have a "
                                    "declared integer domain",
                                    str(schemas.name[source]))};
                }
                auto const codes{
                    store_.items(integer_scalars.named_codes[integer_scalars.index(*scalar)])};
                auto const sentinel{std::ranges::find_if(codes, [&](auto id) {
                    return store_.packed_named_codes.name[id] == schemas.sentinel[source];
                })};
                if (sentinel == codes.end() || !store_.packed_named_codes.sentinel[*sentinel]) {
                    throw std::invalid_argument{std::format(
                        "Optional sentinel representation '{}' must name a source sentinel code",
                        str(schemas.name[source]))};
                }
                auto const result{types.append()};
                auto const row{types.index(result)};
                types.source[row] = resolved;
                types.sentinel_name[row] = schemas.sentinel[source];
                types.sentinel_value[row] = store_.packed_named_codes.value[*sentinel];
                types.bit_width[row] = integer_scalars.bit_width[integer_scalars.index(*scalar)];
                return result;
            }
            case lispb::DeclarationKind::optional_presence_bit: {
                auto& types{definitions.optional_presence_bits};
                auto const& schemas{store_.optional_presence_bits};

                auto const resolved{resolve_ref(schemas.source[source], module_id)};
                auto const scalar{
                    integer_domain(graph_, occurrences.type[occurrences.index(resolved)])};
                if (!scalar) {
                    throw std::invalid_argument{
                        std::format("Optional presence-bit representation '{}' source must have a "
                                    "declared integer domain",
                                    str(schemas.name[source]))};
                }
                auto const result{types.append()};
                auto const row{types.index(result)};
                types.source[row] = resolved;
                auto const payload_bits{integer_scalars.bit_width[integer_scalars.index(*scalar)]};
                types.payload_bits[row] = payload_bits;
                types.encoded_bits[row] = payload_bits + 1;
                return result;
            }

            case lispb::DeclarationKind::record:
            case lispb::DeclarationKind::tagged_union:
            case lispb::DeclarationKind::union_type: {
                auto const record{source.kind() == lispb::DeclarationKind::record};
                auto const tagged{source.kind() == lispb::DeclarationKind::tagged_union};
                auto const children{record   ? store_.records.members[source]
                                    : tagged ? store_.tagged_unions.cases[source]
                                             : store_.unions.alternatives[source]};
                std::vector<ChildOccurrenceId> resolved_children;
                auto& values{definitions.children};
                auto const& authored{store_.child_occurrences};
                for (auto const child : store_.items(children)) {
                    auto const id{values.append()};
                    auto const row{values.index(id)};
                    values.source[row] = child;
                    values.name[row] = authored.name[child];
                    values.reserved[row] =
                        authored.kind[child] == lispb::ChildOccurrenceKind::reserved;
                    if (!values.reserved[row] && (!tagged || authored.type[child].value != 0)) {
                        values.semantic_type[row] = resolve_ref(authored.type[child], module_id);
                        if (!values.name[row].value) {
                            values.name[row] = graph_.name(
                                occurrences.type[occurrences.index(values.semantic_type[row])]);
                        }
                    }
                    values.count[row] = authored.count[child];
                    values.relationship[row] =
                        relationship(authored.relationship[child], module_id, "Child occurrence");
                    values.bits[row] = authored.bits[child];
                    values.case_label[row] = authored.case_label[child];
                    values.tag[row] = authored.tag[child];
                    values.default_value[row] = authored.default_value[child];
                    resolved_children.push_back(id);
                }
                auto set_layout = [&](auto& types, auto const& schemas, TypeDefinitionId const id) {
                    auto const row{types.index(id)};
                    types.layout[row] = schemas.layout[source];
                    types.bits[row] = schemas.bits[source];
                    auto const projection{schemas.cpp_projection[source]};
                    if (projection && projection->storage.value != 0) {
                        types.storage_type[row] = resolve_ref(projection->storage, module_id);
                    }
                };
                if (tagged) {
                    auto const& schemas{store_.tagged_unions};
                    auto& types{definitions.tagged_unions};
                    auto const tag{values.append()};
                    values.name[tag] = text("kind");
                    values.semantic_type[tag] = resolve_ref(schemas.tag_type[source], module_id);
                    auto const& domains{graph_.enum_domains()};
                    auto const domain{domains.find(schemas.tag_enum[source])};
                    auto const enumerators{domains.values(domain)};
                    std::vector<std::uint64_t> codes;
                    codes.reserve(resolved_children.size());
                    for (auto const value : store_.items(schemas.case_values[source])) {
                        auto const found{std::ranges::find(enumerators, value)};
                        assert(found != enumerators.end());
                        auto const code{domains.code(
                            domain, static_cast<std::size_t>(found - enumerators.begin()))};
                        assert(code && !code->negative);
                        codes.push_back(code->magnitude);
                    }
                    auto const id{types.append(tag, resolved_children, codes)};
                    types.bits[id] = schemas.bits[source];
                    if (auto const cpp{schemas.cpp_projection[source]};
                        cpp && cpp->storage.value != 0) {
                        types.storage_type[id] = resolve_ref(cpp->storage, module_id);
                    }
                    return id;
                }
                if (record) {
                    auto const id{definitions.records.append()};
                    definitions.records.set_members(id, resolved_children);
                    set_layout(definitions.records, store_.records, id);
                    auto const row{definitions.records.index(id)};
                    definitions.records.invalid_raw_value[row] =
                        store_.records.invalid_value[source];
                    definitions.records.bit_order[row] = store_.records.bit_order[source].value_or(
                        lispb::PackedBitOrder::least_significant_first);
                    return id;
                }
                auto const id{definitions.unions.append()};
                definitions.unions.set_alternatives(id, resolved_children);
                set_layout(definitions.unions, store_.unions, id);
                return id;
            }
            case lispb::DeclarationKind::soa: {
                auto& column_definitions{definitions.soa_columns};
                auto const& members{store_.soa_members};
                auto& soas{definitions.soas};

                std::vector<SoaColumnId> columns;
                for (auto const member_id : store_.items(store_.soas.members[source])) {
                    auto const member{member_id};
                    auto const resolved{resolve_ref(members.type[member], module_id)};
                    auto const column{column_definitions.append()};
                    auto const row{column_definitions.index(column)};
                    column_definitions.semantic_type[row] = resolved;
                    column_definitions.relationship[row] =
                        relationship(members.relationship[member],
                                     module_id,
                                     std::format("SOA '{}' member '{}'",
                                                 str(store_.soas.name[source]),
                                                 str(members.name[member])));
                    columns.push_back(column);
                }
                auto const result{soas.append()};
                auto const row{soas.index(result)};
                soas.set_columns(result, columns);
                soas.equivalent_type[row] =
                    store_.soas.equivalent_type[source]
                        .transform([&](auto id) { return resolve_ref(id, module_id); })
                        .value_or(ResolvedOccurrenceId{});
                return result;
            }
            case lispb::DeclarationKind::facade: {
                auto const definition{definitions.facades.append()};
                definitions.facades.source[definitions.facades.index(definition)] = source;
                return definition;
            }
            default:
                std::unreachable();
        }
    }

    void resolve_definitions(bool const primary_pass) {
        for (auto const declaration : declarations_) {
            auto const source{graph_.source_declaration(declaration)};
            auto const primary{source.kind() == lispb::DeclarationKind::enumeration ||
                               source.kind() == lispb::DeclarationKind::integer_scalar};
            if (primary != primary_pass) {
                continue;
            }
            graph_.definitions_ids_[declaration.value] =
                resolve_normal_definition(graph_.module(declaration), source);
        }
    }

    void validate_nested_soa_types() const {
        auto const& members{store_.soa_members};
        auto const& occurrences{graph_.occurrences()};
        enum class VisitState : std::uint8_t { unvisited, active, complete };
        std::vector<VisitState> states(graph_.types().size(), VisitState::unvisited);
        auto visit = [&](auto&& self, TypeId const type) -> void {
            auto& state{states[type.value]};
            if (state == VisitState::complete) {
                return;
            }
            if (state == VisitState::active) {
                throw std::invalid_argument{
                    std::format("Cyclic nested SOA: {}", str(graph_.name(type)))};
            }
            state = VisitState::active;
            auto const schema{graph_.source_declaration(type)};
            auto const module{graph_.module(type)};
            for (auto const member : store_.items(store_.soas.members[schema])) {
                auto const row{members.index(member)};
                if (members.kind[row] != lispb::SoaMemberKind::nested) {
                    continue;
                }
                auto const occurrence{graph_.resolved(module, members.type[row])};
                auto const use{occurrences.index(occurrence)};
                auto const nested{occurrences.type[use]};
                if (graph_.origin(nested) != TypeOrigin::declaration ||
                    graph_.source_declaration(nested).kind() != lispb::DeclarationKind::soa ||
                    occurrences.physical_form[use] != lispb::PhysicalTypeForm::value ||
                    occurrences.physical_flags[use].cv_qualified()) {
                    throw std::invalid_argument{std::format(
                        "Nested SOA member '{}' must reference a declared SOA value type",
                        str(members.name[row]))};
                }
                self(self, nested);
            }
            state = VisitState::complete;
        };
        for (auto const type : graph_.types()) {
            if (graph_.origin(type) == TypeOrigin::declaration &&
                graph_.source_declaration(type).kind() == lispb::DeclarationKind::soa) {
                visit(visit, type);
            }
        }
    }

    void validate_aggregate_cycle(TypeId const type,
                                  std::vector<std::uint8_t>& states,
                                  std::vector<TypeId>& path) const {
        if (states[type.value] == 2) {
            return;
        }
        if (states[type.value] == 1) {
            std::string message{"Illegal by-value aggregate cycle: "};
            auto const start{std::ranges::find(path, type)};
            for (auto current{start}; current != path.end(); ++current) {
                message += declaration_name(*current) + " -> ";
            }
            throw std::invalid_argument{message + declaration_name(type)};
        }
        states[type.value] = 1;
        path.push_back(type);
        auto const& occurrences{graph_.occurrences()};
        auto const& definitions{graph_.definitions_};
        auto const definition{graph_.definition(type)};
        auto follow = [&](ResolvedOccurrenceId const reference) {
            if (is_valid(reference) && occurrences.contains_value(reference)) {
                validate_aggregate_cycle(
                    occurrences.type[occurrences.index(reference)], states, path);
            }
        };
        switch ((definition).kind()) {
            case lispb::schema::TypeDefinitionKind::record: {
                for (auto const id : definitions.records.members_of(definition)) {
                    follow(definitions.children.semantic_type[definitions.children.index(id)]);
                }
                break;
            }
            case lispb::schema::TypeDefinitionKind::union_type: {
                for (auto const id : definitions.unions.alternatives_of(definition)) {
                    follow(definitions.children.semantic_type[definitions.children.index(id)]);
                }
                break;
            }
            case TypeDefinitionKind::tagged_union:
                for (auto const id : definitions.tagged_unions.cases_of(definition)) {
                    follow(definitions.children.semantic_type[id]);
                }
                break;

            default:
                break;
        }
        path.pop_back();
        states[type.value] = 2;
    }

    void validate_aggregate_cycles() const {
        auto const count{graph_.types().size()};
        std::vector<std::uint8_t> states(count);
        std::vector<TypeId> path;
        for (std::uint32_t index{}; index < count; ++index) {
            validate_aggregate_cycle(TypeId{index}, states, path);
        }
    }

    void validate_discriminators() const {
        auto const& definitions{graph_.definitions()};
        auto const& children{definitions.children};
        auto type_of = [&](ChildOccurrenceId const child) {
            auto const occurrence{children.semantic_type[children.index(child)]};
            return graph_.occurrences().type[graph_.occurrences().index(occurrence)];
        };
        for (auto const owner : graph_.types()) {
            auto const definition{graph_.definition(owner)};
            if (definition.kind() != TypeDefinitionKind::record) {
                continue;
            }
            auto const members{definitions.records.members_of(definition)};
            for (auto const member : members) {
                auto const row{children.index(member)};
                if (!children.tag[row]) {
                    continue;
                }
                if (children.reserved[row] || children.count[row]) {
                    throw std::invalid_argument{
                        std::format("A discriminator requires a scalar union occurrence: {}",
                                    str(children.name[row]))};
                }
                auto const union_type{type_of(member)};
                if (graph_.definition(union_type).kind() != TypeDefinitionKind::union_type) {
                    throw std::invalid_argument{
                        std::format("Only a union member can bind a discriminator: {}",
                                    str(children.name[row]))};
                }
                auto const tag{std::ranges::find_if(members, [&](auto const sibling) {
                    return children.name[children.index(sibling)] == *children.tag[row];
                })};
                if (tag == members.end() || children.reserved[children.index(*tag)] ||
                    children.count[children.index(*tag)] ||
                    graph_.definition(type_of(*tag)).kind() != TypeDefinitionKind::enumeration) {
                    throw std::invalid_argument{
                        std::format("Union discriminator must name a scalar enum sibling: {}",
                                    str(*children.tag[row]))};
                }
                auto const domain{
                    definitions.enums
                        .domain[definitions.enums.index(graph_.definition(type_of(*tag)))]};
                auto const enumerators{graph_.enum_domains().values(domain)};
                std::set<StringId> mappings;
                for (auto const alternative :
                     definitions.unions.alternatives_of(graph_.definition(union_type))) {
                    auto const alternative_row{children.index(alternative)};
                    auto const label{children.case_label[alternative_row].value_or(
                        graph_.name(type_of(alternative)))};
                    auto const value{std::ranges::find_if(enumerators, [&](auto const enumerator) {
                        return store_.enumerators.name[enumerator] == label;
                    })};
                    if (value == enumerators.end() || store_.enumerators.sentinel[*value] ||
                        *value == graph_.enum_domains()
                                      .count_value[graph_.enum_domains().index(domain)] ||
                        !mappings.insert(label).second) {
                        throw std::invalid_argument{std::format(
                            "Union case must uniquely map a live discriminator enumerator: {}",
                            str(label))};
                    }
                }
            }
        }
    }

    void build_edges() {
        std::vector<lispb::detail::TypeDependencyEdge> edges;
        auto const count{graph_.types().size()};
        auto const& definitions{graph_.definitions_};
        auto const& occurrences{graph_.occurrences()};
        for (std::uint32_t index{}; index < count; ++index) {
            auto const owner{TypeId{index}};
            auto const definition{graph_.definitions_ids_[index]};
            auto add = [&](TypeId const dependency) {
                assert(lispb::schema::is_valid(dependency));
                if (dependency != owner) {
                    edges.emplace_back(owner, dependency);
                }
            };
            auto add_occurrence = [&](ResolvedOccurrenceId occurrence) {
                add(occurrences.type[occurrence]);
            };
            auto add_relationship = [&](ResolvedOccurrenceId relationship) {
                if (is_valid(relationship)) {
                    add_occurrence(relationship);
                }
            };
            switch (definition.kind()) {
                case TypeDefinitionKind::enumeration: {
                    if (auto const underlying{definitions.enums.underlying_type[definition]};
                        is_valid(underlying)) {
                        add_occurrence(underlying);
                    }
                    break;
                }
                case TypeDefinitionKind::facade: {
                    auto const& facades{definitions.facades};
                    auto const source{facades.source[facades.index(definition)]};
                    auto const module{graph_.module(owner)};
                    auto add_reference = [&](lispb::TypeRefId reference) {
                        add_occurrence(graph_.resolved(module, reference));
                    };
                    add_reference(store_.facades.target_type[source]);
                    for (auto const method : store_.items(store_.facades.methods[source])) {
                        add_reference(store_.facade_methods.return_type[method]);
                        for (auto const parameter :
                             store_.items(store_.facade_methods.parameters[method])) {
                            add_reference(store_.parameters.type[parameter]);
                        }
                    }
                    break;
                }
                case TypeDefinitionKind::integer_scalar: {
                    auto const& scalars{definitions.integer_scalars};
                    if (auto const representation{scalars.cpp_representation[definition]};
                        is_valid(representation)) {
                        add_occurrence(representation);
                    }
                    add_relationship(scalars.relationship[definition]);
                    break;
                }
                case TypeDefinitionKind::linear_quantized:
                    add_occurrence(definitions.linear_quantized.source[definition]);
                    break;
                case TypeDefinitionKind::integer_varint:
                    add_occurrence(definitions.integer_varints.source[definition]);
                    break;
                case TypeDefinitionKind::optional_sentinel:
                    add_occurrence(definitions.optional_sentinels.source[definition]);
                    break;
                case TypeDefinitionKind::optional_presence_bit:
                    add_occurrence(definitions.optional_presence_bits.source[definition]);
                    break;
                case TypeDefinitionKind::record: {
                    auto const& members{definitions.children};
                    for (auto const member : definitions.records.members_of(definition)) {
                        if (!members.reserved[member]) {
                            add_occurrence(members.semantic_type[member]);
                        }
                        add_relationship(members.relationship[member]);
                    }
                    break;
                }
                case TypeDefinitionKind::union_type:
                    for (auto const member : definitions.unions.alternatives_of(definition)) {
                        add_occurrence(definitions.children.semantic_type[member]);
                    }
                    break;
                case TypeDefinitionKind::tagged_union:
                    add_occurrence(definitions.children
                                       .semantic_type[definitions.tagged_unions.tag[definition]]);
                    for (auto const member : definitions.tagged_unions.cases_of(definition)) {
                        if (auto const payload{definitions.children.semantic_type[member]};
                            is_valid(payload)) {
                            add_occurrence(payload);
                        }
                    }
                    break;
                case TypeDefinitionKind::soa: {
                    auto const& columns{definitions.soa_columns};
                    if (auto const equivalent{definitions.soas.equivalent_type[definition]};
                        is_valid(equivalent)) {
                        add_occurrence(equivalent);
                    }
                    for (auto const column : definitions.soas.columns_of(definition)) {
                        add_occurrence(columns.semantic_type[column]);
                        add_relationship(columns.relationship[column]);
                    }
                    break;
                }
                default:
                    break;
            }
        }
        for (auto const use : graph_.type_uses()) {
            auto const owner{graph_.owner(use)};
            if (owner &&
                graph_.use_categories_[use.value] == lispb::TypeReferenceCategory::function &&
                graph_.definition(*owner).kind() == TypeDefinitionKind::record) {
                auto const target{occurrences.type[graph_.target(use)]};
                if (target != *owner) {
                    edges.emplace_back(*owner, target);
                }
            }
        }
        std::ranges::stable_sort(edges, {}, &lispb::detail::TypeDependencyEdge::owner);
        graph_.dependency_ranges_.resize(count);
        auto edge{edges.begin()};
        for (std::uint32_t index{}; index < count; ++index) {
            auto& range{graph_.dependency_ranges_[index]};
            range.begin = static_cast<std::uint32_t>(graph_.dependencies_.size());
            while (edge != edges.end() && edge->owner.value == index) {
                auto const dependency{edge->target};
                auto const current{std::span{graph_.dependencies_}.subspan(range.begin)};
                if (std::ranges::find(current, dependency) == current.end()) {
                    graph_.dependencies_.push_back(dependency);
                    ++range.count;
                }
                ++edge;
            }
        }
    }

    lispb::Manifest const& manifest_;
    lispb::Declarations& store_;
    TypeGraph graph_;
    std::vector<TypeId> declarations_;
    std::map<lispb::ModuleHandle, StringId> module_headers_;
    std::map<StringId, lispb::ModuleHandle> modules_by_name_;
    std::multimap<StringId, TypeId> declarations_by_name_;
    std::map<StringId, TypeId> raw_external_types_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto TypeGraph::index(TypeId const id) const -> std::uint32_t {
    assert(lispb::schema::is_valid(id) && id.value < definitions_ids_.size());
    return id.value;
}
auto TypeGraph::index(TypeUseId const id) const -> std::uint32_t {
    assert(id.value < use_modules_.size());
    return id.value;
}
auto TypeGraph::origin(TypeId const id) const -> TypeOrigin {
    return origins_[index(id)];
}
auto TypeGraph::module_name(TypeId const id) const -> StringId {
    return module_names_[index(id)];
}
auto TypeGraph::namespace_name(TypeId const id) const -> StringId {
    return namespace_names_[index(id)];
}
auto TypeGraph::name(TypeId const id) const -> StringId {
    return names_[index(id)];
}
auto TypeGraph::cpp_spelling(TypeId const id) const -> StringId {
    return cpp_spellings_[index(id)];
}
auto TypeGraph::definition(TypeId const id) const -> TypeDefinitionId {
    return definitions_ids_[index(id)];
}
auto TypeGraph::module(TypeId const id) const -> lispb::ModuleHandle {
    return modules_[index(id)];
}
auto TypeGraph::source_declaration(TypeId const id) const -> lispb::DeclarationHandle {
    return source_declarations_[index(id)];
}
auto TypeGraph::module(TypeUseId const id) const -> lispb::ModuleHandle {
    return use_modules_[index(id)];
}
auto TypeGraph::owner(TypeUseId const id) const -> std::optional<TypeId> {
    return use_owners_[index(id)];
}
auto TypeGraph::kind(TypeUseId const id) const -> lispb::TypeReferenceKind {
    return use_kinds_[index(id)];
}
auto TypeGraph::target(TypeUseId const id) const -> ResolvedOccurrenceId {
    return use_targets_[index(id)];
}

auto TypeGraph::find_declared(lispb::ModuleHandle const module, StringId const name) const
    -> std::optional<TypeId> {
    auto const found{declarations_by_module_name_.find({module, name})};
    return found == declarations_by_module_name_.end() ? std::nullopt
                                                       : std::optional{found->second};
}
auto TypeGraph::find_registered(StringId const name) const -> std::optional<TypeId> {
    auto const found{registered_types_.find(name)};
    return found == registered_types_.end() ? std::nullopt : std::optional{found->second};
}
auto TypeGraph::find_reference(lispb::TypeRefId const reference_id,
                               lispb::ModuleHandle const module) const -> std::optional<TypeId> {
    auto const& references{declarations().type_refs};
    auto const identifier{references.name[reference_id]};
    if (auto const* logical{references.logical(reference_id)}) {
        if (logical->spelling != logical->name) {
            for (auto const type : types()) {
                if (origin(type) == TypeOrigin::declaration &&
                    module_name(type) == logical->module && name(type) == logical->name) {
                    return type;
                }
            }
            return std::nullopt;
        }
        auto const id{logical->name};
        auto const local{find_declared(module, id)};
        auto const registered{find_registered(id)};
        if (local && registered && local != registered) {
            throw std::invalid_argument{std::format("Ambiguous logical and registered type: {}",
                                                    strings().view(identifier))};
        }
        return local ? local : registered;
    }
    if (auto const local{find_declared(module, identifier)}) {
        return local;
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-multimap"
#endif
    auto const [begin, end]{declarations_by_spelling_.equal_range(identifier)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    return begin != end && std::next(begin) == end ? std::optional{begin->second} : std::nullopt;
}
auto TypeGraph::resolved(lispb::ModuleHandle const module, lispb::TypeRefId const reference) const
    -> ResolvedOccurrenceId {
    auto const found{bindings_.find({module, reference})};
    assert(found != bindings_.end());
    return found->second;
}
auto TypeGraph::dependencies_of(TypeId const id) const -> std::span<TypeId const> {
    assert(lispb::schema::is_valid(id) && id.value < definitions_ids_.size());
    auto const range{dependency_ranges_[id.value]};
    return std::span{dependencies_}.subspan(range.begin, range.count);
}
auto TypeGraph::declaration_module(lispb::DeclarationHandle declaration) const
    -> lispb::ModuleHandle {
    auto const found{std::ranges::find(source_declarations_, declaration)};
    assert(found != source_declarations_.end());
    return modules_[static_cast<std::size_t>(found - source_declarations_.begin())];
}

auto resolve_type_graph(lispb::Manifest const& manifest) -> TypeGraph {
    return TypeGraphBuilder{manifest}.build();
}

} // namespace lispb::schema
