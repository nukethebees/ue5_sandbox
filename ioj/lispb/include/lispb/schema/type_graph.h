#pragma once

#include <lispb/complete_dependencies.h>
#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_layout.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/physical_type_use.h>
#include <lispb/schema/declarations/type_reference_category.h>
#include <lispb/schema/declarations/type_reference_kind.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/resolved_occurrences.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_definition_id.h>
#include <lispb/schema/type_definitions.h>
#include <lispb/schema/type_edge_range.h>
#include <lispb/schema/type_origin.h>

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <vector>

namespace lispb {
class Strings;
class Declarations;
struct Manifest;
namespace cpp {
class CppTypes;
}
}

namespace lispb::schema {
class TypeGraphBuilder;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-multimap"
#endif
class TypeGraph {
  public:
    TypeGraph() = default;
    TypeGraph(lispb::Declarations& declarations, lispb::cpp::CppTypes& cpp_types);

    auto emission_order(ModuleHandle module) const -> std::span<DeclarationHandle const> {
        return order_.at(module);
    }
    auto expanded(ModuleHandle module) const -> std::span<DeclarationHandle const> {
        return expanded_.at(module);
    }
    auto generated_names(DeclarationHandle declaration) const -> std::span<StringId const> {
        return generated_names_.at(declaration);
    }
    auto has_reader(ModuleHandle module) const -> bool { return reader_modules_.contains(module); }
    auto emits_cpp(ModuleHandle module) const -> bool {
        return module.kind() != LanguageKeyword::schema_module || emitting_.contains(module);
    }
    auto definitions() const -> TypeDefinitions const& { return definitions_; }
    auto enum_domains() const -> EnumDomains const& { return enum_domains_; }
    auto dependency_type(StringId name) const -> cpp::CppTypeId {
        return dependency_types_.at(name);
    }
    auto occurrences() const -> ResolvedOccurrences const& { return occurrences_; }
    auto table(DeclarationHandle schema) const -> Table const& { return tables_.at(schema); }
    auto nested(SoaMemberId member) const -> DeclarationHandle { return nested_.at(member); }
    auto soa_body(DeclarationHandle table, FunctionSchemaId function) const -> SoaBody const& {
        return bodies_.at(table).at(function);
    }
    auto bit_layout(TypeId id) const -> BitLayout const& { return bit_layouts_[index(id)]; }
    auto declarations() const -> lispb::Declarations& { return *declarations_; }
    auto strings() const -> Strings&;
    auto cpp_types() const -> lispb::cpp::CppTypes& { return *cpp_types_; }
    auto origin(TypeId id) const -> TypeOrigin;
    auto module_name(TypeId id) const -> StringId;
    auto namespace_name(TypeId id) const -> StringId;
    auto name(TypeId id) const -> StringId;
    auto cpp_spelling(TypeId id) const -> StringId;
    auto definition(TypeId id) const -> TypeDefinitionId;
    auto module(TypeId id) const -> lispb::ModuleHandle;
    auto nested_table(ResolvedOccurrenceId id) const -> lispb::DeclarationHandle;
    auto source_declaration(TypeId id) const -> lispb::DeclarationHandle;
    auto types() const {
        return std::views::iota(std::uint32_t{},
                                static_cast<std::uint32_t>(definitions_ids_.size())) |
               std::views::transform([](std::uint32_t index) { return TypeId{index}; });
    }
    auto declared(DeclarationHandle declaration) const -> TypeId {
        return declared_.at(declaration);
    }
    auto find_declared(lispb::ModuleHandle module, StringId name) const -> std::optional<TypeId>;
    auto find_registered(StringId name) const -> std::optional<TypeId>;
    auto find_reference(Diagnostics& diagnostics,
                        lispb::TypeRefId reference,
                        lispb::ModuleHandle module) const -> ErrorOr<std::optional<TypeId>>;
    // Every authored occurrence is bound before semantic definitions and lowering.
    auto resolved(lispb::ModuleHandle module, lispb::TypeRefId reference) const
        -> ResolvedOccurrenceId;
    auto dependencies_of(TypeId id) const -> std::span<TypeId const>;
    auto module(TypeUseId id) const -> lispb::ModuleHandle;
    auto owner(TypeUseId id) const -> std::optional<TypeId>;
    auto target(TypeUseId id) const -> ResolvedOccurrenceId;
    auto kind(TypeUseId id) const -> lispb::TypeReferenceKind;
    auto type_uses() const {
        return std::views::iota(std::uint32_t{}, static_cast<std::uint32_t>(use_modules_.size())) |
               std::views::transform([](std::uint32_t index) { return TypeUseId{index}; });
    }
    auto declaration_module(lispb::DeclarationHandle declaration) const -> lispb::ModuleHandle;
    auto complete_dependencies() const -> lispb::detail::CompleteDependencies const& {
        return complete_dependencies_;
    }
  private:
    friend TypeGraphBuilder;

