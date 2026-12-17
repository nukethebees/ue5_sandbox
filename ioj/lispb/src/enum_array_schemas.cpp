#include <lispb/schema/declarations/enum_array_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto EnumArraySchemas::append() -> DeclarationHandle {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < DeclarationHandle::index_mask);
    lispb::detail::append_defaults(name, cpp_projection, s7_projection, index_type, value_type);
    return DeclarationHandle{
        (static_cast<std::uint32_t>(LanguageKeyword::enum_array) << DeclarationHandle::kind_shift) |
        (row + 1)};
}

}
