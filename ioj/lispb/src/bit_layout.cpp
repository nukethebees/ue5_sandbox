#include <lispb/schema/bit_layout.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/bit_placement_flags.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/enum_domains.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/tagged_union_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace lispb {
namespace {

class BitLayoutResolver {
  public:
    explicit BitLayoutResolver(TypeGraph const& graph)
        : graph_{graph}
        , defs_{graph.definitions()}
        , children_{defs_.children}
        , layouts_(graph.slot_count())
        , extents_(children_.source.size()) {}

    auto resolve(Diagnostics& diagnostics, Declarations const& store, std::span<TypeId const> order)
        -> ErrorOr<std::vector<BitLayout>> {
        using Result = ErrorOr<std::vector<BitLayout>>;

        for (auto type : order) {
            ASSIGN_OR_RETURN(layouts_[graph_.index(type)].encoded_bits,
                             width(diagnostics, store, type));
        }

        for (auto type : graph_.types()) {
            RETURN_IF_ERROR(build(diagnostics, store, type));
        }

        return ok<Result>(std::move(layouts_));
    }

  private:
    auto build(Diagnostics& diagnostics, Declarations const& store, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;

        auto& result{layouts_[graph_.index(type)]};
        if (!result.encoded_bits) {
            if (type.kind() == LanguageKeyword::tagged_union ||
                (type.kind() == LanguageKeyword::record &&
                 store.records.packed[type.declaration()])) {
                return diagnostics
                    .add<DiagnosticKind::packed_projection_has_no_fixed_width_encoding>(
                        {}, diagnostics.strings().view(graph_.name(type)));
            }

            return {};
        }

        auto const bits{*result.encoded_bits};
        if (bits > 64 && type.kind() == LanguageKeyword::record &&
            !store.records.packed[type.declaration()]) {
            return {};
        }

        flatten(diagnostics.strings(), store, result, type, "", 0, {}, {});
        if (!result.root.alternatives.empty()) {
            std::ranges::sort(
                result.root.alternatives, {}, [](auto const& item) { return item.guard.value; });
        }

        if (type.kind() == LanguageKeyword::integer_scalar) {
            append(result, {.type = type, .path = "value", .bits = bits});
            result.default_raw_value = 0;
        } else {
            ASSIGN_OR_RETURN(result.default_raw_value,
                             default_value(diagnostics, store, type, result));
        }

        return {};
    }

    auto children_of(TypeId const type) const -> std::span<ResolvedChildId const> {
        if (type.kind() == LanguageKeyword::record) {
            return defs_.records.members_of(type);
        }

        return {};
    }

    auto child_type(ResolvedChildId const row) const -> TypeId {
        return graph_.type(children_.semantic_type[row]);
    }

    auto extent(Declarations const& store, ResolvedChildId id) -> std::optional<std::uint32_t> {
        auto const occurrence{children_.semantic_type[id]};
        if (!store.type_refs.plain(occurrence)) {
            return {};
        }

        auto const bits{layouts_[graph_.index(child_type(id))].encoded_bits};
        auto const count{children_.count[id].value_or(1)};
        if (!bits || (*bits && count > std::numeric_limits<std::uint32_t>::max() / *bits)) {
            return {};
        }

        auto const result{static_cast<std::uint32_t>(*bits * count)};
        extents_[id] = result;

        return result;
    }