    struct ModuleTypeReference {
        auto operator<=>(ModuleTypeReference const&) const = default;

        lispb::ModuleHandle module;
        lispb::TypeRefId reference;
    };

    struct ModuleDeclarationName {
        auto operator<=>(ModuleDeclarationName const&) const = default;

        lispb::ModuleHandle module;
        StringId name;
    };

    auto index(TypeId id) const -> std::uint32_t;
    auto index(TypeUseId id) const -> std::uint32_t;

    TypeDefinitions definitions_;
    EnumDomains enum_domains_;
    ResolvedOccurrences occurrences_;
    SoaBodies bodies_;
    std::map<DeclarationHandle, Table> tables_;
    std::map<SoaMemberId, DeclarationHandle> nested_;
    std::vector<BitLayout> bit_layouts_;
    lispb::Declarations* declarations_{};
    lispb::cpp::CppTypes* cpp_types_{};
    std::vector<TypeOrigin> origins_;
    std::vector<StringId> module_names_;
    std::vector<StringId> namespace_names_;
    std::vector<StringId> names_;
    std::vector<StringId> cpp_spellings_;
    std::vector<TypeDefinitionId> definitions_ids_;
    std::vector<lispb::ModuleHandle> modules_;
    std::vector<lispb::DeclarationHandle> source_declarations_;

    lispb::detail::CompleteDependencies complete_dependencies_;
    std::vector<TypeEdgeRange> dependency_ranges_;
    std::vector<TypeId> dependencies_;
    std::vector<lispb::ModuleHandle> use_modules_;
    std::vector<std::optional<TypeId>> use_owners_;
    std::vector<lispb::TypeReferenceCategory> use_categories_;
    std::vector<ResolvedOccurrenceId> use_targets_;
    std::vector<lispb::TypeReferenceKind> use_kinds_;
    std::map<ModuleHandle, std::vector<DeclarationHandle>> expanded_, order_;
    std::map<DeclarationHandle, std::vector<StringId>> generated_names_;
    std::set<ModuleHandle> emitting_;
    std::set<ModuleHandle> reader_modules_;
    std::map<ModuleTypeReference, ResolvedOccurrenceId> bindings_;
    std::map<StringId, cpp::CppTypeId> dependency_types_;
    std::map<StringId, TypeId> registered_types_;
    std::map<DeclarationHandle, TypeId> declared_;
    std::map<ModuleDeclarationName, TypeId> declarations_by_module_name_;
    std::multimap<StringId, TypeId> declarations_by_spelling_;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto resolve_type_graph(Diagnostics& diagnostics, lispb::Manifest const& manifest)
    -> ErrorOr<TypeGraph>;
auto forward_declaration_kind(TypeId node, TypeGraph const& graph)
    -> std::optional<lispb::LanguageKeyword>;
auto uses_forward_declaration(ResolvedOccurrenceId reference,
                              TypeGraph const& graph,
                              lispb::TypeReferenceKind kind = lispb::TypeReferenceKind::ordinary)
    -> bool;
auto uses_cross_module_signature_forward_declaration(ResolvedOccurrenceId reference,
                                                     lispb::TypeReferenceKind kind,
                                                     TypeGraph const& graph) -> bool;
}
