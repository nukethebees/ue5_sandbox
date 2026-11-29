#include <codegen/schema/union_schemas.h>

#include "schema_columns.h"

#include <codegen/schema/tagged_union_schemas.h>

#include <cassert>

namespace lispb::codegen {

auto UnionSchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto UnionSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    cpp_projection.push_back({});
    layout.push_back(LayoutKind::native);
    bits.push_back({});
    name.push_back({});
    alternatives.push_back({});
    export_specifier.push_back({});
    return DeclarationHandle{(static_cast<std::uint32_t>(DeclarationKind::union_type) << 24) |
                             (index + 1)};
}
auto UnionSchemas::clone(DeclarationHandle id) -> DeclarationHandle {
    return detail::clone_schema_row(
        *this, id, cpp_projection, layout, bits, name, alternatives, export_specifier);
}
void UnionSchemas::clear() {
    detail::clear_schema_columns(
        cpp_projection, layout, bits, name, alternatives, export_specifier);
}

auto TaggedUnionSchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto TaggedUnionSchemas::append() -> DeclarationHandle {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < DeclarationHandle::index_mask);
    name.emplace_back();
    tag_enum.emplace_back();
    tag_type.emplace_back();
    inferred_tag_name.push_back(false);
    cases.emplace_back();
    case_values.emplace_back();
    bits.emplace_back();
    cpp_projection.emplace_back();
    export_specifier.emplace_back();
    return DeclarationHandle{(static_cast<std::uint32_t>(DeclarationKind::tagged_union)
                              << DeclarationHandle::kind_shift) |
                             (row + 1)};
}
auto TaggedUnionSchemas::clone(DeclarationHandle id) -> DeclarationHandle {
    return detail::clone_schema_row(*this,
                                    id,
                                    name,
                                    tag_enum,
                                    tag_type,
                                    inferred_tag_name,
                                    cases,
                                    case_values,
                                    bits,
                                    cpp_projection,
                                    export_specifier);
}
void TaggedUnionSchemas::clear() {
    detail::clear_schema_columns(name,
                                 tag_enum,
                                 tag_type,
                                 inferred_tag_name,
                                 cases,
                                 case_values,
                                 bits,
                                 cpp_projection,
                                 export_specifier);
}

}
