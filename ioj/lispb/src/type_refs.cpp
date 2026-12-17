#include <lispb/schema/declarations/type_refs.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto TypeRefs::append() -> TypeRefId {
    auto const index{static_cast<std::uint32_t>(target.size())};
    lispb::detail::append_defaults(target, is_const);
    form.push_back(LanguageKeyword::value);

    return TypeRefId{index + 1};
}

}
