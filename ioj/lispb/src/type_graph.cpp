#include <lispb/schema/type_graph.h>

#include "packed_value_internal.h"
#include "validation.h"
#include <ioj/expected.h>

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema.h>
#include <lispb/schema/child_occurrences.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/enum_schemas.h>
#include <lispb/schema/declarations/enumerator_schemas.h>
#include <lispb/schema/declarations/external_scalar_id.h>
#include <lispb/schema/declarations/external_scalar_kind.h>
#include <lispb/schema/declarations/facade_method_schemas.h>
#include <lispb/schema/declarations/facade_schemas.h>
#include <lispb/schema/declarations/function_schemas.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/integer_scalar_schemas.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_settings_store.h>
#include <lispb/schema/declarations/normal_module_schemas.h>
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
#include <lispb/schema/enum_types.h>
#include <lispb/schema/external_types.h>
#include <lispb/schema/facade_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/tagged_union_types.h>
#include <lispb/schema/type_definition_id.h>
#include <lispb/schema/type_definition_kind.h>
#include <lispb/schema/type_definitions.h>
#include <lispb/schema/type_identity.h>
#include <lispb/schema/type_origin.h>
#include <lispb/strings.h>
#include <lispb/type_dependency_edge.h>

#include <algorithm>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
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
    -> std::optional<lispb::LanguageKeyword> {
    if (graph.origin(node) != TypeOrigin::declaration) {
        return std::nullopt;
    }
    switch (graph.definition(node).kind()) {
        case TypeDefinitionKind::facade:
            return lispb::LanguageKeyword::class_;
        case TypeDefinitionKind::soa:
        case TypeDefinitionKind::record:
        case TypeDefinitionKind::tagged_union:
        case TypeDefinitionKind::integer_scalar:
            return lispb::LanguageKeyword::struct_;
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

    auto build(Diagnostics& diagnostics) -> ErrorOr<TypeGraph> {
        using Result = ErrorOr<TypeGraph>;

        if (auto error{declare_types(diagnostics)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        graph_.enum_domains_ = analyze_enum_domains(manifest_);
        if (auto error{bind_registered_types(diagnostics)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (auto error{resolve_type_uses(diagnostics)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (auto error{lispb::detail::validate_integer_domains(diagnostics, manifest_, graph_)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (auto error{resolve_definitions(diagnostics, true)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (auto error{validate_nested_soa_types(diagnostics)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        auto bodies{lispb::detail::validate_manifest(diagnostics, manifest_, graph_)};
        RETURN_IF_ERROR(bodies);
        graph_.bodies_ = std::move(*bodies);

        if (auto error{resolve_definitions(diagnostics, false)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (auto error{validate_aggregate_cycles(diagnostics)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        auto resolve_bit_layouts_result{resolve_bit_layouts(diagnostics, graph_)};
        if (!resolve_bit_layouts_result) {
            return ioj::err<Result>(resolve_bit_layouts_result.error());
        }
        graph_.bit_layouts_ = std::move(*resolve_bit_layouts_result);
        RETURN_IF_ERROR(resolve_packed_accessors(diagnostics));
        build_edges();
        graph_.complete_dependencies_ = lispb::detail::complete_dependencies(graph_);
        if (auto error{lispb::detail::validate_complete_definition_cycles(
                diagnostics, graph_, graph_.complete_dependencies_)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        return ioj::ok<Result>(std::move(graph_));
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

    auto declare_types(Diagnostics& diagnostics) -> DiagnosticId {
        for (auto const module_id : manifest_.modules) {
            auto const module_settings{store_.module_settings(module_id)};
            if (!modules_by_name_
                     .emplace(store_.module_settings_store.name[module_settings], module_id)
                     .second) {
                return diagnostics.add<DiagnosticKind::duplicate_module_name>(
                    {}, str(store_.module_settings_store.name[module_settings]));
            }
            module_headers_.emplace(module_id,
                                    text(lispb::module_include_path(str(
                                        store_.module_settings_store.header[module_settings]))));
            if (module_id.kind() != lispb::LanguageKeyword::schema_module) {
                continue;
            }
            auto const module{module_id};
            std::set<StringId> names;
            for (auto const source : store_.expanded_declarations(module)) {
                auto const name{lispb::declaration_name(store_, source)};
                if (!names.insert(name).second) {
                    return diagnostics.add<DiagnosticKind::duplicate_declaration_name>({},
                                                                                       str(name));
                }
                auto const kind{[&]() -> TypeDefinitionKind {
                    switch (source.kind()) {
                        case lispb::LanguageKeyword::enum_:
                            return TypeDefinitionKind::enumeration;
                        case lispb::LanguageKeyword::enum_array:
                            return TypeDefinitionKind::enum_array;
                        case lispb::LanguageKeyword::integer_scalar:
                            return TypeDefinitionKind::integer_scalar;
                        case lispb::LanguageKeyword::record:
                            return TypeDefinitionKind::record;
                        case lispb::LanguageKeyword::tagged_union:
                            return TypeDefinitionKind::tagged_union;
                        case lispb::LanguageKeyword::facade:
                            return TypeDefinitionKind::facade;
                        case lispb::LanguageKeyword::table:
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
                        case lispb::LanguageKeyword::record:
                            return store_.records.cpp_projection[source] != 0;
                        case lispb::LanguageKeyword::tagged_union:
                            return store_.tagged_unions.cpp_projection[source] != 0;
                        case lispb::LanguageKeyword::enum_:
                            return store_.enums.cpp_projection[source] != 0;
                        case lispb::LanguageKeyword::enum_array:
                            return store_.enum_arrays.cpp_projection[source] != 0;
                        case lispb::LanguageKeyword::integer_scalar:
                            return store_.integer_scalars.cpp_projection[source] != 0;
                        default:
                            return true;
                    }
                }()};
                declare(module_id, source, name, definition, has_physical_name);
            }
        }
        return {};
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

    auto bind_registered_types(Diagnostics& diagnostics) -> DiagnosticId {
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
                        return diagnostics.add<DiagnosticKind::ambiguous_registered_type>(
                            {}, str(name), spelling_text);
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
                    return diagnostics.add<
                        DiagnosticKind::external_scalar_registration_matches_a_lispb_declaration>(
                        {}, str(name));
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
        return {};
    }

    auto raw_external(Diagnostics& diagnostics, StringId const name) -> ErrorOr<TypeId> {
        using Result = ErrorOr<TypeId>;

        if (auto const found{raw_external_types_.find(name)}; found != raw_external_types_.end()) {
            return ioj::ok<Result>(found->second);
        }
        auto external_scalar_schema_result{
            lispb::external_scalar_schema(diagnostics, manifest_.types, str(name))};
        if (!external_scalar_schema_result) {
            return ioj::err<Result>(external_scalar_schema_result.error());
        }
        auto const metadata{*external_scalar_schema_result};
        // Keep occurrence qualifiers and emission dependencies on the resolved use.
        auto const spelling{lispb::native_spelling(str(name))};
        auto const id{add_type({.origin = TypeOrigin::cpp_spelling, .name = name},
                               text(spelling),
                               external_type(metadata.value_or(lispb::ExternalScalarId{})))};
        raw_external_types_.emplace(name, id);
        return ioj::ok<Result>(id);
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

    auto bind_reference(Diagnostics& diagnostics,
                        lispb::TypeRefId const reference_id,
                        lispb::ModuleHandle const module) -> ErrorOr<ResolvedOccurrenceId> {
        using Result = ErrorOr<ResolvedOccurrenceId>;

        TypeGraph::ModuleTypeReference const key{module, reference_id};
        if (graph_.bindings_.contains(key)) {
            return ioj::ok<Result>(graph_.resolved(module, reference_id));
        }
        auto const reference{reference_id};
        auto found_result{graph_.find_reference(diagnostics, reference_id, module)};
        if (!found_result) {
            return ioj::err<Result>(found_result.error());
        }
        auto const found{*found_result};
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
                    auto resolve_type_use_result{
                        lispb::resolve_type_use(diagnostics, reference, manifest_.types)};
                    if (!resolve_type_use_result) {
                        return ioj::err<Result>(resolve_type_use_result.error());
                    }
                    base = resolve_type_use_result->cpp_type;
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
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::unknown_logical_type_reference>(
                        {}, str(store_.type_refs.name[reference])));
            }
            auto resolve_type_use_result2{
                lispb::resolve_type_use(diagnostics, reference, manifest_.types)};
            if (!resolve_type_use_result2) {
                return ioj::err<Result>(resolve_type_use_result2.error());
            }
            resolved = *resolve_type_use_result2;
            auto raw_external_result{raw_external(diagnostics, store_.type_refs.name[reference])};
            if (!raw_external_result) {
                return ioj::err<Result>(raw_external_result.error());
            }
            semantic_type = *raw_external_result;
        }
        auto const result{add_occurrence(semantic_type, resolved.cpp_type, resolved.physical)};
        graph_.bindings_.emplace(key, result);
        return ioj::ok<Result>(result);
    }

    auto resolve_ref(lispb::TypeRefId const reference, lispb::ModuleHandle const module) const
        -> ResolvedOccurrenceId {
        return graph_.resolved(module, reference);
    }
    auto resolve_cpp_occurrence(Diagnostics& diagnostics,
                                ResolvedOccurrenceId const target,
                                lispb::TypeRefId const reference_id,
                                lispb::ModuleHandle const module,
                                lispb::TypeReferenceRole const& location,
                                lispb::TypeReferenceKind const kind,
                                bool const record_signature,
                                bool const preserve_existing) -> ErrorOr<ResolvedOccurrenceId> {
        using Result = ErrorOr<ResolvedOccurrenceId>;

        auto const node{graph_.occurrences().type[graph_.occurrences().index(target)]};
        if (graph_.origin(node) != TypeOrigin::declaration) {
            return ioj::ok<Result>(target);
        }
        if (store_.strings().view(graph_.cpp_spelling(node)).empty()) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::missing_cpp_owner>(
                {},
                str(graph_.name(node)),
                lispb::type_reference_role_text(store_.strings(), location)));
        }
        auto const* logical{store_.type_refs.logical(reference_id)};
        auto const registered_reference{logical && manifest_.types.find(logical->spelling)};
        if (graph_.module(node) == module || registered_reference ||
            (record_signature &&
             uses_cross_module_signature_forward_declaration(target, kind, graph_))) {
            return ioj::ok<Result>(target);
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
            return ioj::ok<Result>(target);
        }
        if (cpp_type == graph_.occurrences().cpp_type[row]) {
            return ioj::ok<Result>(target);
        }
        auto& occurrences{graph_.occurrences_};
        auto const occurrence{occurrences.append()};
        auto const new_row{occurrences.index(occurrence)};
        occurrences.type[new_row] = occurrences.type[row];
        occurrences.cpp_type[new_row] = cpp_type;
        occurrences.physical_form[new_row] = occurrences.physical_form[row];
        occurrences.object_spelling[new_row] = occurrences.object_spelling[row];
        occurrences.physical_flags[new_row] = occurrences.physical_flags[row];
        return ioj::ok<Result>(occurrence);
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

    auto resolve_type_uses(Diagnostics& diagnostics) -> DiagnosticId {
        for (auto const module_id : manifest_.modules) {
            if (module_id.kind() == lispb::LanguageKeyword::schema_module) {
                auto const module{module_id};
                for (auto const declaration : store_.expanded_declarations(module)) {
                    auto bind_use = [&](lispb::TypeReferenceRole const& role,
                                        lispb::TypeRefId const reference,
                                        lispb::TypeReferenceKind const kind) -> DiagnosticId {
                        auto const preserve_existing{
                            graph_.bindings_.contains({module_id, reference})};
                        auto target_result{bind_reference(diagnostics, reference, module_id)};
                        if (!target_result) {
                            return target_result.error();
                        }
                        auto target{*target_result};
                        auto emitted{role.part != lispb::TypeReferencePart::relationship};
                        if (declaration.kind() == lispb::LanguageKeyword::record) {
                            emitted = emitted && store_.records.cpp_projection[declaration] != 0 &&
                                      (!store_.records.packed[declaration] ||
                                       role.category == lispb::TypeReferenceCategory::function);
                        } else if (declaration.kind() == lispb::LanguageKeyword::enum_array) {
                            emitted = store_.enum_arrays.cpp_projection[declaration] != 0;
                        } else if (declaration.kind() == lispb::LanguageKeyword::tagged_union) {
                            auto const dependency{graph_.occurrences().type[target]};
                            emitted =
                                !graph_.strings().view(graph_.cpp_spelling(dependency)).empty();
                        } else if (declaration.kind() == lispb::LanguageKeyword::integer_scalar) {
                            emitted = false;
                        }
                        if (declaration.kind() == lispb::LanguageKeyword::table &&
                            role.category == lispb::TypeReferenceCategory::member &&
                            role.part == lispb::TypeReferencePart::direct) {
                            emitted = !graph_.nested_table(target).value;
                        }
                        if (emitted) {
                            auto resolve_cpp_occurrence_result{resolve_cpp_occurrence(
                                diagnostics,
                                target,
                                reference,
                                module_id,
                                role,
                                kind,
                                declaration.kind() == lispb::LanguageKeyword::record,
                                preserve_existing)};
                            if (!resolve_cpp_occurrence_result) {
                                return resolve_cpp_occurrence_result.error();
                            }
                            target = *resolve_cpp_occurrence_result;
                        }
                        graph_.bindings_.at({module_id, reference}) = target;
                        add_use(module_id, declaration, role.category, target, kind);
                        return {};
                    };
                    if (auto error{lispb::visit_type_references(store_, declaration, bind_use)};
                        error.value) {
                        return error;
                    }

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
                        case lispb::LanguageKeyword::facade:
                            for (auto const name : store_.items(
                                     store_.facades.validation_dependencies[declaration])) {
                                registration(lispb::TypeReferenceCategory::validation_dependency,
                                             name);
                            }
                            break;
                        case lispb::LanguageKeyword::record:
                            functions(lispb::TypeReferenceCategory::function,
                                      store_.records.functions[declaration]);
                            break;
                        case lispb::LanguageKeyword::table:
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
            } else if (module_id.kind() == lispb::LanguageKeyword::settings_module) {
                auto const module{module_id};
                for (auto const setting_id :
                     store_.items(store_.settings_modules.settings_list[module])) {
                    auto const setting{setting_id};
                    auto target_result{bind_reference(
                        diagnostics, store_.settings.value_type[setting], module_id)};
                    if (!target_result) {
                        return target_result.error();
                    }
                    auto const target{*target_result};
                    add_use(module_id, {}, lispb::TypeReferenceCategory::setting, target);
                }
            }
        }
        return {};
    }

    auto relationship(Diagnostics& diagnostics,
                      std::optional<lispb::SemanticRelationId> const source,
                      lispb::ModuleHandle const module,
                      std::string_view const ctx) -> ErrorOr<ResolvedOccurrenceId> {
        using Result = ErrorOr<ResolvedOccurrenceId>;

        if (!source) {
            return ioj::ok<Result>(ResolvedOccurrenceId{});
        }
        auto const relation{*source};
        auto const target{resolve_ref(store_.semantic_relations.target[relation], module)};
        if (graph_.origin(graph_.occurrences().type[graph_.occurrences().index(target)]) !=
            TypeOrigin::declaration) {
            return ioj::err<Result>(
                diagnostics.add<
                    DiagnosticKind::relationship_target_must_resolve_to_a_declared_semantic_type>(
                    {},
                    ctx,
                    str(store_.type_refs.name[store_.semantic_relations.target[relation]])));
        }
        return ioj::ok<Result>(target);
    }

    static auto enum_array_field_names(Diagnostics& diagnostics,
                                       TypeGraph const& graph,
                                       ResolvedOccurrenceId index)
        -> ErrorOr<std::vector<StringId>> {
        using Result = ErrorOr<std::vector<StringId>>;

        auto const& definitions{graph.definitions()};
        auto const enumeration{graph.definition(graph.occurrences().type[index])};
        auto const values{graph.enum_domains().values(definitions.enums.domain[enumeration])};
        auto const& enumerators{graph.declarations().enumerators};
        std::vector<StringId> names;
        names.reserve(values.size());
        std::set<StringId> seen;
        for (auto const value : values) {
            auto const name{enumerators.serialized_name[value].value_or(enumerators.name[value])};
            auto const key{graph.strings().view(name)};
            if (key.empty() ||
                key.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.?!") !=
                    std::string_view::npos) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::invalid_s7_field_name>({}, key));
            }
            if (!seen.insert(name).second) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::duplicate_s7_field_name>({}, key));
            }
            names.push_back(name);
        }
        return ioj::ok<Result>(std::move(names));
    }

    auto resolve_normal_definition(Diagnostics& diagnostics,
                                   lispb::ModuleHandle const module_id,
                                   lispb::DeclarationHandle const source)
        -> ErrorOr<TypeDefinitionId> {
        using Result = ErrorOr<TypeDefinitionId>;

        auto& definitions{graph_.definitions_};
        auto const& occurrences{graph_.occurrences()};
        switch (source.kind()) {
            case lispb::LanguageKeyword::enum_array: {
                auto& arrays{definitions.enum_arrays};
                auto const& schemas{store_.enum_arrays};
                auto const result{arrays.append()};
                arrays.index_type[result] = resolve_ref(schemas.index_type[source], module_id);
                arrays.value_type[result] = resolve_ref(schemas.value_type[source], module_id);
                if (schemas.s7_projection[source]) {
                    auto names{
                        enum_array_field_names(diagnostics, graph_, arrays.index_type[result])};
                    RETURN_IF_ERROR(names);
                    arrays.field_names[result] = std::move(*names);
                }
                return ioj::ok<Result>(result);
            }
            case lispb::LanguageKeyword::enum_: {
                auto& enums{definitions.enums};
                auto const& schemas{store_.enums};

                auto const result{enums.append()};
                auto const row{enums.index(result)};
                enums.domain[row] = graph_.enum_domains_.find(source);
                enums.bit_width[row] = schemas.bit_width[source];
                return ioj::ok<Result>(result);
            }
            case lispb::LanguageKeyword::integer_scalar: {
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
                    schemas.bit_width[source] ? schemas.bit_width[source]->get()
                                              : *lispb::minimum_packed_integer_bits(
                                                    minimum, maximum, schemas.signedness[source]);
                scalars.named_codes[scalar_index] = schemas.named_codes[source];
                auto relationship_result{relationship(
                    diagnostics, schemas.relationship[source], module_id, "Integer scalar")};
                if (!relationship_result) {
                    return ioj::err<Result>(relationship_result.error());
                }
                scalars.relationship[scalar_index] = *relationship_result;
                return ioj::ok<Result>(result);
            }

            case lispb::LanguageKeyword::record:
            case lispb::LanguageKeyword::tagged_union: {
                auto const record{source.kind() == lispb::LanguageKeyword::record};
                auto const tagged{source.kind() == lispb::LanguageKeyword::tagged_union};
                auto const children{record ? store_.records.members[source]
                                           : store_.tagged_unions.cases[source]};
                std::vector<ChildOccurrenceId> resolved_children;
                auto& values{definitions.children};
                auto const& authored{store_.child_occurrences};
                for (auto const child : store_.items(children)) {
                    auto const id{values.append()};
                    auto const row{values.index(id)};
                    values.source[row] = child;
                    values.name[row] = authored.name[child];
                    if (!tagged || authored.type[child].value != 0) {
                        values.semantic_type[row] = resolve_ref(authored.type[child], module_id);
                        if (!values.name[row].value) {
                            values.name[row] = graph_.name(
                                occurrences.type[occurrences.index(values.semantic_type[row])]);
                        }
                    }
                    values.count[row] = authored.count[child];
                    auto relationship_result2{relationship(
                        diagnostics, authored.relationship[child], module_id, "Child occurrence")};
                    if (!relationship_result2) {
                        return ioj::err<Result>(relationship_result2.error());
                    }
                    values.relationship[row] = *relationship_result2;
                    values.default_value[row] = authored.packed_default[child];
                    resolved_children.push_back(id);
                }
                auto set_layout = [&](auto& types, auto const& schemas, TypeDefinitionId const id) {
                    auto const row{types.index(id)};
                    types.packed[row] = schemas.packed[source];
                    types.bits[row] = schemas.bits[source];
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
                    return ioj::ok<Result>(id);
                }
                auto const id{definitions.records.append()};
                definitions.records.set_members(id, resolved_children);

                auto const groups{store_.items(store_.records.groups[source])};
                if (!groups.empty() || store_.records.s7_projection[source] ||
                    std::ranges::any_of(store_.items(children), [&](auto member) {
                        return store_.child_occurrences.member_visibility[member] ==
                               MemberVisibility::inline_members;
                    })) {
                    auto fields{record_fields(diagnostics, graph_, module_id, source)};
                    RETURN_IF_ERROR(fields);
                    for (auto const& group : groups) {
                        auto selected{record_group_fields(diagnostics, graph_, *fields, group)};
                        RETURN_IF_ERROR(selected);
                        definitions.records.groups[id].push_back(
                            {group.name, std::move(*selected)});
                    }
                    if (store_.records.s7_projection[source]) {
                        auto arguments{resolve_record_arguments(
                            diagnostics, graph_, manifest_.types, *fields, source)};
                        RETURN_IF_ERROR(arguments);
                        definitions.records.arguments[id] = std::move(*arguments);
                    }
                }
                set_layout(definitions.records, store_.records, id);
                auto const row{definitions.records.index(id)};
                definitions.records.invalid_raw_value[row] = store_.records.invalid_value[source];
                definitions.records.bit_order[row] =
                    store_.records.bit_order[source].value_or(lispb::LanguageKeyword::lsb_first);
                return ioj::ok<Result>(id);
            }
            case lispb::LanguageKeyword::table: {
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
                    auto relationship_result3{
                        relationship(diagnostics,
                                     members.relationship[member],
                                     module_id,
                                     std::format("SOA '{}' member '{}'",
                                                 str(store_.soas.name[source]),
                                                 str(members.name[member])))};
                    if (!relationship_result3) {
                        return ioj::err<Result>(relationship_result3.error());
                    }
                    column_definitions.relationship[row] = *relationship_result3;
                    columns.push_back(column);
                }
                auto const result{soas.append()};
                auto const row{soas.index(result)};
                soas.set_columns(result, columns);
                soas.equivalent_type[row] =
                    store_.soas.equivalent_type[source]
                        .transform([&](auto id) { return resolve_ref(id, module_id); })
                        .value_or(ResolvedOccurrenceId{});
                return ioj::ok<Result>(result);
            }
            case lispb::LanguageKeyword::facade: {
                auto const definition{definitions.facades.append()};
                definitions.facades.source[definitions.facades.index(definition)] = source;
                return ioj::ok<Result>(definition);
            }
            default:
                std::unreachable();
        }
    }

    auto resolve_packed_accessors(Diagnostics& diagnostics) -> DiagnosticId {
        auto const& children{store_.child_occurrences};
        auto const& sources{graph_.definitions().children.source};
        for (auto const type : declarations_) {
            auto const source{graph_.source_declaration(type)};
            if (source.kind() != LanguageKeyword::record ||
                !store_.records.cpp_projection[source]) {
                continue;
            }
            if (is_packed_projection(graph_, type)) {
                for (auto const& placement : graph_.bit_layout(type).placements) {
                    if (is_valid(placement.parent) ||
                        !children.enum_accessor[sources[placement.child]]) {
                        continue;
                    }
                    if (placement.flags.discriminator()) {
                        return diagnostics
                            .add<DiagnosticKind::
                                     enum_accessor_cannot_independently_set_packed_discriminator>(
                                {}, placement.path);
                    }
                    if (!is_addressable(graph_, placement)) {
                        return diagnostics
                            .add<DiagnosticKind::enum_accessor_needs_an_addressable_packed_member>(
                                {}, placement.path);
                    }
                }
            }
            for (auto& group : graph_.definitions_.records.groups[graph_.definition(type)]) {
                for (auto& field : group.fields) {
                    if (!field.storage.value && !store_.records.packed[source]) {
                        continue;
                    }
                    auto const owner{field.storage.value
                                         ? graph_.occurrences().type[graph_.resolved(
                                               graph_.module(type), children.type[field.storage])]
                                         : type};
                    auto const& placements{graph_.bit_layout(owner).placements};
                    auto const found{std::ranges::find_if(placements, [&](auto const& placement) {
                        return !is_valid(placement.parent) &&
                               sources[placement.child] == field.member;
                    })};
                    if (found == placements.end() || found->flags.discriminator() ||
                        children.count[field.member] || !is_addressable(graph_, *found)) {
                        return diagnostics
                            .add<DiagnosticKind::group_field_has_no_independent_packed_accessor>(
                                {}, str(children.name[field.member]));
                    }
                    field.accessor = found->path;
                    field.logical_type = found->type;
                }
            }
        }
        return {};
    }

    auto resolve_definitions(Diagnostics& diagnostics, bool const primary_pass) -> DiagnosticId {
        for (auto const declaration : declarations_) {
            auto const source{graph_.source_declaration(declaration)};
            auto const primary{source.kind() == lispb::LanguageKeyword::enum_ ||
                               source.kind() == lispb::LanguageKeyword::integer_scalar};
            if (primary != primary_pass) {
                continue;
            }
            auto resolve_normal_definition_result{
                resolve_normal_definition(diagnostics, graph_.module(declaration), source)};
            if (!resolve_normal_definition_result) {
                return resolve_normal_definition_result.error();
            }
            graph_.definitions_ids_[declaration.value] = *resolve_normal_definition_result;
        }
        return {};
    }

    auto validate_nested_soa_types(Diagnostics& diagnostics) const -> DiagnosticId {
        auto const& members{store_.soa_members};
        auto const& occurrences{graph_.occurrences()};
        enum class VisitState : std::uint8_t { unvisited, active, complete };
        std::vector<VisitState> states(graph_.types().size(), VisitState::unvisited);
        auto visit = [&](auto&& self, TypeId const type) -> DiagnosticId {
            auto& state{states[type.value]};
            if (state == VisitState::complete) {
                return {};
            }
            if (state == VisitState::active) {
                return diagnostics.add<DiagnosticKind::cyclic_nested_soa>({},
                                                                          str(graph_.name(type)));
            }
            state = VisitState::active;
            auto const schema{graph_.source_declaration(type)};
            auto const module{graph_.module(type)};
            for (auto const member : store_.items(store_.soas.members[schema])) {
                auto const occurrence{graph_.resolved(module, members.type[member])};
                if (graph_.nested_table(occurrence).value) {
                    if (auto error{self(self, occurrences.type[occurrence])}; error.value) {
                        return error;
                    }
                }
            }
            state = VisitState::complete;
            return {};
        };
        for (auto const type : graph_.types()) {
            if (graph_.origin(type) == TypeOrigin::declaration &&
                graph_.source_declaration(type).kind() == lispb::LanguageKeyword::table) {
                if (auto error{visit(visit, type)}; error.value) {
                    return error;
                }
            }
        }
        return {};
    }

    auto validate_aggregate_cycle(Diagnostics& diagnostics,
                                  TypeId const type,
                                  std::vector<std::uint8_t>& states,
                                  std::vector<TypeId>& path) const -> DiagnosticId {
        if (states[type.value] == 2) {
            return {};
        }
        if (states[type.value] == 1) {
            std::string message{};
            auto const start{std::ranges::find(path, type)};
            for (auto current{start}; current != path.end(); ++current) {
                message += declaration_name(*current) + " -> ";
            }
            return diagnostics.add<DiagnosticKind::illegal_by_value_aggregate_cycle>(
                {}, message + declaration_name(type));
        }
        states[type.value] = 1;
        path.push_back(type);
        auto const& occurrences{graph_.occurrences()};
        auto const& definitions{graph_.definitions_};
        auto const definition{graph_.definition(type)};
        auto follow = [&](ResolvedOccurrenceId const reference) -> DiagnosticId {
            if (is_valid(reference) && occurrences.contains_value(reference)) {
                if (auto error{validate_aggregate_cycle(
                        diagnostics, occurrences.type[occurrences.index(reference)], states, path)};
                    error.value) {
                    return error;
                }
            }
            return {};
        };
        switch ((definition).kind()) {
            case TypeDefinitionKind::enum_array:
                if (auto error{follow(definitions.enum_arrays.value_type[definition])};
                    error.value) {
                    return error;
                }

                break;
            case lispb::schema::TypeDefinitionKind::record: {
                for (auto const id : definitions.records.members_of(definition)) {
                    if (auto error{follow(
                            definitions.children.semantic_type[definitions.children.index(id)])};
                        error.value) {
                        return error;
                    }
                }
                break;
            }
            case TypeDefinitionKind::tagged_union:
                for (auto const id : definitions.tagged_unions.cases_of(definition)) {
                    if (auto error{follow(definitions.children.semantic_type[id])}; error.value) {
                        return error;
                    }
                }
                break;

            default:
                break;
        }
        path.pop_back();
        states[type.value] = 2;
        return {};
    }

    auto validate_aggregate_cycles(Diagnostics& diagnostics) const -> DiagnosticId {
        auto const count{graph_.types().size()};
        std::vector<std::uint8_t> states(count);
        std::vector<TypeId> path;
        for (std::uint32_t index{}; index < count; ++index) {
            if (auto error{validate_aggregate_cycle(diagnostics, TypeId{index}, states, path)};
                error.value) {
                return error;
            }
        }
        return {};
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
                case TypeDefinitionKind::enum_array:
                    add_occurrence(definitions.enum_arrays.index_type[definition]);
                    add_occurrence(definitions.enum_arrays.value_type[definition]);
                    break;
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
                    add_relationship(scalars.relationship[definition]);
                    break;
                }
                case TypeDefinitionKind::record: {
                    auto const& members{definitions.children};
                    for (auto const member : definitions.records.members_of(definition)) {
                        add_occurrence(members.semantic_type[member]);
                        add_relationship(members.relationship[member]);
                    }
                    break;
                }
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
auto TypeGraph::nested_table(ResolvedOccurrenceId const id) const -> lispb::DeclarationHandle {
    if (!occurrences_.contains_value(id) || occurrences_.physical_flags[id].cv_qualified()) {
        return {};
    }
    auto const declaration{source_declaration(occurrences_.type[id])};
    return declaration.kind() == lispb::LanguageKeyword::table ? declaration
                                                               : lispb::DeclarationHandle{};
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
auto TypeGraph::find_reference(Diagnostics& diagnostics,
                               lispb::TypeRefId const reference_id,
                               lispb::ModuleHandle const module) const
    -> ErrorOr<std::optional<TypeId>> {
    using Result = ErrorOr<std::optional<TypeId>>;

    auto const& references{declarations().type_refs};
    auto const identifier{references.name[reference_id]};
    if (auto const* logical{references.logical(reference_id)}) {
        if (logical->spelling != logical->name) {
            for (auto const type : types()) {
                if (origin(type) == TypeOrigin::declaration &&
                    module_name(type) == logical->module && name(type) == logical->name) {
                    return ioj::ok<Result>(type);
                }
            }
            return ioj::ok<Result>(std::nullopt);
        }
        auto const id{logical->name};
        auto const local{find_declared(module, id)};
        auto const registered{find_registered(id)};
        if (local && registered && local != registered) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::ambiguous_logical_and_registered_type>(
                    {}, strings().view(identifier)));
        }
        return ioj::ok<Result>(local ? local : registered);
    }
    if (auto const local{find_declared(module, identifier)}) {
        return ioj::ok<Result>(local);
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-multimap"
#endif
    auto const [begin, end]{declarations_by_spelling_.equal_range(identifier)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    return ioj::ok<Result>(begin != end && std::next(begin) == end ? std::optional{begin->second}
                                                                   : std::nullopt);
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

auto resolve_type_graph(Diagnostics& diagnostics, lispb::Manifest const& manifest)
    -> ErrorOr<TypeGraph> {
    return TypeGraphBuilder{manifest}.build(diagnostics);
}

} // namespace lispb::schema