    auto width(Diagnostics& diagnostics, Declarations const& store, TypeId const type)
        -> ErrorOr<std::optional<std::uint32_t>> {
        using Result = ErrorOr<std::optional<std::uint32_t>>;

        std::optional<std::uint32_t> result;

        if (auto const scalar{integer_domain(store, type)}) {
            result = store.integer_domains.bit_width[*scalar].get();
        } else {
            switch (type.kind()) {
                case LanguageKeyword::bool_:
                    result = 1;
                    break;
                case LanguageKeyword::enum_: {
                    auto const& domains{graph_.enum_domains()};
                    result = domains.width[domains.find(type.declaration())];
                    break;
                }
                case LanguageKeyword::tagged_union: {
                    auto const& tagged{defs_.tagged_unions};
                    auto const tag{tagged.tag[type]};
                    auto const tag_bits{extent(store, tag)};
                    if (!tag_bits) {
                        return err<Result>(
                            diagnostics
                                .add<DiagnosticKind::
                                         tagged_union_discriminator_has_no_fixed_width_encoding>(
                                    {}, diagnostics.strings().view(graph_.name(type))));
                    }

                    std::uint32_t payload_bits{};

                    for (auto const& alternative : tagged.cases_of(type)) {
                        auto const child{alternative.child};
                        if (!is_valid(children_.semantic_type[child])) {
                            continue;
                        }

                        auto const bits{extent(store, child)};
                        if (!bits) {
                            return err<Result>(
                                diagnostics
                                    .add<DiagnosticKind::
                                             tagged_union_payload_has_no_fixed_width_encoding>(
                                        {},
                                        diagnostics.strings().view(children_.name[child]),
                                        diagnostics.strings().view(graph_.name(type))));
                        }

                        payload_bits = std::max(payload_bits, *bits);
                    }

                    auto const required{std::uint64_t{*tag_bits} + payload_bits};
                    auto const specified{store.tagged_unions.bits[type.declaration()]};
                    if (required > 64 || (specified && *specified < required)) {
                        return err<Result>(
                            diagnostics.add<
                                DiagnosticKind::
                                    tagged_union_discriminator_and_payload_exceed_the_encoding>(
                                {}, diagnostics.strings().view(graph_.name(type))));
                    }

                    result = specified.value_or(static_cast<std::uint32_t>(required));
                    break;
                }
                case LanguageKeyword::record: {
                    std::uint64_t total{};
                    bool fixed{true};

                    for (auto const child : children_of(type)) {
                        auto const bits{extent(store, child)};
                        if (!bits) {
                            fixed = false;
                            break;
                        }

                        total += *bits;
                        if (total > std::numeric_limits<std::uint32_t>::max()) {
                            fixed = false;
                            break;
                        }
                    }

                    if (fixed) {
                        auto const specified{store.records.bits[type.declaration()]};
                        if (specified && *specified < total) {
                            return err<Result>(
                                diagnostics.add<
                                    DiagnosticKind::declared_width_cannot_truncate_child_encodings>(
                                    {}, diagnostics.strings().view(graph_.name(type))));
                        }

                        result = specified.value_or(static_cast<std::uint32_t>(total));
                    }
                    break;
                }
                default:
                    break;
            }
        }

        return ok<Result>(result);
    }

    auto append(BitLayout& result, BitPlacement placement) const -> BitPlacementId {
        auto const id{BitPlacementId{static_cast<std::uint32_t>(result.placements.size())}};
        auto const parent{placement.parent};
        if (is_valid(parent)) {
            result.placements[parent.value].children.direct.push_back(id);
        } else {
            result.root.direct.push_back(id);
        }

        result.placements.push_back(std::move(placement));
        return id;
    }

    void flatten_tagged(Strings const& strings,
                        Declarations const& store,
                        BitLayout& result,
                        TypeId type,
                        std::string const& prefix,
                        std::uint32_t base,
                        BitPlacementId parent,
                        std::vector<BitGuard> const& guards) {

        auto const tag{defs_.tagged_unions.tag[type]};
        auto const member_path = [&](ResolvedChildId child) {
            auto const name{lispb::soa_namespace_name(strings.view(children_.name[child]))};
            return prefix.empty() ? name : std::format("{}_{}", prefix, name);
        };

        auto const tag_type{child_type(tag)};
        auto const tag_bits{*layouts_[graph_.index(tag_type)].encoded_bits};
        auto const tag_path{member_path(tag)};
        auto const tag_extent{extents_[tag]};
        append(result,
               {.child = tag,
                .type = tag_type,
                .path = tag_path,
                .parent = parent,
                .offset = base,
                .bits = tag_bits,
                .flags = lispb::BitPlacementFlags{true, false},
                .guards = guards});

        auto const cases{defs_.tagged_unions.cases_of(type)};

        for (auto const& [child, enumerator, code] : cases) {
            BitGuard const guard{tag_path, code, tag_type, enumerator};
            auto const path{member_path(child)};
            auto case_guards{guards};
            case_guards.push_back(guard);
            BitPlacementId payload;

            if (is_valid(children_.semantic_type[child])) {
                auto const payload_type{child_type(child)};
                payload = append(result,
                                 {.child = child,
                                  .type = payload_type,
                                  .path = path,
                                  .parent = parent,
                                  .offset = base + tag_extent,
                                  .bits = *layouts_[graph_.index(payload_type)].encoded_bits,
                                  .flags = lispb::BitPlacementFlags{false, true},
                                  .guards = case_guards});
            }

            auto& siblings{is_valid(parent) ? result.placements[parent.value].children
                                            : result.root};
            siblings.alternatives.push_back({guard, payload});
            if (is_valid(payload)) {

                flatten(strings,
                        store,
                        result,
                        child_type(child),
                        path,
                        base + tag_extent,
                        payload,
                        case_guards);
            }
        }

        if (is_valid(parent)) {
            std::ranges::stable_partition(result.placements[parent.value].children.alternatives,
                                          [](auto const& item) { return !is_valid(item.payload); });
        }
    }

