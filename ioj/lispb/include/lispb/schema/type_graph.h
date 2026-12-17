#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_layout.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/physical_type_use.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/resolved_occurrences.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/type_definitions.h>
#include <lispb/schema/type_origin.h>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <vector>

namespace lispb {
class Strings;
class Declarations;
struct Manifest;
class TypeGraphBuilder;

namespace cpp {
class CppTypes;
}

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

    auto emits_cpp(ModuleHandle module) const -> bool {
        return module.kind() != LanguageKeyword::export_cpp || emitting_.contains(module);
    }

    auto definitions() const -> TypeDefinitions const& { return definitions_; }
    auto enum_domains() const -> EnumDomains const& { return enum_domains_; }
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

    auto mapped(TypeId id) const -> bool { return mapped_.contains(id); }
    auto origin(TypeId id) const -> TypeOrigin;
    auto namespace_name(TypeId id) const -> StringId;
    auto name(TypeId id) const -> StringId;
    auto cpp_spelling(TypeId id) const -> StringId;
    auto module(TypeId id) const -> lispb::ModuleHandle;
    auto nested_table(ResolvedOccurrenceId id) const -> lispb::DeclarationHandle;

    auto types() const -> std::span<TypeId const> { return types_; }
    auto index(TypeId id) const -> std::uint32_t;
    auto slot_count() const -> std::size_t { return cpp_spellings_.size(); }

    // Every authored occurrence is bound before semantic definitions and lowering.
    auto resolved(lispb::ModuleHandle module, lispb::TypeRefId reference) const
        -> ResolvedOccurrenceId;

    auto forward_declarations(ModuleHandle module) const
        -> std::map<TypeId, LanguageKeyword> const& {
        return forwards_.at(module);
    }

    auto declaration_module(lispb::DeclarationHandle declaration) const -> lispb::ModuleHandle;

  private:
    friend TypeGraphBuilder;

    struct ModuleTypeReference {
        auto operator<=>(ModuleTypeReference const&) const = default;

        lispb::ModuleHandle module;
        lispb::TypeRefId reference;
    };

    TypeDefinitions definitions_;
    EnumDomains enum_domains_;
    ResolvedOccurrences occurrences_;

    SoaBodies bodies_;
    std::map<DeclarationHandle, Table> tables_;
    std::map<SoaMemberId, DeclarationHandle> nested_;
    std::vector<BitLayout> bit_layouts_;

    lispb::Declarations* declarations_{};
    lispb::cpp::CppTypes* cpp_types_{};

    std::array<std::uint32_t, 256> bases_{};
    std::vector<TypeId> types_;
    std::vector<TypeOrigin> origins_;
    std::vector<StringId> namespace_names_;
    std::vector<StringId> names_;
    std::vector<StringId> cpp_spellings_;
    std::vector<lispb::ModuleHandle> modules_;

    std::map<ModuleHandle, std::map<TypeId, LanguageKeyword>> forwards_;

    std::map<ModuleHandle, std::vector<DeclarationHandle>> expanded_, order_;
    std::map<DeclarationHandle, std::vector<StringId>> generated_names_;
    std::set<ModuleHandle> emitting_;

    std::map<ModuleTypeReference, ResolvedOccurrenceId> bindings_;
    std::set<TypeId> mapped_;
};

auto resolve_type_graph(Diagnostics& diagnostics, lispb::Manifest const& manifest)
    -> ErrorOr<TypeGraph>;
}
