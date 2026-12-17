#include <lispb/schema/type_graph.h>

#include "validation.h"

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/indices.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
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
    auto const form{occurrences.physical_form[reference]};
    return kind != lispb::TypeReferenceKind::complete_definition &&
           occurrences.physical_flags[reference].names_semantic_type() &&
           ((kind == lispb::TypeReferenceKind::function_declaration &&
             form == lispb::PhysicalTypeForm::value) ||
            form == lispb::PhysicalTypeForm::object_pointer ||
            form == lispb::PhysicalTypeForm::lvalue_reference ||
            form == lispb::PhysicalTypeForm::rvalue_reference) &&
           forward_declaration_kind(occurrences.type[reference], graph).has_value();
}

auto uses_cross_module_signature_forward_declaration(ResolvedOccurrenceId const reference,
                                                     lispb::TypeReferenceKind const kind,
                                                     TypeGraph const& graph) -> bool {
    return kind == lispb::TypeReferenceKind::function_declaration &&
           graph.cpp_types().dependencies(graph.occurrences().cpp_type[reference]).empty() &&
           uses_forward_declaration(reference, graph, kind);
}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-multimap"
#endif
class TypeGraphBuilder {
  public:
    TypeGraphBuilder(Diagnostics& diagnostics, lispb::Manifest const& manifest)
        : diagnostics_{diagnostics}
        , manifest_{manifest}
        , store_{manifest.declarations}
        , graph_{store_, manifest.types.cpp_types} {}