    void flatten(Strings const& strings,
                 Declarations const& store,
                 BitLayout& result,
                 TypeId const type,
                 std::string const& prefix,
                 std::uint32_t const base,
                 BitPlacementId const parent,
                 std::vector<BitGuard> const& guards) {

        if (type.kind() == LanguageKeyword::tagged_union) {
            return flatten_tagged(strings, store, result, type, prefix, base, parent, guards);
        }

        auto const msb{type.kind() == LanguageKeyword::record &&
                       store.records.bit_order[type.declaration()] ==
                           lispb::LanguageKeyword::msb_first};
        std::uint32_t cursor{};
        auto const first{result.placements.size()};

        for (auto const child : children_of(type)) {
            auto const name{lispb::soa_namespace_name(strings.view(children_.name[child]))};
            auto const path{prefix.empty() ? name : std::format("{}_{}", prefix, name)};

            auto const child_extent{extents_[child]};
            auto const relative{
                msb ? *layouts_[graph_.index(type)].encoded_bits - cursor - child_extent : cursor};
            auto const count{children_.count[child].value_or(1)};
            auto const encoded{*layouts_[graph_.index(child_type(child))].encoded_bits};

            if (!is_valid(parent)) {
                result.members.emplace(
                    children_.source[child],
                    SemanticRange{static_cast<std::uint32_t>(result.placements.size()),
                                  static_cast<std::uint32_t>(count)});
            }

            for (std::uint64_t element{}; element < count; ++element) {
                auto const element_path{children_.count[child] ? std::format("{}_{}", path, element)
                                                               : path};
                append(result,
                       {.child = child,
                        .type = child_type(child),
                        .path = element_path,
                        .parent = parent,
                        .offset = base + relative + static_cast<std::uint32_t>(element * encoded),
                        .bits = encoded,
                        .guards = guards});
            }

            cursor += child_extent;
        }

        auto const end{result.placements.size()};

        for (auto i{first}; i < end; ++i) {
            auto const index{BitPlacementId{static_cast<std::uint32_t>(i)}};
            auto const placement{result.placements[index.value]};

            flatten(strings,
                    store,
                    result,
                    placement.type,
                    placement.path,
                    placement.offset,
                    index,
                    placement.guards);
        }
    }

    auto default_value(Diagnostics& diagnostics,
                       Declarations const& store,
                       TypeId const type,
                       BitLayout const& result) const -> ErrorOr<std::optional<std::uint64_t>> {
        using Result = ErrorOr<std::optional<std::uint64_t>>;

        if (!result.encoded_bits || *result.encoded_bits > 64) {
            return ok<Result>(std::nullopt);
        }

        std::vector<std::optional<std::uint64_t>> defaults(result.placements.size());
        bool any{};
        auto const count{result.placements.size()};

        for (std::size_t index{}; index < count; ++index) {
            auto const& placement{result.placements[index]};
            auto const kind{placement.type.kind()};
            auto const value{children_.default_value[placement.child]};
            if (!value) {
                continue;
            }

            if (kind == LanguageKeyword::record || kind == LanguageKeyword::tagged_union) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::packed_defaults_require_a_scalar_occurrence>(
                        {}, placement.path));
            }

            any = true;
            if (placement.bits == 0 || placement.bits > 64) {
                return err<Result>(
                    diagnostics.add<DiagnosticKind::packed_default_does_not_fit_its_encoding>(
                        {}, placement.path));
            }

