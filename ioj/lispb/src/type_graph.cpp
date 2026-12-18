#include <lispb/type_graph.h>

#include "schema_columns.h"

#include <lispb/enum_signedness.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>

#include <cassert>
#include <cstdint>
#include <utility>

namespace lispb {

auto TypeGraph::register_type(LanguageKeyword kind) -> TypeId {
    switch (kind) {
        case LanguageKeyword::enum_: {
            auto& rows{enums};
            rows.signedness.push_back(EnumSignedness::unspecified);
            detail::append_defaults(rows.description,
                                    rows.values,
                                    rows.count_value,
                                    rows.width,
                                    rows.indices,
                                    rows.minimum_value,
                                    rows.largest,
                                    rows.contiguous,
                                    rows.enum_array,
                                    rows.helpers);
            break;
        }
        case LanguageKeyword::enum_array: {
            auto& rows{enum_arrays};

            detail::append_defaults(
                rows.s7_projection, rows.field_names, rows.index_type, rows.value_type);
            break;
        }
        case LanguageKeyword::record: {
            auto& rows{records};
            rows.comparison.push_back(lispb::LanguageKeyword::none);
            detail::append_defaults(rows.packed,
                                    rows.bits,
                                    rows.invalid_value,
                                    rows.bit_order,
                                    rows.constraint_policy,
                                    rows.generate_member_names,
                                    rows.readers,
                                    rows.fields,
                                    rows.arguments,
                                    rows.s7_projection,
                                    rows.members,
                                    rows.groups,
                                    rows.export_specifier);
            break;
        }
        case LanguageKeyword::tagged_union: {
            auto& rows{tagged_unions};

            detail::append_defaults(rows.tag, rows.cases, rows.bits, rows.export_specifier);
            break;
        }
        case LanguageKeyword::table: {
            auto& rows{soas};

            detail::append_defaults(rows.members,
                                    rows.export_specifier,
                                    rows.using_declarations,
                                    rows.equivalent_type,
                                    rows.equivalent_constructor,
                                    rows.field_mask_name,
                                    rows.field_enum_name);
            break;
        }
        case LanguageKeyword::integer_scalar: {
            auto& rows{integer_scalars};

            detail::append_defaults(rows.operators, rows.relationship);
            break;
        }
        default:
            break;
    }
    return types_.emplace_back(kind, bases_[std::to_underlying(kind)]++);
}

void TypeGraph::finish_registration() {
    std::uint32_t offset{};
    for (auto& base : bases_) {
        auto const count{base};
        base = offset;
        offset += count;
    }
    names_.resize(types_.size());
}

auto TypeGraph::index(TypeId const id) const -> std::uint32_t {
    assert(is_valid(id));
    auto const row{bases_[std::to_underlying(id.kind())] + id.index()};
    assert(row < slot_count());
    return row;
}

auto TypeGraph::name(TypeId const id) const -> StringId {
    return names_[index(id)];
}

}
