#include <lispb/schema/integer_domain.h>

#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/indices.h>

#include <optional>

namespace lispb {

auto integer_domain(Declarations const& declarations, TypeId const type)
    -> std::optional<IntegerDomainId> {
    if (type.kind() != LanguageKeyword::integer_scalar) {
        return std::nullopt;
    }

    return declarations.integer_scalars.domain[type.declaration()];
}
}