    auto build() -> ErrorOr<TypeGraph> {
        using Result = ErrorOr<TypeGraph>;

        graph_.enum_domains_ = EnumDomains{store_};
        RETURN_IF_ERROR(declare_types());

        RETURN_IF_ERROR(bind_registered_types());

        RETURN_IF_ERROR(resolve_type_uses());

        RETURN_IF_ERROR(resolve_definitions(true));
        RETURN_IF_ERROR(resolve_fields());

        RETURN_IF_ERROR(check_cycles(Edges::tables));

        ASSIGN_OR_RETURN(
            graph_.bodies_,
            lispb::detail::validate_manifest(diagnostics_, manifest_, graph_, fields_));

        RETURN_IF_ERROR(resolve_definitions(false));

        RETURN_IF_ERROR(check_cycles(Edges::aggregate));

        ASSIGN_OR_RETURN(graph_.bit_layouts_,
                         resolve_bit_layouts(diagnostics_, graph_, aggregate_order_));
        RETURN_IF_ERROR(resolve_packed_accessors());
        build_edges();
        graph_.complete_dependencies_ = lispb::detail::complete_dependencies(graph_);
        RETURN_IF_ERROR(check_cycles(Edges::complete));
        for (auto const& [module, decls] : graph_.expanded_) {
            auto& order{graph_.order_[module]};
            std::set<DeclarationHandle> seen;
            auto visit = [&](auto&& self, DeclarationHandle declaration) -> void {
                if (!seen.insert(declaration).second) {
                    return;
                }
                auto const type{graph_.declared(declaration)};
                for (auto edges :
                     {graph_.dependencies_of(type), graph_.complete_dependencies().of(type)}) {
                    for (auto node : edges) {
                        if (graph_.origin(node) == TypeOrigin::declaration &&
                            graph_.module(node) == module) {
                            self(self, graph_.source_declaration(node));
                        }
                    }
                }
                order.push_back(declaration);
            };
            for (auto declaration : decls) {
                visit(visit, declaration);
            }
        }
        return ok<Result>(std::move(graph_));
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

    auto declare(lispb::ModuleHandle const module,
                 lispb::DeclarationHandle const source,
                 StringId const name,
                 TypeDefinitionId const definition,
                 bool const has_physical_name) -> DiagnosticId {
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
        if (!graph_.declarations_by_module_name_
                 .emplace(TypeGraph::ModuleDeclarationName{module, name}, id)
                 .second) {
            return diagnostics_.add<DiagnosticKind::duplicate_declaration_name>({}, str(name));
        }
        graph_.declared_.emplace(source, id);
        if (logical.value) {
            graph_.declarations_by_spelling_.emplace(logical, id);
        }
        declarations_by_name_.emplace(name, id);
        return {};
    }

    auto declare_types() -> DiagnosticId {
        for (auto const module_id : manifest_.modules) {
            auto const module_settings{store_.module_settings(module_id)};
            if (!modules_by_name_
                     .emplace(store_.module_settings_store.name[module_settings], module_id)
                     .second) {
                return diagnostics_.add<DiagnosticKind::duplicate_module_name>(
                    {}, str(store_.module_settings_store.name[module_settings]));
            }
            module_headers_.emplace(module_id,
                                    text(lispb::module_include_path(str(
                                        store_.module_settings_store.header[module_settings]))));
            if (module_id.kind() != lispb::LanguageKeyword::schema_module) {
                continue;
            }
            auto const module{module_id};
            graph_.expanded_[module] = store_.expanded_declarations(module);
            for (auto const source : graph_.expanded(module)) {
                auto const name{lispb::declaration_name(store_, source)};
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
                auto const& generated{
                    graph_.generated_names_
                        .emplace(source, lispb::generated_cpp_names(store_, source))
                        .first->second};
                auto const has_physical_name{!generated.empty()};
                if (has_physical_name) {
                    graph_.emitting_.insert(module);
                }
                if (source.kind() == LanguageKeyword::enum_) {
                    if (auto failure{graph_.enum_domains_.append(diagnostics_, source)};
                        failure.value) {
                        return failure;
                    }
                }
                RETURN_IF_ERROR(declare(module_id, source, name, definition, has_physical_name));
            }
        }
        return {};
    }

    auto external_type(lispb::ExternalScalarId const metadata) -> TypeDefinitionId {
        auto& externals{graph_.definitions_.externals};
        auto const external{externals.append()};
        if (metadata.kind() == lispb::ExternalScalarKind::integer) {
            externals.integer_semantics[externals.index(external)] =
                RegisteredTypes::domain(metadata);
        }

        return external;
    }

    auto bind_registered_types() -> DiagnosticId {
        auto& strings{store_.strings()};
        for (auto const& [name, registered] : manifest_.types.entries) {
            auto const& registry{manifest_.types.registered};
            auto const row{registry.index(registered)};
            auto const metadata{registry.semantics[row]};
            auto const physical{registry.cpp_type[row]};
            auto const spelling{strings.intern(registry.cpp_types.spelling_id(physical))};
            auto const spelling_text{str(spelling)};
            if (!registry.cpp_types.dependencies(physical).empty()) {
                graph_.dependency_types_.emplace(name, physical);
            }
            if (metadata.kind() != ExternalScalarKind::none) {
                auto const [prior, inserted]{
                    scalar_by_spelling_.emplace(text(native_spelling(spelling_text)), metadata)};
                if (!inserted && !registry.equivalent(prior->second, metadata)) {
                    return diagnostics_
                        .add<DiagnosticKind::conflicting_scalar_descriptions_for_cpp_type>(
                            {}, spelling_text);
                }
            }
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
                        return diagnostics_.add<DiagnosticKind::ambiguous_registered_type>(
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
                if (metadata.kind() != lispb::ExternalScalarKind::none) {
                    return diagnostics_.add<
                        DiagnosticKind::external_scalar_registration_matches_a_lispb_declaration>(
                        {}, str(name));
                }
                graph_.registered_types_.emplace(name, *match);
            } else {
                auto const id{add_type({.origin = TypeOrigin::registered_external, .name = name},
                                       spelling,
                                       external_type(metadata))};
                graph_.registered_types_.emplace(name, id);
            }
        }
        return {};
    }

    auto raw_external(StringId name) -> TypeId {
        if (auto found{raw_external_types_.find(name)}; found != raw_external_types_.end()) {
            return found->second;
        }
        auto const spelling{text(native_spelling(str(name)))};
        auto const found{scalar_by_spelling_.find(spelling)};
        auto const id{add_type({.origin = TypeOrigin::cpp_spelling, .name = name},
                               spelling,
                               external_type(found == scalar_by_spelling_.end() ? ExternalScalarId{}
                                                                                : found->second))};
        raw_external_types_.emplace(name, id);
        return id;
    }
    auto add_occurrence(TypeId const type,
                        lispb::cpp::CppTypeId const cpp_type,
                        lispb::PhysicalTypeUse const physical) -> ResolvedOccurrenceId {
        auto& occurrences{graph_.occurrences_};
        auto const id{occurrences.append()};
        occurrences.type[id] = type;
        occurrences.cpp_type[id] = cpp_type;
        occurrences.physical_form[id] = physical.form;
        occurrences.object_spelling[id] = physical.object_spelling;
        occurrences.physical_flags[id] = physical.flags;
        return id;
    }

    auto bind_reference(lispb::TypeRefId const reference_id, lispb::ModuleHandle const module)
        -> ErrorOr<ResolvedOccurrenceId> {
        using Result = ErrorOr<ResolvedOccurrenceId>;

        TypeGraph::ModuleTypeReference const key{module, reference_id};
        if (graph_.bindings_.contains(key)) {
            return ok<Result>(graph_.resolved(module, reference_id));
        }
        auto const reference{reference_id};
        auto found_result{graph_.find_reference(diagnostics_, reference_id, module)};
        RETURN_IF_ERROR(found_result);
        auto const found{*found_result};
        auto resolved{lispb::resolve_type_use(
            diagnostics_, reference, manifest_.types, found.transform([&](auto id) {
                return graph_.cpp_spelling(id);
            }))};
        RETURN_IF_ERROR(resolved);
        auto const semantic_type{found ? *found : raw_external(store_.type_refs.name[reference])};
        auto const result{add_occurrence(semantic_type, resolved->cpp_type, resolved->physical)};
        graph_.bindings_.emplace(key, result);
        return ok<Result>(result);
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
                                bool const preserve_existing) -> ErrorOr<ResolvedOccurrenceId> {
        using Result = ErrorOr<ResolvedOccurrenceId>;

        auto const node{graph_.occurrences().type[target]};
        if (graph_.origin(node) != TypeOrigin::declaration) {
            return ok<Result>(target);
        }
        if (store_.strings().view(graph_.cpp_spelling(node)).empty()) {
            return err<Result>(diagnostics_.add<DiagnosticKind::missing_cpp_owner>(
                {},
                str(graph_.name(node)),
                lispb::type_reference_role_text(store_.strings(), location)));
        }
        auto const* logical{store_.type_refs.logical(reference_id)};
        auto const registered_reference{logical && manifest_.types.find(logical->spelling)};
        if (graph_.module(node) == module || registered_reference ||
            (record_signature &&
             uses_cross_module_signature_forward_declaration(target, kind, graph_))) {
            return ok<Result>(target);
        }
        auto& types{manifest_.types.cpp_types};
        auto const existing{types.dependencies(graph_.occurrences().cpp_type[target])};
        std::vector<lispb::cpp::TypeDependencyId> dependencies{existing.begin(), existing.end()};
        auto const dependency{types.dependency(str(graph_.cpp_spelling(node)),
                                               str(module_headers_.at(graph_.module(node))))};
        if (std::ranges::find(dependencies, dependency) == dependencies.end()) {
            dependencies.push_back(dependency);
        }
        auto const cpp_type{
            types.with_dependencies(graph_.occurrences().cpp_type[target], dependencies)};
        if (!preserve_existing) {
            graph_.occurrences_.cpp_type[target] = cpp_type;
            return ok<Result>(target);
        }
        if (cpp_type == graph_.occurrences().cpp_type[target]) {
            return ok<Result>(target);
        }
        auto& occurrences{graph_.occurrences_};
        auto const occurrence{occurrences.append()};
        occurrences.type[occurrence] = occurrences.type[target];
        occurrences.cpp_type[occurrence] = cpp_type;
        occurrences.physical_form[occurrence] = occurrences.physical_form[target];
        occurrences.object_spelling[occurrence] = occurrences.object_spelling[target];
        occurrences.physical_flags[occurrence] = occurrences.physical_flags[target];
        return ok<Result>(occurrence);
    }

    void add_use(lispb::ModuleHandle const module,
                 lispb::DeclarationHandle const declaration,
                 lispb::TypeReferenceCategory const category,
                 ResolvedOccurrenceId const target,
                 lispb::TypeReferenceKind const kind = lispb::TypeReferenceKind::ordinary) {
        graph_.use_modules_.push_back(module);
        graph_.use_owners_.push_back(declaration.value ? std::optional{graph_.declared(declaration)}
                                                       : std::nullopt);
        graph_.use_categories_.push_back(category);
        graph_.use_targets_.push_back(target);
        graph_.use_kinds_.push_back(kind);
    }

    auto resolve_type_uses() -> DiagnosticId {
        using Result = DiagnosticId;

        for (auto const module_id : manifest_.modules) {
            if (module_id.kind() == lispb::LanguageKeyword::schema_module) {
                auto const module{module_id};
                for (auto const declaration : graph_.expanded(module)) {
                    auto bind_use = [&](lispb::TypeReferenceRole const& role,
                                        lispb::TypeRefId const reference,
                                        lispb::TypeReferenceKind const kind) -> DiagnosticId {
                        using Result = DiagnosticId;

                        auto const preserve_existing{
                            graph_.bindings_.contains({module_id, reference})};
                        auto target_result{bind_reference(reference, module_id)};
                        RETURN_IF_ERROR(target_result);
                        auto target{*target_result};
                        auto emitted{role.part != lispb::TypeReferencePart::relationship};
                        if (declaration.kind() == lispb::LanguageKeyword::record) {
                            emitted = emitted && store_.records.cpp_projection[declaration] != 0 &&
                                      (!store_.records.packed[declaration] ||
                                       role.part == lispb::TypeReferencePart::enum_accessor ||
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
                            ASSIGN_OR_RETURN(
                                target,
                                resolve_cpp_occurrence(target,
                                                       reference,
                                                       module_id,
                                                       role,
                                                       kind,
                                                       declaration.kind() ==
                                                           lispb::LanguageKeyword::record,
                                                       preserve_existing));
                        }
                        graph_.bindings_.at({module_id, reference}) = target;
                        add_use(module_id, declaration, role.category, target, kind);
                        return {};
                    };
                    RETURN_IF_ERROR(lispb::visit_type_references(store_, declaration, bind_use));

                    auto registration = [&](TypeReferenceCategory category,
                                            StringId name) -> DiagnosticId {
                        auto const found{graph_.dependency_types_.find(name)};
                        if (found == graph_.dependency_types_.end()) {
                            return diagnostics_.add<DiagnosticKind::has_unknown_dependency>(
                                {}, str(lispb::declaration_name(store_, declaration)), str(name));
                        }
                        auto physical{
                            classify_physical_type_use(manifest_.types.cpp_types, found->second)};
                        physical.flags.set_names_semantic_type(physical.form ==
                                                               PhysicalTypeForm::value);
                        add_use(
                            module_id,
                            declaration,
                            category,
                            add_occurrence(*graph_.find_registered(name), found->second, physical));
                        return {};
                    };
                    auto functions = [&](lispb::TypeReferenceCategory const category,
                                         lispb::SchemaRange<lispb::FunctionSchemaId> const methods)
                        -> DiagnosticId {
                        for (auto const method_id : store_.items(methods)) {
                            auto const method{method_id};
                            for (auto const name :
                                 store_.items(store_.functions.dependencies[method])) {
                                RETURN_IF_ERROR(registration(category, name));
                            }
                        }
                        return {};
                    };
                    switch (declaration.kind()) {
                        case lispb::LanguageKeyword::facade:
                            for (auto const name : store_.items(
                                     store_.facades.validation_dependencies[declaration])) {
                                RETURN_IF_ERROR(registration(
                                    lispb::TypeReferenceCategory::validation_dependency, name));
                            }
                            break;
                        case lispb::LanguageKeyword::record:
                            RETURN_IF_ERROR(functions(lispb::TypeReferenceCategory::function,
                                                      store_.records.functions[declaration]));
                            break;
                        case lispb::LanguageKeyword::table:
                            RETURN_IF_ERROR(functions(lispb::TypeReferenceCategory::function,
                                                      store_.soas.functions[declaration]));
                            RETURN_IF_ERROR(
                                functions(lispb::TypeReferenceCategory::const_view_function,
                                          store_.soas.const_view_functions[declaration]));
                            RETURN_IF_ERROR(
                                functions(lispb::TypeReferenceCategory::view_function,
                                          store_.soas.mutable_view_functions[declaration]));
                            break;
                        default:
                            break;
                    }
                }
            }
        }
        return {};
    }

    auto relationship(std::optional<lispb::SemanticRelationId> const source,
                      lispb::ModuleHandle const module,
                      std::string_view const ctx) -> ErrorOr<ResolvedOccurrenceId> {
        using Result = ErrorOr<ResolvedOccurrenceId>;

        if (!source) {
            return ok<Result>(ResolvedOccurrenceId{});
        }
        auto const relation{*source};
        auto const target{resolve_ref(store_.semantic_relations.target[relation], module)};
        if (graph_.origin(graph_.occurrences().type[target]) != TypeOrigin::declaration) {
            return err<Result>(
                diagnostics_.add<
                    DiagnosticKind::relationship_target_must_resolve_to_a_declared_semantic_type>(
                    {},
                    ctx,
                    str(store_.type_refs.name[store_.semantic_relations.target[relation]])));
        }
        return ok<Result>(target);
    }

    auto enum_array_field_names(TypeGraph const& graph, ResolvedOccurrenceId index)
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
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::invalid_s7_field_name>({}, key));
            }
            if (!seen.insert(name).second) {
                return err<Result>(
                    diagnostics_.add<DiagnosticKind::duplicate_s7_field_name>({}, key));
            }
            names.push_back(name);
        }
        return ok<Result>(std::move(names));
    }

    auto resolve_normal_definition(lispb::ModuleHandle const module_id,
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
                    ASSIGN_OR_RETURN(arrays.field_names[result],
                                     enum_array_field_names(graph_, arrays.index_type[result]));
                }
                return ok<Result>(result);
            }
            case lispb::LanguageKeyword::enum_: {
                auto& enums{definitions.enums};

                auto const result{enums.append()};
                enums.domain[result] = graph_.enum_domains_.find(source);
                enums.bit_width[result] = graph_.enum_domains_.width[enums.domain[result]];
                return ok<Result>(result);
            }
            case lispb::LanguageKeyword::integer_scalar: {
                auto const& schemas{store_.integer_scalars};
                auto& scalars{definitions.integer_scalars};
                auto const result{scalars.append()};
                scalars.domain[result] = schemas.domain[source];
                ASSIGN_OR_RETURN(
                    scalars.relationship[result],
                    relationship(schemas.relationship[source], module_id, "Integer scalar"));
                return ok<Result>(result);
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
                    values.source[id] = child;
                    values.name[id] = authored.name[child];
                    if (!tagged || authored.type[child].value != 0) {
                        values.semantic_type[id] = resolve_ref(authored.type[child], module_id);
                        if (!values.name[id].value) {
                            values.name[id] =
                                graph_.name(occurrences.type[values.semantic_type[id]]);
                        }
                    }
                    values.count[id] = authored.count[child];
                    ASSIGN_OR_RETURN(
                        values.relationship[id],
                        relationship(authored.relationship[child], module_id, "Child occurrence"));
                    values.default_value[id] = authored.packed_default[child];
                    resolved_children.push_back(id);
                }
                auto set_layout = [&](auto& types, auto const& schemas, TypeDefinitionId const id) {
                    types.packed[id] = schemas.packed[source];
                    types.bits[id] = schemas.bits[source];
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
                    std::vector<ResolvedCase> cases;
                    cases.reserve(resolved_children.size());
                    for (auto child : resolved_children) {
                        auto const ordinal{cases.size()};
                        cases.push_back({child,
                                         enumerators[ordinal],
                                         domains.code(domain, ordinal)->magnitude});
                    }
                    auto const id{types.append(tag, cases)};
                    types.bits[id] = schemas.bits[source];
                    return ok<Result>(id);
                }
                auto const id{definitions.records.append()};
                definitions.records.set_members(id, resolved_children);

                {
                    auto& fields{definitions.records.fields[id]};
                    fields = std::move(fields_.at(source));
                    if (store_.records.s7_projection[source]) {
                        auto& reader{definitions.records.readers[id]};
                        ASSIGN_OR_RETURN(
                            definitions.records.arguments[id],
                            resolve_record_arguments(
                                reader, diagnostics_, graph_, manifest_.types, fields, source));
                        if (reader.needs_reader()) {
                            graph_.reader_modules_.insert(module_id);
                        }
                    }
                }
                set_layout(definitions.records, store_.records, id);
                definitions.records.invalid_raw_value[id] = store_.records.invalid_value[source];
                definitions.records.bit_order[id] =
                    store_.records.bit_order[source].value_or(lispb::LanguageKeyword::lsb_first);
                return ok<Result>(id);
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
                    column_definitions.semantic_type[column] = resolved;
                    ASSIGN_OR_RETURN(column_definitions.relationship[column],
                                     relationship(members.relationship[member],
                                                  module_id,
                                                  std::format("SOA '{}' member '{}'",
                                                              str(store_.soas.name[source]),
                                                              str(members.name[member]))));
                    columns.push_back(column);
                }
                auto const result{soas.append()};
                soas.set_columns(result, columns);
                soas.equivalent_type[result] =
                    store_.soas.equivalent_type[source]
                        .transform([&](auto id) { return resolve_ref(id, module_id); })
                        .value_or(ResolvedOccurrenceId{});
                return ok<Result>(result);
            }
            case lispb::LanguageKeyword::facade: {
                auto const definition{definitions.facades.append()};
                definitions.facades.source[definitions.facades.index(definition)] = source;
                return ok<Result>(definition);
            }
            default:
                std::unreachable();
        }
    }

    auto resolve_packed_accessors() -> DiagnosticId {
        auto const& children{store_.child_occurrences};
        for (auto const type : declarations_) {
            auto const source{graph_.source_declaration(type)};
            if (source.kind() != LanguageKeyword::record ||
                !store_.records.cpp_projection[source]) {
                continue;
            }
            auto& fields{graph_.definitions_.records.fields[graph_.definition(type)]};
            if (is_packed_projection(graph_, type)) {
                auto const& layout{graph_.bit_layout(type)};
                for (auto& [key, accessors] : fields.accessors) {
                    for (auto& accessor : accessors.fields) {
                        accessor.placements = layout.members.at(accessor.member);
                        for (auto const& placement : layout.elements(accessor.placements)) {
                            if (placement.flags.discriminator()) {
                                return diagnostics_.add<
                                    DiagnosticKind::
                                        enum_accessor_cannot_independently_set_packed_discriminator>(
                                    {}, placement.path);
                            }
                            if (!placement.addressable) {
                                return diagnostics_
                                    .add<DiagnosticKind::
                                             enum_accessor_needs_an_addressable_packed_member>(
                                        {}, placement.path);
                            }
                        }
                    }
                }
            }
            for (auto& group : fields.groups) {
                for (auto& field : group.fields) {
                    if (!field.storage.value && !store_.records.packed[source]) {
                        continue;
                    }
                    auto const owner{field.storage.value
                                         ? graph_.occurrences().type[graph_.resolved(
                                               graph_.module(type), children.type[field.storage])]
                                         : type};
                    auto const& layout{graph_.bit_layout(owner)};
                    auto const found{layout.members.find(field.member)};
                    if (found == layout.members.end() || children.count[field.member] ||
                        !layout.placements[found->second.begin].addressable ||
                        layout.placements[found->second.begin].flags.discriminator()) {
                        return diagnostics_
                            .add<DiagnosticKind::group_field_has_no_independent_packed_accessor>(
                                {}, str(children.name[field.member]));
                    }
                    auto const& placement{layout.placements[found->second.begin]};
                    field.accessor = placement.path;
                    field.logical_type = placement.type;
                }
            }
        }
        return {};
    }

    auto resolve_fields() -> DiagnosticId {
        using Result = DiagnosticId;
        auto& modules{store_.settings_modules};
        auto& settings{store_.settings};
        auto const& children{store_.child_occurrences};
        auto const& scopes{store_.module_settings_store.namespace_name};
        std::map<std::optional<StringId>, std::map<StringId, DeclarationHandle>> visible;
        for (auto module : manifest_.modules) {
            auto const scope{scopes[store_.module_settings(module)]};
            auto& records{visible[scope]};
            if (module.kind() == LanguageKeyword::schema_module) {
                for (auto record : graph_.expanded(module)) {
                    if (record.kind() == LanguageKeyword::record) {
                        ASSIGN_OR_RETURN(fields_[record],
                                         record_fields(diagnostics_, graph_, module, record));
                        records.emplace(store_.records.name[record], record);
                    }
                }
                continue;
            }
            auto const state{records.find(modules.state_name[module])};
            if (state == records.end()) {
                return diagnostics_.add<
                    DiagnosticKind::declare_the_settings_storage_record_before_the_settings_module>(
                    modules.span[module]);
            }
            modules.storage_module[module] =
                store_.module_settings(graph_.declaration_module(state->second));
            auto const& groups{fields_.at(state->second)};
            for (auto setting : store_.items(modules.settings_list[module])) {
                auto const span{settings.span[setting]};
                auto const group{groups.find(settings.category[setting])};
                if (!group || group->storage.value) {
                    return diagnostics_
                        .add<DiagnosticKind::setting_category_has_no_matching_state_record_member>(
                            span);
                }
                auto const category{
                    records.find(store_.type_refs.unprefixed(children.type[group->member]))};
                if (category == records.end()) {
                    return diagnostics_
                        .add<DiagnosticKind::
                                 declare_the_settings_storage_record_before_the_settings_module>(
                            span);
                }
                auto const field{fields_.at(category->second).find(settings.name[setting])};
                if (!field) {
                    return diagnostics_
                        .add<DiagnosticKind::setting_has_no_matching_state_record_member>(span);
                }
                if (field->storage.value) {
                    auto const nested{graph_.resolved(graph_.declaration_module(category->second),
                                                      children.type[field->storage])};
                    if (!fields_.contains(
                            graph_.source_declaration(graph_.occurrences().type[nested])) ||
                        scopes[store_.module_settings(field->module)] != scope) {
                        return diagnostics_.add<
                            DiagnosticKind::
                                declare_the_settings_storage_record_before_the_settings_module>(
                            span);
                    }
                    settings.packed_storage[setting] = children.name[field->storage];
                }
                auto const reference{children.type[field->member]};
                settings.value_type[setting] = reference;
                auto const target{graph_.resolved(field->module, reference)};
                graph_.bindings_.emplace(TypeGraph::ModuleTypeReference{module, reference}, target);
                add_use(module, {}, lispb::TypeReferenceCategory::setting, target);
            }
        }
        return {};
    }
    auto resolve_definitions(bool const primary_pass) -> DiagnosticId {
        using Result = DiagnosticId;

        for (auto const declaration : declarations_) {
            auto const source{graph_.source_declaration(declaration)};
            auto const primary{source.kind() == lispb::LanguageKeyword::enum_ ||
                               source.kind() == lispb::LanguageKeyword::integer_scalar};
            if (primary != primary_pass) {
                continue;
            }
            ASSIGN_OR_RETURN(graph_.definitions_ids_[declaration.value],
                             resolve_normal_definition(graph_.module(declaration), source));
        }
        return {};
    }

    enum class Edges { tables, aggregate, complete };
    auto check_cycles(Edges edges) -> DiagnosticId {
        using Result = DiagnosticId;
        std::vector<std::uint8_t> states(graph_.types().size());
        std::vector<TypeId> path;
        auto visit = [&](auto&& self, TypeId type) -> DiagnosticId {
            using Result = DiagnosticId;
            auto& state{states[type.value]};
            if (state == 2) {
                return {};
            }
            if (state == 1) {
                if (edges == Edges::tables) {
                    return diagnostics_.add<DiagnosticKind::cyclic_nested_soa>(
                        {}, declaration_name(type));
                }
                auto name = [&](auto id) {
                    return edges == Edges::aggregate ? declaration_name(id)
                                                     : str(graph_.cpp_spelling(id));
                };
                std::string message;
                for (auto it{std::ranges::find(path, type)}; it != path.end(); ++it) {
                    message += name(*it) + " -> ";
                }
                message += name(type);
                if (edges == Edges::aggregate) {
                    return diagnostics_.add<DiagnosticKind::illegal_by_value_aggregate_cycle>(
                        {}, message);
                }
                return diagnostics_.add<DiagnosticKind::cpp_complete_definition_dependency_cycle>(
                    {}, message);
            }
            state = 1;
            path.push_back(type);
            auto follow = [&](TypeId next) { return self(self, next); };
            if (edges == Edges::tables) {
                RETURN_IF_ERROR(resolve_table(type, follow));
            } else if (edges == Edges::aggregate) {
                RETURN_IF_ERROR(aggregate_edges(type, follow));
            } else {
                for (auto target : graph_.complete_dependencies().of(type)) {
                    RETURN_IF_ERROR(follow(target));
                }
            }
            path.pop_back();
            if (edges == Edges::aggregate) {
                aggregate_order_.push_back(type);
            }
            state = 2;
            return {};
        };
        for (auto type : graph_.types()) {
            RETURN_IF_ERROR(visit(visit, type));
        }
        return {};
    }
    auto resolve_table(TypeId type, auto follow) -> DiagnosticId {
        using Result = DiagnosticId;
        if (graph_.origin(type) != TypeOrigin::declaration ||
            graph_.source_declaration(type).kind() != LanguageKeyword::table) {
            return {};
        }
        auto const& members{store_.soa_members};
        auto const& occurrences{graph_.occurrences()};
        auto const schema{graph_.source_declaration(type)};
        auto const module{graph_.module(type)};
        auto& table{graph_.tables_[schema]};
        table.mapped = store_.soas.equivalent_type[schema].has_value();
        std::set<std::string> leaves;
        auto append = [&](TableColumn column) -> DiagnosticId {
            auto const member{column.path.back()};
            auto const& name{column.name};
            if (name == "column_count" || name.contains("__") || name.back() == '_') {
                return diagnostics_.add<
                    DiagnosticKind::single_allocation_leaf_would_generate_reserved_identifiers>(
                    {}, name);
            }
            if (!graph_.nested(member).value && !leaves.insert(name).second) {
                return diagnostics_
                    .add<DiagnosticKind::single_allocation_flattened_leaf_name_collision>({}, name);
            }
            table.columns.push_back(std::move(column));
            return {};
        };
        for (auto member : store_.items(store_.soas.members[schema])) {
            auto const name{members.name[member]};
            if (!table.direct.emplace(name, member).second) {
                return diagnostics_.add<DiagnosticKind::contains_duplicate_name>(
                    {},
                    std::format("Table '{}' columns", str(store_.soas.name[schema])),
                    str(name));
            }
            if (members.mask_field[member]) {
                table.mask_members.push_back(member);
            }
            table.mapped &= members.equivalent_member[member].has_value();
            auto const occurrence{graph_.resolved(module, members.type[member])};
            auto const child{graph_.nested_table(occurrence)};
            graph_.nested_.emplace(member, child);
            RETURN_IF_ERROR(append({str(name), {member}}));
            if (child.value) {
                RETURN_IF_ERROR(follow(occurrences.type[occurrence]));
                auto const& nested{graph_.table(child)};
                table.mapped &= nested.mapped;
                for (auto const& leaf : nested.columns) {
                    TableColumn column{std::format("{}_{}", str(name), leaf.name), {member}};
                    column.path.append_range(leaf.path);
                    RETURN_IF_ERROR(append(std::move(column)));
                }
            }
        }
        return {};
    }
    auto aggregate_edges(TypeId type, auto visit) const -> DiagnosticId {
        using Result = DiagnosticId;
        auto const& occurrences{graph_.occurrences()};
        auto const& definitions{graph_.definitions_};
        auto const definition{graph_.definition(type)};
        auto follow = [&](ResolvedOccurrenceId const reference) -> DiagnosticId {
            using Result = DiagnosticId;

            if (is_valid(reference) && occurrences.contains_value(reference)) {
                RETURN_IF_ERROR(visit(occurrences.type[reference]));
            }
            return {};
        };
        switch ((definition).kind()) {
            case TypeDefinitionKind::enum_array:
                RETURN_IF_ERROR(follow(definitions.enum_arrays.value_type[definition]));

                break;
            case lispb::schema::TypeDefinitionKind::record: {
                for (auto const id : definitions.records.members_of(definition)) {
                    RETURN_IF_ERROR(follow(definitions.children.semantic_type[id]));
                }
                break;
            }
            case TypeDefinitionKind::tagged_union:
                RETURN_IF_ERROR(follow(
                    definitions.children.semantic_type[definitions.tagged_unions.tag[definition]]));
                for (auto const id : definitions.tagged_unions.cases_of(definition)) {
                    RETURN_IF_ERROR(follow(definitions.children.semantic_type[id.child]));
                }
                break;

            default:
                break;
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
                        add_reference(store_.functions.return_type[method]);
                        for (auto const parameter :
                             store_.items(store_.functions.parameters[method])) {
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
                    for (auto const& [key, group] :
                         definitions.records.fields[definition].accessors) {
                        add_occurrence(group.enumeration);
                    }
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
                        if (auto const payload{definitions.children.semantic_type[member.child]};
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

    Diagnostics& diagnostics_;
    lispb::Manifest const& manifest_;
    lispb::Declarations& store_;
    TypeGraph graph_;
    std::vector<TypeId> declarations_;
    std::vector<TypeId> aggregate_order_;
    std::map<DeclarationHandle, RecordFields> fields_;
    std::map<lispb::ModuleHandle, StringId> module_headers_;
    std::map<StringId, lispb::ModuleHandle> modules_by_name_;
    std::multimap<StringId, TypeId> declarations_by_name_;
    std::map<StringId, ExternalScalarId> scalar_by_spelling_;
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
                    return ok<Result>(type);
                }
            }
            return ok<Result>(std::nullopt);
        }
        auto const id{logical->name};
        auto const local{find_declared(module, id)};
        auto const registered{find_registered(id)};
        if (local && registered && local != registered) {
            return err<Result>(
                diagnostics.add<DiagnosticKind::ambiguous_logical_and_registered_type>(
                    {}, strings().view(identifier)));
        }
        return ok<Result>(local ? local : registered);
    }
    if (auto const local{find_declared(module, identifier)}) {
        return ok<Result>(local);
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-multimap"
#endif
    auto const [begin, end]{declarations_by_spelling_.equal_range(identifier)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    return ok<Result>(begin != end && std::next(begin) == end ? std::optional{begin->second}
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
    return module(declared(declaration));
}

auto resolve_type_graph(Diagnostics& diagnostics, lispb::Manifest const& manifest)
    -> ErrorOr<TypeGraph> {
    return TypeGraphBuilder{diagnostics, manifest}.build();
}

} // namespace lispb::schema
