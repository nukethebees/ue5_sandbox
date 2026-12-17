#include <lispb/schema/bit_layout.h>

#include "packed_value_internal.h"
#include <ioj/expected.h>

#include <lispb/diagnostics.h>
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

auto mask(std::uint32_t const bits) -> std::uint64_t {
    return bits == 64 ? std::numeric_limits<std::uint64_t>::max() : (std::uint64_t{1} << bits) - 1;
}

class BitLayoutResolver {
  public:
    explicit BitLayoutResolver(TypeGraph const& graph)
        : graph_{graph}
        , defs_{graph.definitions()}
        , children_{defs_.children}
        , states_(graph.types().size())
        , widths_(graph.types().size()) {}

    auto resolve(Diagnostics& diagnostics, TypeId const type) -> ErrorOr<BitLayout> {
        using Result = ErrorOr<BitLayout>;

        BitLayout result;
        auto width_result{width(diagnostics, type)};
        if (!width_result) {
            return ioj::err<Result>(width_result.error());
        }
        result.encoded_bits = *width_result;
        if (!result.encoded_bits) {
            auto const definition{graph_.definition(type)};
            if (is_packed_projection(graph_, type) ||
                definition.kind() == TypeDefinitionKind::tagged_union ||
                (definition.kind() == TypeDefinitionKind::record &&
                 defs_.records.packed[definition])) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::packed_projection_has_no_fixed_width_encoding>(
                        {}, graph_.strings().view(graph_.name(type))));
            }
            return ioj::ok<Result>(std::move(result));
        }
        auto const bits{*result.encoded_bits};
        if (bits <= 64) {
            result.storage_bits = bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
        }
        if (is_packed_projection(graph_, type) && (bits == 0 || bits > 64)) {
            return ioj::err<Result>(
                diagnostics
                    .add<DiagnosticKind::packed_cpp_owners_require_an_encoding_between_1_and_64>(
                        {}, graph_.strings().view(graph_.name(type))));
        }
        auto const definition{graph_.definition(type)};
        if (bits > 64 && definition.kind() == TypeDefinitionKind::record &&
            !defs_.records.packed[definition]) {
            return ioj::ok<Result>(std::move(result));
        }
        if (is_packed_projection(graph_, type) && definition.kind() == TypeDefinitionKind::record) {
            auto const invalid{defs_.records.invalid_raw_value[definition]};
            if (invalid && *invalid > mask(result.storage_bits)) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::invalid_value_exceeds_the_owning_storage>(
                        {}, graph_.strings().view(graph_.name(type))));
            }
        }
        if (auto error{flatten(diagnostics, result, type, "", 0, {}, {})}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (is_packed_projection(graph_, type)) {
            if (auto error{validate_names(diagnostics, result, type)}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
        if (is_packed_projection(graph_, type)) {
            for (auto const& placement : result.placements) {
                if (graph_.definition(placement.type).kind() != TypeDefinitionKind::enumeration) {
                    continue;
                }
                auto const row{defs_.enums.index(graph_.definition(placement.type))};
                auto const domain{defs_.enums.domain[row]};
                if (graph_.enum_domains().signedness[domain] == EnumSignedness::signed_) {
                    return ioj::err<Result>(
                        diagnostics
                            .add<DiagnosticKind::packed_enum_members_require_an_unsigned_encoding>(
                                {}, graph_.strings().view(graph_.name(placement.type))));
                }
                if (!graph_.strings().view(graph_.cpp_spelling(placement.type)).empty()) {
                    continue;
                }
                auto const count{graph_.enum_domains().values(domain).size()};
                for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
                    if (!graph_.enum_domains().code(domain, ordinal)) {
                        return ioj::err<Result>(
                            diagnostics.add<
                                DiagnosticKind::logical_only_packed_enums_require_numeric_codes>(
                                {}, graph_.strings().view(graph_.name(placement.type))));
                    }
                }
            }
        }
        auto default_value_result{default_value(diagnostics, type, result)};
        if (!default_value_result) {
            return ioj::err<Result>(default_value_result.error());
        }
        result.default_raw_value = *default_value_result;
        return ioj::ok<Result>(std::move(result));
    }
  private:
    auto children_of(TypeId const type) const -> std::span<ChildOccurrenceId const> {
        auto const definition{graph_.definition(type)};
        if (definition.kind() == TypeDefinitionKind::record) {
            return defs_.records.members_of(definition);
        }
        return {};
    }
    auto child_type(std::uint32_t const row) const -> TypeId {
        return graph_.occurrences().type[children_.semantic_type[row]];
    }
    auto explicit_width(TypeId const type) const -> std::optional<std::uint32_t> {
        auto const definition{graph_.definition(type)};
        if (definition.kind() == TypeDefinitionKind::record) {
            return defs_.records.bits[definition];
        }
        if (definition.kind() == TypeDefinitionKind::tagged_union) {
            return defs_.tagged_unions.bits[definition];
        }
        return std::nullopt;
    }
    auto extent(Diagnostics& diagnostics, ChildOccurrenceId const id)
        -> ErrorOr<std::optional<std::uint32_t>> {
        using Result = ErrorOr<std::optional<std::uint32_t>>;

        auto const row{children_.index(id)};
        auto const occurrence{graph_.occurrences().index(children_.semantic_type[row])};
        if (graph_.occurrences().physical_form[occurrence] != lispb::PhysicalTypeForm::value ||
            graph_.occurrences().physical_flags[occurrence].cv_qualified() ||
            !graph_.occurrences().physical_flags[occurrence].names_semantic_type()) {
            return ioj::ok<Result>(std::nullopt);
        }
        auto width_result{width(diagnostics, child_type(row))};
        if (!width_result) {
            return ioj::err<Result>(width_result.error());
        }
        auto const bits{*width_result};
        if (!bits) {
            return ioj::ok<Result>(std::nullopt);
        }
        auto const count{children_.count[row].value_or(1)};
        if (*bits && count > std::numeric_limits<std::uint32_t>::max() / *bits) {
            return ioj::ok<Result>(std::nullopt);
        }
        return ioj::ok<Result>(static_cast<std::uint32_t>(*bits * count));
    }
    auto width(Diagnostics& diagnostics, TypeId const type)
        -> ErrorOr<std::optional<std::uint32_t>> {
        using Result = ErrorOr<std::optional<std::uint32_t>>;

        auto const definition{graph_.definition(type)};
        if (states_[type.value] == 2) {
            return ioj::ok<Result>(widths_[type.value]);
        }
        if (states_[type.value] == 1) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::recursive_fixed_width_encoding>(
                {}, graph_.strings().view(graph_.name(type))));
        }
        states_[type.value] = 1;
        std::optional<std::uint32_t> result;
        if (auto const scalar{integer_domain(graph_, type)}) {
            result = defs_.integer_scalars.bit_width[*scalar];
        } else {
            switch (definition.kind()) {
                case TypeDefinitionKind::external: {
                    auto const spelling{graph_.strings().view(graph_.cpp_spelling(type))};
                    auto const unsigned_bits{lispb::cpp::detail::packed_unsigned_width(spelling)};
                    auto const signed_bits{lispb::cpp::detail::packed_signed_width(spelling)};
                    if (spelling == "bool") {
                        result = 1;
                    } else if (unsigned_bits) {
                        result = static_cast<std::uint32_t>(*unsigned_bits);
                    } else if (signed_bits) {
                        result = static_cast<std::uint32_t>(*signed_bits);
                    }
                    break;
                }
                case TypeDefinitionKind::enumeration: {
                    auto const row{defs_.enums.index(definition)};
                    if (defs_.enums.bit_width[row]) {
                        result = *defs_.enums.bit_width[row];
                    } else {
                        auto const domain{defs_.enums.domain[row]};
                        auto const bits{graph_.enum_domains().minimum_required_bits[domain]};
                        if (bits) {
                            result = std::max<std::uint32_t>(1, *bits);
                        }
                    }
                    break;
                }
                case TypeDefinitionKind::tagged_union: {
                    auto const& tagged{defs_.tagged_unions};
                    auto const tag{tagged.tag[definition]};
                    auto tag_bits_result{extent(diagnostics, tag)};
                    if (!tag_bits_result) {
                        return ioj::err<Result>(tag_bits_result.error());
                    }
                    auto const tag_bits{*tag_bits_result};
                    if (!tag_bits) {
                        return ioj::err<Result>(
                            diagnostics
                                .add<DiagnosticKind::
                                         tagged_union_discriminator_has_no_fixed_width_encoding>(
                                    {}, graph_.strings().view(graph_.name(type))));
                    }
                    std::uint32_t payload_bits{};
                    for (auto const child : tagged.cases_of(definition)) {
                        if (!is_valid(children_.semantic_type[child])) {
                            continue;
                        }
                        auto bits_result{extent(diagnostics, child)};
                        if (!bits_result) {
                            return ioj::err<Result>(bits_result.error());
                        }
                        auto const bits{*bits_result};
                        if (!bits) {
                            return ioj::err<Result>(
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
                        return ioj::err<Result>(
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
                        auto bits_result2{extent(diagnostics, child)};
                        if (!bits_result2) {
                            return ioj::err<Result>(bits_result2.error());
                        }
                        auto const bits{*bits_result2};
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
                        auto const specified{explicit_width(type)};
                        if (specified && *specified < total) {
                            return ioj::err<Result>(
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
        states_[type.value] = 2;
        widths_[type.value] = result;
        return ioj::ok<Result>(result);
    }
    auto flatten_tagged(Diagnostics& diagnostics,
                        BitLayout& result,
                        TypeId type,
                        std::string const& prefix,
                        std::uint32_t base,
                        BitPlacementId parent,
                        std::vector<BitGuard> const& guards) -> DiagnosticId {
        auto const definition{graph_.definition(type)};
        auto const tag{defs_.tagged_unions.tag[definition]};
        auto const member_path = [&](ChildOccurrenceId child) {
            auto const name{
                lispb::soa_namespace_name(graph_.strings().view(children_.name[child]))};
            return prefix.empty() ? name : std::format("{}_{}", prefix, name);
        };
        auto const tag_type{child_type(children_.index(tag))};
        auto tag_bits_result{width(diagnostics, tag_type)};
        if (!tag_bits_result) {
            return tag_bits_result.error();
        }
        auto const tag_bits{*(*tag_bits_result)};
        auto const tag_path{member_path(tag)};
        auto extent_result{extent(diagnostics, tag)};
        if (!extent_result) {
            return extent_result.error();
        }
        auto const tag_extent{extent_result->value()};
        result.append_placement({.child = tag,
                                 .type = tag_type,
                                 .path = tag_path,
                                 .parent = parent,
                                 .offset = base,
                                 .bits = tag_bits,
                                 .flags = lispb::BitPlacementFlags{true, false},
                                 .guards = guards});

        auto const cases{defs_.tagged_unions.cases_of(definition)};
        auto const codes{defs_.tagged_unions.codes_of(definition)};
        auto const count{cases.size()};
        for (std::size_t ordinal{}; ordinal < count; ++ordinal) {
            auto const child{cases[ordinal]};
            BitGuard const guard{tag_path, base, tag_bits, codes[ordinal], tag_type};
            result.tagged_cases.push_back({child, parent, guard});
            if (!is_valid(children_.semantic_type[child])) {
                continue;
            }

            auto const payload_type{child_type(children_.index(child))};
            auto const path{member_path(child)};
            auto case_guards{guards};
            case_guards.push_back(guard);
            auto width_result{width(diagnostics, payload_type)};
            if (!width_result) {
                return width_result.error();
            }
            auto const index{
                result.append_placement({.child = child,
                                         .type = payload_type,
                                         .path = path,
                                         .parent = parent,
                                         .offset = base + tag_extent,
                                         .bits = *(*width_result),
                                         .flags = lispb::BitPlacementFlags{false, true},
                                         .guards = case_guards})};
            if (auto error{flatten(diagnostics,
                                   result,
                                   payload_type,
                                   path,
                                   base + tag_extent,
                                   index,
                                   case_guards)};
                error.value) {
                return error;
            }
        }
        return {};
    }

    auto flatten(Diagnostics& diagnostics,
                 BitLayout& result,
                 TypeId const type,
                 std::string const& prefix,
                 std::uint32_t const base,
                 BitPlacementId const parent,
                 std::vector<BitGuard> const& guards) -> DiagnosticId {
        auto const definition{graph_.definition(type)};
        if (definition.kind() == TypeDefinitionKind::tagged_union) {
            if (auto error{flatten_tagged(diagnostics, result, type, prefix, base, parent, guards)};
                error.value) {
                return error;
            }

            return {};
        }
        auto const msb{definition.kind() == TypeDefinitionKind::record &&
                       defs_.records.bit_order[definition] == lispb::LanguageKeyword::msb_first};
        std::uint32_t cursor{};
        std::vector<BitPlacementId> direct;
        for (auto const child : children_of(type)) {
            auto const row{children_.index(child)};
            auto const name{lispb::soa_namespace_name(graph_.strings().view(children_.name[row]))};
            auto const path{prefix.empty() ? name : std::format("{}_{}", prefix, name)};
            auto required_extent_result{extent(diagnostics, child)};
            if (!required_extent_result) {
                return required_extent_result.error();
            }
            auto const required_extent{*required_extent_result};
            assert(required_extent.has_value());
            auto const child_extent{*required_extent};
            auto relative_result{width(diagnostics, type)};
            if (!relative_result) {
                return relative_result.error();
            }
            auto const relative{msb ? *(*relative_result) - cursor - child_extent : cursor};
            auto const count{children_.count[row].value_or(1)};
            auto width_result{width(diagnostics, child_type(row))};
            if (!width_result) {
                return width_result.error();
            }
            auto const encoded{*(*width_result)};
            for (std::uint64_t element{}; element < count; ++element) {
                auto const element_path{children_.count[row] ? std::format("{}_{}", path, element)
                                                             : path};
                auto const index{result.append_placement(
                    {.child = child,
                     .type = child_type(row),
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
            if (auto error{flatten(diagnostics,
                                   result,
                                   placement.type,
                                   placement.path,
                                   placement.offset,
                                   index,
                                   placement.guards)};
                error.value) {
                return error;
            }
        }
        return {};
    }
    auto validate_names(Diagnostics& diagnostics, BitLayout const& result, TypeId const type) const
        -> DiagnosticId {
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
                 decls.items(defs_.integer_scalars.named_codes[root_definition])) {
                auto const name{
                    std::string{graph_.strings().view(decls.packed_named_codes.name[code])}};
                if (!names.insert(name).second) {
                    return diagnostics.add<DiagnosticKind::projected_scalar_cpp_name_collision>(
                        {}, name, graph_.strings().view(graph_.name(type)));
                }
            }
        }
        std::set<BitAlternativeKey> factories;
        for (auto const& entry : result.tagged_cases) {
            if (is_valid(children_.semantic_type[entry.child]) ||
                inside_tagged_payload_boundary(graph_, type, result, entry.parent)) {
                continue;
            }
            auto path{
                lispb::soa_namespace_name(graph_.strings().view(children_.name[entry.child]))};
            if (is_valid(entry.parent)) {
                path = std::format("{}_{}", result.placements[entry.parent.value].path, path);
            }
            if (!names.insert("make_" + path).second) {
                return diagnostics.add<DiagnosticKind::flattened_packed_factory_name_collision>(
                    {}, path, graph_.strings().view(graph_.name(type)));
            }
        }
        for (auto const& value : result.placements) {
            if (inside_tagged_payload_boundary(graph_, type, result, value.parent)) {
                continue;
            }
            auto accessor{value.path};
            auto const kind{graph_.definition(value.type).kind()};
            auto const boundary{is_tagged_payload_boundary(graph_, type, result, value)};
            auto const add_name = [&](std::string const& name) -> DiagnosticId {
                if (!names.insert(name).second) {
                    return diagnostics.add<DiagnosticKind::flattened_packed_cpp_name_collision_at>(
                        {}, value.path, name, graph_.strings().view(graph_.name(type)));
                }
                return {};
            };
            auto const read_only{inside_tagged_union(graph_, type, result, value)};
            if (value.flags.alternative() &&
                (kind != TypeDefinitionKind::tagged_union || boundary) &&
                factories.emplace(value.child, value.parent).second) {
                auto path{value.path};
                if (children_.count[value.child]) {
                    path.resize(path.rfind('_'));
                }
                if (!names.insert("make_" + path).second) {
                    return diagnostics.add<DiagnosticKind::flattened_packed_factory_name_collision>(
                        {}, path, graph_.strings().view(graph_.name(type)));
                }
            }
            if (boundary) {
                if (auto error{add_name(accessor)}; error.value) {
                    return error;
                }

                if (auto error{add_name(accessor + "_layout")}; error.value) {
                    return error;
                }

                if (!read_only) {
                    if (auto error{add_name("set_" + accessor)}; error.value) {
                        return error;
                    }
                }
                continue;
            }
            if (kind == TypeDefinitionKind::record &&
                defs_.records
                    .invalid_raw_value[defs_.records.index(graph_.definition(value.type))]) {
                if (auto error{add_name(accessor + "_invalid_value")}; error.value) {
                    return error;
                }
            }
            if (!read_only) {
                if (auto error{add_name("set_" + accessor)}; error.value) {
                    return error;
                }
            }
            for (auto const& name : {accessor,
                                     "is_valid_" + accessor,
                                     std::format("is_valid_{}_domain", accessor),
                                     accessor + "_layout"}) {
                if (auto error{add_name(name)}; error.value) {
                    return error;
                }
            }
            if (auto const domain{integer_domain(graph_, value.type)}) {
                for (auto const code : decls.items(defs_.integer_scalars.named_codes[*domain])) {
                    auto const name{std::format(
                        "{}_{}",
                        accessor,
                        std::string{graph_.strings().view(decls.packed_named_codes.name[code])})};
                    if (auto error{add_name(name)}; error.value) {
                        return error;
                    }
                }
            }
        }
        return {};
    }
    auto default_value(Diagnostics& diagnostics, TypeId const type, BitLayout const& result) const
        -> ErrorOr<std::optional<std::uint64_t>> {
        using Result = ErrorOr<std::optional<std::uint64_t>>;

        if (!result.encoded_bits || *result.encoded_bits > 64) {
            return ioj::ok<Result>(std::nullopt);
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
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::packed_defaults_require_a_scalar_occurrence>(
                        {}, placement.path));
            }
            any = true;
            if (placement.bits == 0 || placement.bits > 64) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::packed_default_does_not_fit_its_encoding>(
                        {}, placement.path));
            }
            if (auto error{validate_default(diagnostics, placement, *value)}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }

            auto const encoded{
                (value->negative ? std::uint64_t{} - value->magnitude : value->magnitude) &
                mask(placement.bits)};
            defaults[index] = encoded << placement.offset;
        }
        auto const definition{graph_.definition(type)};
        auto const invalid{definition.kind() == TypeDefinitionKind::record
                               ? defs_.records.invalid_raw_value[definition]
                               : std::nullopt};
        if (!any && invalid) {
            return ioj::ok<Result>(invalid);
        }
        if (!result.tagged_cases.empty() ||
            std::ranges::any_of(result.placements,
                                [](auto const& placement) { return !placement.guards.empty(); })) {
            return ioj::ok<Result>(std::nullopt);
        }
        if (!any) {
            return ioj::ok<Result>(0);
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
            using LambdaResult = ErrorOr<std::optional<std::uint64_t>>;

            auto const current_definition{graph_.definition(current_type)};
            std::optional<std::uint64_t> combined{0};
            std::set<ChildOccurrenceId> visited;
            for (std::size_t index{}; index < count; ++index) {
                auto const& placement{result.placements[index]};
                if (placement.parent != parent || !visited.insert(placement.child).second) {
                    continue;
                }
                std::optional<std::uint64_t> child{0};
                for (std::size_t element{index}; element < count; ++element) {
                    auto const& value{result.placements[element]};
                    if (value.parent != parent || value.child != placement.child) {
                        continue;
                    }
                    auto const kind{graph_.definition(value.type).kind()};
                    auto encoded{defaults[element]};
                    if (kind == TypeDefinitionKind::record) {
                        auto self_result{self(
                            self, value.type, BitPlacementId{static_cast<std::uint32_t>(element)})};
                        if (!self_result) {
                            return ioj::err<LambdaResult>(self_result.error());
                        }
                        encoded = *self_result;
                    }
                    child = combine(child, encoded);
                }
                combined = combine(combined, child);
            }
            if (combined && current_definition.kind() == TypeDefinitionKind::record) {
                auto const current_invalid{defs_.records.invalid_raw_value[current_definition]};
                auto const local_raw{is_valid(parent)
                                         ? (*combined >> result.placements[parent.value].offset) &
                                               mask(result.placements[parent.value].bits)
                                         : *combined};
                if (current_invalid == local_raw) {
                    return ioj::err<LambdaResult>(
                        diagnostics.add<
                            DiagnosticKind::packed_defaults_produce_the_invalid_representation>(
                            {}, graph_.strings().view(graph_.name(current_type))));
                }
            }
            return ioj::ok<LambdaResult>(combined);
        };
        return compose(compose, type, {});
    }
    auto validate_default(Diagnostics& diagnostics,
                          BitPlacement const& placement,
                          lispb::PackedIntegerValue const value) const -> DiagnosticId {
        auto const& decls{graph_.declarations()};
        auto const definition{graph_.definition(placement.type)};
        auto const kind{definition.kind()};
        auto const signed_encoding{kind == TypeDefinitionKind::external &&
                                   lispb::cpp::detail::packed_signed_width(
                                       graph_.strings().view(graph_.cpp_spelling(placement.type)))
                                       .has_value()};
        if (!integer_domain(graph_, placement.type) &&
            !(signed_encoding ? lispb::packed_integer_fits_signed(value, placement.bits)
                              : lispb::packed_integer_fits_unsigned(value, placement.bits))) {
            return diagnostics.add<DiagnosticKind::packed_default_does_not_fit_its_scalar_encoding>(
                {}, placement.path);
        }
        if (auto const domain{integer_domain(graph_, placement.type)}) {
            auto const& scalars{defs_.integer_scalars};
            auto const row{scalars.index(*domain)};
            auto const signed_domain{scalars.signedness[row] != 0};
            auto const fits{signed_domain
                                ? lispb::packed_integer_fits_signed(value, placement.bits)
                                : lispb::packed_integer_fits_unsigned(value, placement.bits)};
            auto const named{
                std::ranges::any_of(decls.items(scalars.named_codes[row]), [&](auto const code) {
                    return decls.packed_named_codes.value[code] == value;
                })};
            if (!fits || (!named && (scalars.minimum_value[row] > value ||
                                     value > scalars.maximum_value[row]))) {
                return diagnostics.add<DiagnosticKind::packed_default_is_outside_its_scalar_domain>(
                    {}, placement.path);
            }
        }
        if (definition.kind() == TypeDefinitionKind::enumeration) {
            auto const domain{defs_.enums.domain[definition]};
            auto const values{graph_.enum_domains().values(domain)};
            bool live{};
            for (std::size_t index{}; index < values.size(); ++index) {
                auto const code{graph_.enum_domains().code(domain, index)};
                live = live || (code && code->negative == value.negative &&
                                code->magnitude == value.magnitude &&
                                !decls.enumerators.sentinel[values[index]] &&
                                values[index] != graph_.enum_domains().count_value[domain]);
            }
            if (!live) {
                return diagnostics.add<DiagnosticKind::packed_default_is_not_a_live_enum_code>(
                    {}, placement.path);
            }
        }
        return {};
    }

    TypeGraph const& graph_;
    TypeDefinitions const& defs_;
    ChildOccurrences const& children_;
    std::vector<std::uint8_t> states_;
    std::vector<std::optional<std::uint32_t>> widths_;
};

}

auto BitLayout::append_placement(BitPlacement placement) -> BitPlacementId {
    assert(placements.size() < BitPlacementId{}.value);
    auto const id{BitPlacementId{static_cast<std::uint32_t>(placements.size())}};
    placements.push_back(std::move(placement));
    return id;
}

auto resolve_bit_layouts(Diagnostics& diagnostics, TypeGraph const& graph)
    -> ErrorOr<std::vector<BitLayout>> {
    using Result = ErrorOr<std::vector<BitLayout>>;

    BitLayoutResolver resolver{graph};
    std::vector<BitLayout> layouts;
    layouts.reserve(graph.types().size());
    for (auto const type : graph.types()) {
        auto resolve_result{resolver.resolve(diagnostics, type)};
        if (!resolve_result) {
            return ioj::err<Result>(resolve_result.error());
        }
        layouts.push_back(std::move(*resolve_result));
    }

    return ioj::ok<Result>(std::move(layouts));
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

auto is_tagged_payload_boundary(TypeGraph const& graph,
                                TypeId const root,
                                BitLayout const& layout,
                                BitPlacement const& placement) -> bool {
    auto const owner{is_valid(placement.parent) ? layout.placements[placement.parent.value].type
                                                : root};
    return (graph.definition(placement.type).kind() == TypeDefinitionKind::tagged_union ||
            (placement.flags.alternative() &&
             graph.definition(owner).kind() == TypeDefinitionKind::tagged_union)) &&
           is_packed_projection(graph, placement.type);
}
auto inside_tagged_payload_boundary(TypeGraph const& graph,
                                    TypeId const root,
                                    BitLayout const& layout,
                                    BitPlacementId parent) -> bool {
    while (is_valid(parent)) {
        auto const& placement{layout.placements[parent.value]};
        if (is_tagged_payload_boundary(graph, root, layout, placement)) {
            return true;
        }
        parent = placement.parent;
    }
    return false;
}
auto inside_tagged_union(TypeGraph const& graph,
                         TypeId const root,
                         BitLayout const& layout,
                         BitPlacement const& placement) -> bool {
    for (auto parent{placement.parent}; is_valid(parent);
         parent = layout.placements[parent.value].parent) {
        if (graph.definition(layout.placements[parent.value].type).kind() ==
            TypeDefinitionKind::tagged_union) {
            return true;
        }
    }
    return graph.definition(root).kind() == TypeDefinitionKind::tagged_union;
}

}
