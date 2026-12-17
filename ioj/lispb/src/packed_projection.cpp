#include "cpp_export.h"

#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <set>
#include <utility>

namespace lispb::cpp {
auto storage_bits(BitLayout const& layout) -> std::uint32_t {
    auto const bits{*layout.encoded_bits};
    return bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
}

auto CppExport::hidden(BitLayout const& layout, BitPlacement const& placement) const -> bool {
    for (auto id{placement.parent}; is_valid(id); id = layout.placements[id.value].parent) {
        if (boundary(layout.placements[id.value])) {
            return true;
        }
    }
    return false;
}

auto read_only(BitLayout const& layout, TypeId type, BitPlacement const& placement) -> bool {
    for (auto id{placement.parent}; is_valid(id); id = layout.placements[id.value].parent) {
        if (layout.placements[id.value].type.kind() == LanguageKeyword::tagged_union) {
            return true;
        }
    }
    return type.kind() == LanguageKeyword::tagged_union;
}

static void inputs(CppExport const& output_types,
                   BitLayout const& layout,
                   BitPlacementId parent,
                   std::span<BitPlacementId const> selection,
                   std::vector<BitPlacementId>& output) {
    for (auto id : layout.children(parent).direct) {
        auto const& field{layout.placements[id.value]};
        auto const selected{!selection.empty() && selection.front() == id};
        if ((field.flags.alternative() && !selected) || field.flags.discriminator()) {
            continue;
        }

        if (selected && selection.size() > 1) {
            inputs(output_types, layout, id, selection.subspan(1), output);
        } else if (output_types.addressable(field) ||
                   field.type.kind() == LanguageKeyword::tagged_union) {
            output.push_back(id);
        } else {
            inputs(output_types, layout, id, {}, output);
        }
    }
}

static auto validate_names(Diagnostics& diagnostics,
                           Declarations const& decls,
                           TypeGraph const& graph,
                           CppExport const& output,
                           BitLayout const& result,
                           TypeId const type) -> DiagnosticId {
    using Result = DiagnosticId;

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

    auto const root_kind{type.kind()};
    if (root_kind == LanguageKeyword::record || root_kind == LanguageKeyword::tagged_union) {
        if (root_kind == LanguageKeyword::record &&
            decls.records.invalid_value[type.declaration()]) {
            names.insert("invalid_value");
        }
    } else {
        names.insert({"value_type",
                      "value_layout",
                      "value",
                      "set_value",
                      "is_valid_value",
                      "is_valid_value_domain"});
    }

    auto const owner_name{std::string{diagnostics.strings().view(graph.name(type))}};
    if (!names.insert(owner_name).second) {
        return diagnostics.add<DiagnosticKind::owning_type_name_collides_with_generated_cpp_member>(
            {}, owner_name, diagnostics.strings().view(graph.name(type)));
    }

    if (root_kind == LanguageKeyword::integer_scalar) {
        for (auto const code :
             decls.items(decls.integer_domains
                             .named_codes[decls.integer_scalars.domain[type.declaration()]])) {
            auto const name{
                std::string{diagnostics.strings().view(decls.packed_named_codes.name[code])}};
            if (!names.insert(name).second) {
                return diagnostics.add<DiagnosticKind::projected_scalar_cpp_name_collision>(
                    {}, name, diagnostics.strings().view(graph.name(type)));
            }
        }
        return {};
    }

    for (auto const& factory : output.packed.at(type).factories) {
        if (!names.insert(factory.name).second) {
            return diagnostics.add<DiagnosticKind::flattened_packed_factory_name_collision>(
                {}, factory.name.substr(5), owner_name);
        }
    }

    for (auto const& value : result.placements) {
        if (output.hidden(result, value)) {
            continue;
        }

        auto const& accessor{value.path};
        auto const kind{value.type.kind()};
        auto const add_name = [&](std::string const& name) -> DiagnosticId {
            if (!names.insert(name).second) {
                return diagnostics.add<DiagnosticKind::flattened_packed_cpp_name_collision_at>(
                    {}, value.path, name, diagnostics.strings().view(graph.name(type)));
            }

            return {};
        };

        auto const read_only{cpp::read_only(result, type, value)};
        if (output.boundary(value)) {
            RETURN_IF_ERROR(add_name(accessor));

            RETURN_IF_ERROR(add_name(accessor + "_layout"));

            if (!read_only) {
                RETURN_IF_ERROR(add_name("set_" + accessor));
            }
            continue;
        }

        if (kind == LanguageKeyword::record &&
            decls.records.invalid_value[value.type.declaration()]) {
            RETURN_IF_ERROR(add_name(accessor + "_invalid_value"));
        }

        if (!read_only) {
            RETURN_IF_ERROR(add_name("set_" + accessor));
        }

        for (auto const& name : {accessor,
                                 "is_valid_" + accessor,
                                 std::format("is_valid_{}_domain", accessor),
                                 accessor + "_layout"}) {
            RETURN_IF_ERROR(add_name(name));
        }

        if (auto const domain{integer_domain(decls, value.type)}) {
            for (auto const code : decls.items(decls.integer_domains.named_codes[*domain])) {
                auto const name{std::format(
                    "{}_{}",
                    accessor,
                    std::string{diagnostics.strings().view(decls.packed_named_codes.name[code])})};
                RETURN_IF_ERROR(add_name(name));
            }
        }
    }

    return {};
}

auto project_packed(Diagnostics& diagnostics,
                    Declarations const& store,
                    TypeGraph const& graph,
                    CppExport& output) -> DiagnosticId {
    using Result = DiagnosticId;
    auto const& children{store.child_occurrences};

    for (auto& [type, projection] : output.packed) {
        auto const& layout{graph.bit_layout(type)};
        auto const bits{layout.encoded_bits.value_or(0)};
        if (bits == 0 || bits > 64) {
            return diagnostics
                .add<DiagnosticKind::packed_cpp_owners_require_an_encoding_between_1_and_64>(
                    {}, diagnostics.strings().view(graph.name(type)));
        }

        if (type.kind() == LanguageKeyword::record) {
            auto const invalid{store.records.invalid_value[type.declaration()]};
            if (invalid && *invalid > integer_mask(storage_bits(layout))) {
                return diagnostics.add<DiagnosticKind::invalid_value_exceeds_the_owning_storage>(
                    {}, diagnostics.strings().view(graph.name(type)));
            }
        }

        std::uint32_t index{};
        for (auto const& p : layout.placements) {
            if (output.addressable(p) && !output.hidden(layout, p)) {
                projection.accessors.push_back(BitPlacementId{index});
            }
            ++index;
            if (p.type.kind() == LanguageKeyword::enum_) {
                auto const& domains{graph.enum_domains()};
                auto const domain{domains.find(p.type.declaration())};
                if (domains.signedness[domain] == EnumSignedness::signed_) {
                    return diagnostics
                        .add<DiagnosticKind::packed_enum_members_require_an_unsigned_encoding>(
                            {}, diagnostics.strings().view(graph.name(p.type)));
                }
                if (!output.spelling(p.type).value && !domains.indices[domain].known) {
                    return diagnostics
                        .add<DiagnosticKind::logical_only_packed_enums_require_numeric_codes>(
                            {}, diagnostics.strings().view(graph.name(p.type)));
                }
            }
        }

        std::vector<BitPlacementId> selection;
        auto factories = [&](auto&& self, BitPlacementId parent, bool with_payload) -> void {
            auto const& fields{layout.children(parent)};
            for (auto const& item : fields.alternatives) {
                if (is_valid(item.payload) != with_payload) {
                    continue;
                }
                if (with_payload) {
                    auto const& payload{layout.placements[item.payload.value]};
                    if (payload.type.kind() == LanguageKeyword::tagged_union &&
                        !output.boundary(payload)) {
                        continue;
                    }
                }
                auto& factory{projection.factories.emplace_back()};
                factory.name =
                    "make_" + (is_valid(parent) ? layout.placements[parent.value].path + "_" : "") +
                    soa_namespace_name(
                        diagnostics.strings().view(store.enumerators.name[item.guard.enumerator]));
                if (is_valid(parent)) {
                    factory.guards = layout.placements[parent.value].guards;
                }
                factory.guards.push_back(item.guard);
                selection.push_back(item.payload);
                inputs(output, layout, {}, selection, factory.inputs);
                selection.pop_back();
            }

            for (auto id : fields.direct) {
                if (!output.boundary(layout.placements[id.value])) {
                    selection.push_back(id);
                    self(self, id, with_payload);
                    selection.pop_back();
                }
            }
        };
        factories(factories, {}, true);
        factories(factories, {}, false);
        RETURN_IF_ERROR(validate_names(diagnostics, store, graph, output, layout, type));
        if (projection.factories.empty()) {
            BitFactory constructor;
            inputs(output, layout, {}, {}, constructor.inputs);
            if (!constructor.inputs.empty()) {
                projection.factories.push_back(std::move(constructor));
            }
        }
    }

    for (auto const type : graph.types()) {
        auto const source{type.declaration()};
        if (source.kind() != LanguageKeyword::record || !output.module(type).value) {
            continue;
        }

        auto const& fields{graph.definitions().records.fields[type]};
        if (output.packed.contains(type)) {
            auto const& layout{graph.bit_layout(type)};

            for (auto& [key, accessors] : fields.accessors) {
                for (auto& accessor : accessors.fields) {
                    auto const range{layout.members.at(accessor.member)};

                    for (auto const& placement : layout.elements(range)) {
                        if (placement.flags.discriminator()) {
                            return diagnostics.add<
                                DiagnosticKind::
                                    enum_accessor_cannot_independently_set_packed_discriminator>(
                                {}, placement.path);
                        }

                        if (!output.addressable(placement)) {
                            return diagnostics.add<
                                DiagnosticKind::enum_accessor_needs_an_addressable_packed_member>(
                                {}, placement.path);
                        }
                    }
                }
            }
        }

        for (auto& group : output.groups[type]) {
            for (auto& field : group.fields) {
                if (!field.storage.value && !store.records.packed[source]) {
                    continue;
                }

                auto const owner{field.storage.value ? graph.type(children.type[field.storage])
                                                     : type};
                auto const& layout{graph.bit_layout(owner)};
                auto const found{layout.members.find(field.member)};
                if (found == layout.members.end() || children.count[field.member] ||
                    !output.addressable(layout.placements[found->second.begin]) ||
                    layout.placements[found->second.begin].flags.discriminator()) {
                    return diagnostics
                        .add<DiagnosticKind::group_field_has_no_independent_packed_accessor>(
                            {}, diagnostics.strings().view(children.name[field.member]));
                }

                auto const& placement{layout.placements[found->second.begin]};
                field.accessor = placement.path;
                field.logical_type = placement.type;
            }
        }
    }

    return {};
}

}
