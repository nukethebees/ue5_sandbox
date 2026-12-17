#include <lispb/schema/declarations/type_refs.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto TypeRefs::append() -> TypeRefId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name, is_const);
    form.push_back(LanguageKeyword::value);

    return TypeRefId{index + 1};
}

}
