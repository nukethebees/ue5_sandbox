#include <lispb/schema/declarations/tagged_union_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto TaggedUnionSchemas::append() -> TypeId {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < TypeId::index_mask);

    lispb::detail::append_defaults(name, tag_enum, tag_type, cases, bits, export_specifier);
    return TypeId{LanguageKeyword::tagged_union, row};
}

}
