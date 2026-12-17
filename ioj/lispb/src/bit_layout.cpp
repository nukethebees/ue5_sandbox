#include <lispb/schema/bit_layout.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/schema/declarations/bit_placement_flags.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_schema.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/integer_domain.h>
#include <lispb/schema/tagged_union_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <format>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace lispb::schema {
namespace {

class BitLayoutResolver {
  public:
    explicit BitLayoutResolver(TypeGraph const& graph)
        : graph_{graph}
        , defs_{graph.definitions()}
        , children_{defs_.children}
        , layouts_(graph.types().size())
        , extents_(children_.source.size()) {}

    auto resolve(Diagnostics& diagnostics, std::span<TypeId const> order)
        -> ErrorOr<std::vector<BitLayout>> {
        using Result = ErrorOr<std::vector<BitLayout>>;
        for (auto type : order) {
            ASSIGN_OR_RETURN(layouts_[type.value].encoded_bits, width(diagnostics, type));
        }
        for (auto type : graph_.types()) {
            RETURN_IF_ERROR(build(diagnostics, type));
        }
        return ok<Result>(std::move(layouts_));
    }
  private:
    auto build(Diagnostics& diagnostics, TypeId type) -> DiagnosticId {
        using Result = DiagnosticId;
        auto& result{layouts_[type.value]};
        if (!result.encoded_bits) {
            auto const definition{graph_.definition(type)};
            if (is_packed_projection(graph_, type) ||
                definition.kind() == TypeDefinitionKind::tagged_union ||
                (definition.kind() == TypeDefinitionKind::record &&
                 defs_.records.packed[definition])) {
                return diagnostics
                    .add<DiagnosticKind::packed_projection_has_no_fixed_width_encoding>(
                        {}, graph_.strings().view(graph_.name(type)));
            }
            return {};
        }
        auto const bits{*result.encoded_bits};
        if (bits <= 64) {
            result.storage_bits = bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
        }
        if (is_packed_projection(graph_, type) && (bits == 0 || bits > 64)) {
            return diagnostics
                .add<DiagnosticKind::packed_cpp_owners_require_an_encoding_between_1_and_64>(
                    {}, graph_.strings().view(graph_.name(type)));
        }
        auto const definition{graph_.definition(type)};
        if (bits > 64 && definition.kind() == TypeDefinitionKind::record &&
            !defs_.records.packed[definition]) {
            return {};
        }
        if (is_packed_projection(graph_, type) && definition.kind() == TypeDefinitionKind::record) {
            auto const invalid{defs_.records.invalid_raw_value[definition]};
            if (invalid && *invalid > integer_mask(result.storage_bits)) {
                return diagnostics.add<DiagnosticKind::invalid_value_exceeds_the_owning_storage>(
                    {}, graph_.strings().view(graph_.name(type)));
            }
        }
        root_ = type;
        flatten(result, type, "", 0, {}, {});
        if (!result.root.alternatives.empty()) {
            std::ranges::sort(
                result.root.alternatives, {}, [](auto const& item) { return item.guard.value; });
        }

        if (is_packed_projection(graph_, type)) {
            std::ranges::stable_partition(
                pending_, [](auto const& item) { return is_valid(item.selection.back()); });
            for (auto& item : pending_) {
                inputs(result, {}, item.selection, item.factory.inputs);
                result.factories.push_back(std::move(item.factory));
            }
            pending_.clear();
            RETURN_IF_ERROR(validate_names(diagnostics, result, type));
            if (definition.kind() == TypeDefinitionKind::integer_scalar) {
                append(result, {.type = type, .path = "value", .bits = bits});
            }
            if (result.factories.empty()) {
                BitFactory constructor;
                inputs(result, {}, {}, constructor.inputs);
                if (!constructor.inputs.empty()) {
                    result.factories.push_back(std::move(constructor));
                }
            }
        }
        if (is_packed_projection(graph_, type)) {
            for (auto const& placement : result.placements) {
                if (graph_.definition(placement.type).kind() != TypeDefinitionKind::enumeration) {
                    continue;
                }
                auto const row{graph_.definition(placement.type)};
                auto const domain{defs_.enums.domain[row]};
                if (graph_.enum_domains().signedness[domain] == EnumSignedness::signed_) {
                    return diagnostics
                        .add<DiagnosticKind::packed_enum_members_require_an_unsigned_encoding>(
                            {}, graph_.strings().view(graph_.name(placement.type)));
                }
                if (!graph_.strings().view(graph_.cpp_spelling(placement.type)).empty()) {
                    continue;
                }
                if (!graph_.enum_domains().indices[domain].known) {
                    return diagnostics
                        .add<DiagnosticKind::logical_only_packed_enums_require_numeric_codes>(
                            {}, graph_.strings().view(graph_.name(placement.type)));
                }
            }
        }
        if (definition.kind() == TypeDefinitionKind::integer_scalar) {
            result.default_raw_value = 0;
        } else {
            ASSIGN_OR_RETURN(result.default_raw_value, default_value(diagnostics, type, result));
        }
        return {};
    }
    auto children_of(TypeId const type) const -> std::span<ChildOccurrenceId const> {
        auto const definition{graph_.definition(type)};
        if (definition.kind() == TypeDefinitionKind::record) {
            return defs_.records.members_of(definition);
        }
        return {};
    }
    auto child_type(ChildOccurrenceId const row) const -> TypeId {
        return graph_.occurrences().type[children_.semantic_type[row]];
    }
    auto extent(ChildOccurrenceId id) -> std::optional<std::uint32_t> {
        auto const occurrence{children_.semantic_type[id]};
        auto const& occurrences{graph_.occurrences()};
        if (!occurrences.contains_value(occurrence) ||
            occurrences.physical_flags[occurrence].cv_qualified()) {
            return {};
        }
        auto const bits{layouts_[child_type(id).value].encoded_bits};
        auto const count{children_.count[id].value_or(1)};
        if (!bits || (*bits && count > std::numeric_limits<std::uint32_t>::max() / *bits)) {
            return {};
        }
        auto const result{static_cast<std::uint32_t>(*bits * count)};
        extents_[id] = result;
        return result;
    }
    auto width(Diagnostics& diagnostics, TypeId const type)
        -> ErrorOr<std::optional<std::uint32_t>> {
        using Result = ErrorOr<std::optional<std::uint32_t>>;

        auto const definition{graph_.definition(type)};
        std::optional<std::uint32_t> result;
        if (auto const scalar{integer_domain(graph_, type)}) {
            result = graph_.declarations().integer_domains.bit_width[*scalar].get();
        } else {
            switch (definition.kind()) {
                case TypeDefinitionKind::external: {
                    auto const spelling{graph_.strings().view(graph_.cpp_spelling(type))};
                    if (spelling == "bool") {
                        result = 1;
                    } else if (auto integer{cpp::fixed_width_integer(spelling)}) {
                        result = static_cast<std::uint32_t>(cpp::bit_count(integer->type.width()));
                    }
                    break;
                }
                case TypeDefinitionKind::enumeration: {
                    result = defs_.enums.bit_width[definition];
                    break;
                }
                case TypeDefinitionKind::tagged_union: {
                    auto const& tagged{defs_.tagged_unions};
                    auto const tag{tagged.tag[definition]};
                    auto const tag_bits{extent(tag)};
                    if (!tag_bits) {
                        return err<Result>(
                            diagnostics
                                .add<DiagnosticKind::
                                         tagged_union_discriminator_has_no_fixed_width_encoding>(
                                    {}, graph_.strings().view(graph_.name(type))));
                    }
                    std::uint32_t payload_bits{};
                    for (auto const& alternative : tagged.cases_of(definition)) {
                        auto const child{alternative.child};
                        if (!is_valid(children_.semantic_type[child])) {
                            continue;
                        }
                        auto const bits{extent(child)};
                        if (!bits) {
                            return err<Result>(
                                diagnostics
                                    .add<DiagnosticKind::
                                             tagged_union_payload_has_no_fixed_width_encoding>(
                                        {},
                                        graph_.strings().view(children_.name[child]),
                                        graph_.strings().view(graph_.name(type))));
                        }
                        payload_bits = std::max(payload_bits, *bits);
                    }
                    auto const required{std::uint64_t{*tag_bits} + payload_bits};
                    if (required > 64 ||
                        (tagged.bits[definition] && *tagged.bits[definition] < required)) {
                        return err<Result>(
                            diagnostics.add<
                                DiagnosticKind::
                                    tagged_union_discriminator_and_payload_exceed_the_encoding>(
                                {}, graph_.strings().view(graph_.name(type))));
                    }
                    result = tagged.bits[definition].value_or(static_cast<std::uint32_t>(required));
                    break;
                }
                case TypeDefinitionKind::record: {
                    std::uint64_t total{};
                    bool fixed{true};
                    for (auto const child : children_of(type)) {
                        auto const bits{extent(child)};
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
                        auto const specified{defs_.records.bits[definition]};
                        if (specified && *specified < total) {
                            return err<Result>(
                                diagnostics.add<
                                    DiagnosticKind::declared_width_cannot_truncate_child_encodings>(
                                    {}, graph_.strings().view(graph_.name(type))));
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
    auto tagged(TypeId type) const -> bool {
        return graph_.definition(type).kind() == TypeDefinitionKind::tagged_union;
    }

    auto append(BitLayout& result, BitPlacement placement) const -> BitPlacementId {
        auto const id{BitPlacementId{static_cast<std::uint32_t>(result.placements.size())}};
        auto const parent{placement.parent};
        if (is_valid(parent)) {
            auto& owner{result.placements[parent.value]};
            placement.hidden = owner.hidden || owner.boundary;
            placement.read_only = owner.read_only || tagged(owner.type);
            owner.children.direct.push_back(id);
        } else {
            placement.read_only = tagged(root_);
            result.root.direct.push_back(id);
        }
        placement.boundary = (placement.flags.alternative() || tagged(placement.type)) &&
                             is_packed_projection(graph_, placement.type);
        placement.addressable = is_addressable(graph_, placement);
        if (!placement.hidden && placement.addressable) {
            result.accessors.push_back(id);
        }
        result.placements.push_back(std::move(placement));
        return id;
    }

    void inputs(BitLayout const& layout,
                BitPlacementId parent,
                std::span<BitPlacementId const> selection,
                std::vector<BitPlacementId>& output) const {
        for (auto id : layout.children(parent).direct) {
            auto const& field{layout.placements[id.value]};
            auto const selected{!selection.empty() && selection.front() == id};
            if ((field.flags.alternative() && !selected) || field.flags.discriminator()) {
                continue;
            }
            if (selected && selection.size() > 1) {
                inputs(layout, id, selection.subspan(1), output);
            } else if (field.addressable || tagged(field.type)) {
                output.push_back(id);
            } else {
                inputs(layout, id, {}, output);
            }
        }
    }

    void flatten_tagged(BitLayout& result,
                        TypeId type,
                        std::string const& prefix,
                        std::uint32_t base,
                        BitPlacementId parent,
                        std::vector<BitGuard> const& guards) {

        auto const definition{graph_.definition(type)};
        auto const tag{defs_.tagged_unions.tag[definition]};
        auto const member_path = [&](ChildOccurrenceId child) {
            auto const name{
                lispb::soa_namespace_name(graph_.strings().view(children_.name[child]))};
            return prefix.empty() ? name : std::format("{}_{}", prefix, name);
        };
        auto const tag_type{child_type(tag)};
        auto const tag_bits{*layouts_[tag_type.value].encoded_bits};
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

        auto const cases{defs_.tagged_unions.cases_of(definition)};
        for (auto const& [child, enumerator, code] : cases) {
            BitGuard const guard{tag_path, base, tag_bits, code, tag_type, enumerator};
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
                                  .bits = *layouts_[payload_type.value].encoded_bits,
                                  .flags = lispb::BitPlacementFlags{false, true},
                                  .guards = case_guards});
            }
            auto& siblings{is_valid(parent) ? result.placements[parent.value].children
                                            : result.root};
            siblings.alternatives.push_back({guard, payload});
            if (is_packed_projection(graph_, root_) &&
                (!is_valid(parent) || (!result.placements[parent.value].hidden &&
                                       !result.placements[parent.value].boundary)) &&
                (!is_valid(payload) || !tagged(result.placements[payload.value].type) ||
                 result.placements[payload.value].boundary)) {
                auto& item{pending_.emplace_back()};
                item.factory.name = "make_" + path;
                item.factory.guards = case_guards;
                item.selection = ancestors_;
                item.selection.push_back(payload);
            }
            if (is_valid(payload)) {
                ancestors_.push_back(payload);
                flatten(result, child_type(child), path, base + tag_extent, payload, case_guards);
                ancestors_.pop_back();
            }
        }
        if (is_valid(parent)) {
            std::ranges::stable_partition(result.placements[parent.value].children.alternatives,
                                          [](auto const& item) { return !is_valid(item.payload); });
        }
    }

    void flatten(BitLayout& result,
                 TypeId const type,
                 std::string const& prefix,
                 std::uint32_t const base,
                 BitPlacementId const parent,
                 std::vector<BitGuard> const& guards) {

        auto const definition{graph_.definition(type)};
        if (definition.kind() == TypeDefinitionKind::tagged_union) {
            return flatten_tagged(result, type, prefix, base, parent, guards);
        }
        auto const msb{definition.kind() == TypeDefinitionKind::record &&
                       defs_.records.bit_order[definition] == lispb::LanguageKeyword::msb_first};
        std::uint32_t cursor{};
        std::vector<BitPlacementId> direct;
        for (auto const child : children_of(type)) {
            auto const name{
                lispb::soa_namespace_name(graph_.strings().view(children_.name[child]))};
            auto const path{prefix.empty() ? name : std::format("{}_{}", prefix, name)};
            auto const child_extent{extents_[child]};
            auto const relative{msb ? *layouts_[type.value].encoded_bits - cursor - child_extent
                                    : cursor};
            auto const count{children_.count[child].value_or(1)};
            auto const encoded{*layouts_[child_type(child).value].encoded_bits};
            if (!is_valid(parent)) {
                result.members.emplace(
                    children_.source[child],
                    SemanticRange{static_cast<std::uint32_t>(result.placements.size()),
                                  static_cast<std::uint32_t>(count)});
            }
            for (std::uint64_t element{}; element < count; ++element) {
                auto const element_path{children_.count[child] ? std::format("{}_{}", path, element)
                                                               : path};
                auto const index{append(
                    result,
                    {.child = child,
                     .type = child_type(child),
                     .path = element_path,
                     .parent = parent,
                     .offset = base + relative + static_cast<std::uint32_t>(element * encoded),
                     .bits = encoded,
                     .guards = guards})};
                direct.push_back(index);
            }
            cursor += child_extent;
        }
        for (auto const index : direct) {
            auto const placement{result.placements[index.value]};
            ancestors_.push_back(index);
            flatten(
                result, placement.type, placement.path, placement.offset, index, placement.guards);
            ancestors_.pop_back();
        }
    }
    auto validate_names(Diagnostics& diagnostics, BitLayout const& result, TypeId const type) const
        -> DiagnosticId {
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
        auto const& decls{graph_.declarations()};
        auto const root_definition{graph_.definition(type)};
        auto const root_kind{root_definition.kind()};
        if (root_kind == TypeDefinitionKind::record ||
            root_kind == TypeDefinitionKind::tagged_union) {
            if (root_kind == TypeDefinitionKind::record &&
                defs_.records.invalid_raw_value[root_definition]) {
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
        auto const owner_name{std::string{graph_.strings().view(graph_.name(type))}};
        if (!names.insert(owner_name).second) {
            return diagnostics
                .add<DiagnosticKind::owning_type_name_collides_with_generated_cpp_member>(
                    {}, owner_name, graph_.strings().view(graph_.name(type)));
        }
        if (root_kind == TypeDefinitionKind::integer_scalar) {
            for (auto const code :
                 decls.items(decls.integer_domains
                                 .named_codes[defs_.integer_scalars.domain[root_definition]])) {
                auto const name{
                    std::string{graph_.strings().view(decls.packed_named_codes.name[code])}};
                if (!names.insert(name).second) {
                    return diagnostics.add<DiagnosticKind::projected_scalar_cpp_name_collision>(
                        {}, name, graph_.strings().view(graph_.name(type)));
                }
            }
        }
        for (auto const& factory : result.factories) {
            if (!names.insert(factory.name).second) {
                return diagnostics.add<DiagnosticKind::flattened_packed_factory_name_collision>(
                    {}, factory.name.substr(5), owner_name);
            }
        }
        for (auto const& value : result.placements) {
            if (value.hidden) {
                continue;
            }
            auto const& accessor{value.path};
            auto const kind{graph_.definition(value.type).kind()};
            auto const add_name = [&](std::string const& name) -> DiagnosticId {
                if (!names.insert(name).second) {
                    return diagnostics.add<DiagnosticKind::flattened_packed_cpp_name_collision_at>(
                        {}, value.path, name, graph_.strings().view(graph_.name(type)));
                }
                return {};
            };
            auto const read_only{value.read_only};
            if (value.boundary) {
                RETURN_IF_ERROR(add_name(accessor));

                RETURN_IF_ERROR(add_name(accessor + "_layout"));

                if (!read_only) {
                    RETURN_IF_ERROR(add_name("set_" + accessor));
                }
                continue;
            }
            if (kind == TypeDefinitionKind::record &&
                defs_.records.invalid_raw_value[graph_.definition(value.type)]) {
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
            if (auto const domain{integer_domain(graph_, value.type)}) {
                for (auto const code : decls.items(decls.integer_domains.named_codes[*domain])) {
                    auto const name{std::format(
                        "{}_{}",
                        accessor,
                        std::string{graph_.strings().view(decls.packed_named_codes.name[code])})};
                    RETURN_IF_ERROR(add_name(name));
                }
            }
        }
        return {};
    }
    auto default_value(Diagnostics& diagnostics, TypeId const type, BitLayout const& result) const
        -> ErrorOr<std::optional<std::uint64_t>> {
        using Result = ErrorOr<std::optional<std::uint64_t>>;

        if (!result.encoded_bits || *result.encoded_bits > 64) {
            return ok<Result>(std::nullopt);
        }
        std::vector<std::optional<std::uint64_t>> defaults(result.placements.size());
        bool any{};
        auto const count{result.placements.size()};
        for (std::size_t index{}; index < count; ++index) {
            auto const& placement{result.placements[index]};
            auto const kind{graph_.definition(placement.type).kind()};
            auto const value{children_.default_value[placement.child]};
            if (!value) {
                continue;
            }
            if (kind == TypeDefinitionKind::record || kind == TypeDefinitionKind::tagged_union) {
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
            RETURN_IF_ERROR(validate_default(diagnostics, placement, *value));

            auto const encoded{
                (value->negative ? std::uint64_t{} - value->magnitude : value->magnitude) &
                integer_mask(placement.bits)};
            defaults[index] = encoded << placement.offset;
        }
        auto const definition{graph_.definition(type)};
        auto const invalid{definition.kind() == TypeDefinitionKind::record
                               ? defs_.records.invalid_raw_value[definition]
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

            auto const current_definition{graph_.definition(current_type)};
            std::optional<std::uint64_t> combined{0};
            for (auto id : result.children(parent).direct) {
                auto const& field{result.placements[id.value]};
                auto encoded{defaults[id.value]};
                if (graph_.definition(field.type).kind() == TypeDefinitionKind::record) {
                    ASSIGN_OR_RETURN(encoded, self(self, field.type, id));
                }
                combined = combine(combined, encoded);
            }
            if (combined && current_definition.kind() == TypeDefinitionKind::record) {
                auto const current_invalid{defs_.records.invalid_raw_value[current_definition]};
                auto const local_raw{is_valid(parent)
                                         ? (*combined >> result.placements[parent.value].offset) &
                                               integer_mask(result.placements[parent.value].bits)
                                         : *combined};
                if (current_invalid == local_raw) {
                    return err<Result>(
                        diagnostics.add<
                            DiagnosticKind::packed_defaults_produce_the_invalid_representation>(
                            {}, graph_.strings().view(graph_.name(current_type))));
                }
            }
            return ok<Result>(combined);
        };
        return compose(compose, type, {});
    }
    auto validate_default(Diagnostics& diagnostics,
                          BitPlacement const& placement,
                          lispb::PackedIntegerValue const value) const -> DiagnosticId {
        auto const& decls{graph_.declarations()};
        auto const definition{graph_.definition(placement.type)};
        auto const kind{definition.kind()};
        auto const integer{
            cpp::fixed_width_integer(graph_.strings().view(graph_.cpp_spelling(placement.type)))};
        if (!integer_domain(graph_, placement.type) &&
            !packed_integer_fits(value,
                                 placement.bits,
                                 kind == TypeDefinitionKind::external && integer &&
                                     integer->type.is_signed())) {
            return diagnostics.add<DiagnosticKind::packed_default_does_not_fit_its_scalar_encoding>(
                {}, placement.path);
        }
        if (auto const domain{integer_domain(graph_, placement.type)}) {
            auto const& scalars{decls.integer_domains};
            if ((value < scalars.minimum_value[*domain] ||
                 value > scalars.maximum_value[*domain]) &&
                !std::ranges::binary_search(scalars.sentinels[*domain], value)) {
                return diagnostics.add<DiagnosticKind::packed_default_is_outside_its_scalar_domain>(
                    {}, placement.path);
            }
        }
        if (definition.kind() == TypeDefinitionKind::enumeration) {
            auto const domain{defs_.enums.domain[definition]};
            if (!graph_.enum_domains().indices[domain].live.contains(value)) {
                return diagnostics.add<DiagnosticKind::packed_default_is_not_a_live_enum_code>(
                    {}, placement.path);
            }
        }
        return {};
    }

    struct PendingFactory {
        BitFactory factory;
        std::vector<BitPlacementId> selection;
    };
    std::vector<PendingFactory> pending_;
    std::vector<BitPlacementId> ancestors_;
    TypeId root_;
    TypeGraph const& graph_;
    TypeDefinitions const& defs_;
    ChildOccurrences const& children_;
    std::vector<BitLayout> layouts_;
    IndexedColumn<std::uint32_t, ChildOccurrences::Index> extents_;
};

}

auto resolve_bit_layouts(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         std::span<TypeId const> order) -> ErrorOr<std::vector<BitLayout>> {
    return BitLayoutResolver{graph}.resolve(diagnostics, order);
}

auto is_addressable(TypeGraph const& graph, BitPlacement const& placement) -> bool {
    auto const kind{graph.definition(placement.type).kind()};
    return placement.bits != 0 &&
           ((kind != TypeDefinitionKind::record && kind != TypeDefinitionKind::tagged_union) ||
            is_packed_projection(graph, placement.type));
}
auto is_packed_projection(TypeGraph const& graph, TypeId const type) -> bool {
    if (graph.origin(type) != TypeOrigin::declaration ||
        graph.strings().view(graph.cpp_spelling(type)).empty()) {
        return false;
    }
    auto const definition{graph.definition(type)};
    auto const& definitions{graph.definitions()};
    if (definition.kind() == TypeDefinitionKind::record) {
        return definitions.records.packed[definition];
    }
    return definition.kind() == TypeDefinitionKind::tagged_union ||
           definition.kind() == TypeDefinitionKind::integer_scalar;
}

}