            RETURN_IF_ERROR(validate_default(diagnostics, store, placement, *value));

            auto const encoded{
                (value->negative ? std::uint64_t{} - value->magnitude : value->magnitude) &
                integer_mask(placement.bits)};
            defaults[index] = encoded << placement.offset;
        }

        auto const invalid{type.kind() == LanguageKeyword::record
                               ? store.records.invalid_value[type.declaration()]
                               : std::nullopt};
        if (!any && invalid) {
            return ok<Result>(invalid);
        }

        if (!result.root.alternatives.empty() ||
            std::ranges::any_of(result.placements,
                                [](auto const& field) { return field.flags.discriminator(); })) {
            return ok<Result>(std::nullopt);
        }

        if (!any) {
            return ok<Result>(0);
        }

        auto const combine =
            [](std::optional<std::uint64_t> left,
               std::optional<std::uint64_t> right) -> std::optional<std::uint64_t> {
            if (left && right) {
                return *left | *right;
            }

            return std::nullopt;
        };

        auto compose = [&](auto&& self,
                           TypeId current_type,
                           BitPlacementId parent) -> ErrorOr<std::optional<std::uint64_t>> {
            using Result = ErrorOr<std::optional<std::uint64_t>>;

            std::optional<std::uint64_t> combined{0};

            for (auto id : result.children(parent).direct) {
                auto const& field{result.placements[id.value]};
                auto encoded{defaults[id.value]};

                if (field.type.kind() == LanguageKeyword::record) {
                    ASSIGN_OR_RETURN(encoded, self(self, field.type, id));
                }

                combined = combine(combined, encoded);
            }

            if (combined && current_type.kind() == LanguageKeyword::record) {
                auto const current_invalid{store.records.invalid_value[current_type.declaration()]};
                auto const local_raw{is_valid(parent)
                                         ? (*combined >> result.placements[parent.value].offset) &
                                               integer_mask(result.placements[parent.value].bits)
                                         : *combined};
                if (current_invalid == local_raw) {
                    return err<Result>(
                        diagnostics.add<
                            DiagnosticKind::packed_defaults_produce_the_invalid_representation>(
                            {}, diagnostics.strings().view(graph_.name(current_type))));
                }
            }

            return ok<Result>(combined);
        };

        return compose(compose, type, {});
    }

    auto validate_default(Diagnostics& diagnostics,
                          Declarations const& store,
                          BitPlacement const& placement,
                          lispb::PackedIntegerValue const value) const -> DiagnosticId {
        auto const scalar{integer_domain(store, placement.type)};
        auto const kind{placement.type.kind()};
        if (!scalar && !packed_integer_fits(value, placement.bits, false)) {
            return diagnostics.add<DiagnosticKind::packed_default_does_not_fit_its_scalar_encoding>(
                {}, placement.path);
        }

        if (scalar) {
            auto const& scalars{store.integer_domains};
            if ((value < scalars.minimum_value[*scalar] ||
                 value > scalars.maximum_value[*scalar]) &&
                !std::ranges::binary_search(scalars.sentinels[*scalar], value)) {
                return diagnostics.add<DiagnosticKind::packed_default_is_outside_its_scalar_domain>(
                    {}, placement.path);
            }
        }

        if (kind == LanguageKeyword::enum_) {
            auto const domain{graph_.enum_domains().find(placement.type.declaration())};
            if (!graph_.enum_domains().indices[domain].live.contains(value)) {
                return diagnostics.add<DiagnosticKind::packed_default_is_not_a_live_enum_code>(
                    {}, placement.path);
            }
        }

        return {};
    }

    TypeGraph const& graph_;
    TypeDefinitions const& defs_;
    ResolvedChildren const& children_;
    std::vector<BitLayout> layouts_;
    IndexedColumn<std::uint32_t, ResolvedChildren::Index> extents_;
};

}

auto resolve_bit_layouts(Diagnostics& diagnostics,
                         Declarations const& store,
                         TypeGraph const& graph,
                         std::span<TypeId const> order) -> ErrorOr<std::vector<BitLayout>> {
    return BitLayoutResolver{graph}.resolve(diagnostics, store, order);
}

}
